/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#ifndef SKL_ABIX_DLL_OBJECT_H
#define SKL_ABIX_DLL_OBJECT_H
#include "SKL/ABIX/Runtime/Type.h"
#include "SKL/ABIX/Error/Diagnostics.h"
#include "SKL/ABIX/Error/Status.h"
#include "SKL/ABIX/DLL/Export.h"
#include "SKL/ABIX/DLL/SharedPtr.h"
#include "SKL/ABIX/Runtime/Search.h"
#include "SKL/ABIX/RCU/Config.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Util/Atomic.h"
#include "SKL/ABIX/Util/Log.h"
#include "SKL/ABIX/Util/Mem.h"
#include "SKL/ABIX/Util/OwnedText.h"
#include "SKL/ABIX/Util/Tsan.h"
#include <new>
#ifdef SKL_ABIX_WINDOWS
#  include <errhandlingapi.h>
#  include <libloaderapi.h>
#  include <stringapiset.h>
#  include <winnls.h>
#  include <winnt.h>
#else
#  include <dlfcn.h>
#endif

namespace skl::abix::dll {

#ifdef SKL_ABIX_WINDOWS
using ModuleHandle = HMODULE;
#else
using ModuleHandle = void *;
#endif

// What happened to the image retired by the most recent load/reload/unload. Kept
// separate from the operation's own success: swapping in a new module can succeed
// while the previous one is still on its way out.
enum class ReclaimOutcome : uint8_t {
    not_attempted = 0,      // this operation retired nothing
    reclaimed = 1,          // the retired image was released
    deferred_batched = 2,   // no timeout configured, and the batched schedule had not
                            // advanced yet: it is released by a later operation
    deferred_timeout = 3,   // a reclaim timeout was configured and the grace period was
                            // not proven in time; the image stays retired and mapped
};

class Object;

struct Image {
    ModuleHandle module;
    const runtime::Table *export_table;
    runtime::HashIndex index;
};

namespace detail {
inline ModuleHandle load_module(const char *path) noexcept {
#ifdef SKL_ABIX_WINDOWS
    // The public path contract is UTF-8. LoadLibraryA reinterprets those bytes in
    // the process ANSI code page, so a non-ASCII install directory fails to load.
    // Convert explicitly and fail closed: an invalid UTF-8 path must not fall
    // back to the ACP and load a different file.
    if (path == nullptr) {
        ABIX_LOG_ERROR("LoadLibraryW: module path is null");
        return nullptr;
    }
    const int path_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    if (path_len == 0) {
        ABIX_LOG_ERROR("LoadLibraryW: '%s' is not valid UTF-8 (GetLastError()=%lu)", path,
            static_cast<unsigned long>(GetLastError()));
        return nullptr;
    }
    wchar_t stack_buffer[512];
    constexpr int stack_capacity = static_cast<int>(sizeof(stack_buffer) / sizeof(stack_buffer[0]));
    wchar_t *wide = stack_buffer;
    bool temporary = false;
    if (path_len > stack_capacity) {
        wide = static_cast<wchar_t *>(
            ::skl::abix::mem::alloc_array_temporary(static_cast<size_t>(path_len), sizeof(wchar_t)));
        if (!wide) {
            ABIX_LOG_ERROR("LoadLibraryW: out of memory converting '%s'", path);
            return nullptr;
        }
        temporary = true;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, path_len) == 0) {
        const DWORD error = GetLastError();
        if (temporary) ::skl::abix::mem::dealloc_temporary(wide);
        ABIX_LOG_ERROR("LoadLibraryW: UTF-8 conversion of '%s' failed (GetLastError()=%lu)", path,
            static_cast<unsigned long>(error));
        return nullptr;
    }
    HMODULE module = LoadLibraryW(wide);
    if (module == nullptr) {
        const DWORD error = GetLastError();
        if (temporary) ::skl::abix::mem::dealloc_temporary(wide);
        ABIX_LOG_ERROR("LoadLibraryW('%s') failed (GetLastError()=%lu)", path, static_cast<unsigned long>(error));
        return nullptr;
    }
    if (temporary) ::skl::abix::mem::dealloc_temporary(wide);
    return module;
#else
    ModuleHandle m = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!m) {
        const char *err = dlerror();
        ABIX_LOG_ERROR("dlopen('%s') failed: %s", path, err ? err : "unknown error");
    }
    return m;
#endif
}
inline void *resolve_symbol(ModuleHandle m, const char *name) noexcept {
    if (!m) return nullptr;
#ifdef SKL_ABIX_WINDOWS
    return reinterpret_cast<void *>(GetProcAddress(m, name));
#else
    return dlsym(m, name);
#endif
}
inline void unload_module(ModuleHandle m) noexcept {
    if (m) {
#ifdef SKL_ABIX_WINDOWS
        FreeLibrary(m);
#else
        dlclose(m);
#endif
    }
}

inline void reclaim_image(void *p) noexcept {
    auto *img = static_cast<Image *>(p);
    img->index.destroy();
    unload_module(img->module);
    ::skl::abix::mem::destroy(img);
}

// The index slot array is retired separately from the image it belongs to, so the
// buffer can be handed back to the pool one reload later while the module itself
// stays mapped until the batched reclaim. That split is what makes a reload reuse
// its predecessor's buffer (the index is the expensive part to rebuild) without
// paying a fresh module map on every swap (`Domain::retire_eager`).
inline void reclaim_index(void *p) noexcept { static_cast<runtime::HashIndex *>(p)->destroy(); }
}   // namespace detail

// Shared, reference-counted state for one loaded module. The `Object` facade
// and every live `Function` handle hold a strong reference. Unloading acts on
// `image`; the Control itself outlives all handles, so a handle destructor is
// always safe even after the `Object` has been destroyed.
struct Control {
    Image *image = nullptr;
    uint32_t state = static_cast<uint32_t>(rcu::State::zombie);
    uint32_t writer_lock = 0;
    // Reclaim policy. The *duration* is configuration; every operation derives a
    // fresh deadline from it, so a configured timeout is never reused as an absolute
    // instant. 0 means unbounded, which is the default and keeps the batched
    // behaviour described in docs/abix/api.md.
    uint64_t reclaim_timeout_ms = 0;
    uint32_t last_reclaim = static_cast<uint32_t>(ReclaimOutcome::not_attempted);
};

namespace detail {
// Hands a swapped-out image over the way the two RCU classes expect: the index
// slot array goes to the eager class (reusable by the very next build), the image
// itself stays in the batched class (its module keeps serving loads that still find
// it resident). Called with the writer lock held; the synchronize calls take the
// domain's own lock, which is a leaf.
//
// When `c` asks for a bounded reclaim, the wait for the image's grace period is
// bounded by a deadline derived from `c->reclaim_timeout_ms` - fresh for every call -
// and the outcome is recorded on the Control. A timeout changes nothing else: the
// image stays retired, mapped, and is released by a later successful grace period
// (the "safe" policy; there is deliberately no automatic forced unload).
inline void retire_image(Control *c, Image *img) noexcept {
    auto &dom = rcu::Domain::instance();
    const bool bounded = c != nullptr && c->reclaim_timeout_ms != 0;

    dom.retire_eager(&img->index, reclaim_index);

    bool proven = false;
    uint64_t token = 0;
    if (bounded) {
        // One bounded wait covers both classes, so the index buffer is recycled by the
        // same grace period rather than by a separate unbounded eager sync (which would
        // let a stuck reader block the reload before the deadline was ever consulted).
        token = dom.retire_token(img, reclaim_image);
        proven = dom.synchronize_until(rcu::Deadline::after_ms(c->reclaim_timeout_ms));
    } else {
        dom.synchronize_eager();   // unbounded, unchanged
        token = dom.retire_token(img, reclaim_image);
        dom.synchronize();   // unchanged batched behaviour
    }

    if (c) {
        // The watermark is the honest answer to "was this image released?", which the
        // outcome reports without having to observe the callback itself (the callback
        // runs on whichever thread collects, and the Image is gone afterwards).
        const bool done = dom.reclaimed_through(token, rcu::ReclaimClass::batched);
        ReclaimOutcome outcome = ReclaimOutcome::deferred_batched;
        if (done) {
            outcome = ReclaimOutcome::reclaimed;
        } else if (bounded && !proven) {
            outcome = ReclaimOutcome::deferred_timeout;
        }
        util::store_release(&c->last_reclaim, static_cast<uint32_t>(outcome));
    }
}

inline void destroy_control(Control *c) noexcept {
    if (!c) return;
    if (auto *img = c->image) retire_image(c, img);
    ::skl::abix::mem::destroy(c);
}
}   // namespace detail

class Object {
public:
    Object() noexcept
        : _c(make_control()) {}
    // The destructor must complete, so it waits for the writer lock unconditionally
    // (unload() itself honours a configured reclaim timeout).
    ~Object() { unload_impl(/*bounded=*/false, nullptr); }
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;

    SharedPtr<Control> control() const noexcept { return _c; }

    // Convenience form: the result is the boolean; use the Status overload when
    // the reason matters.
    bool load(const char *path) noexcept {
        Status error;
        return load(path, error);
    }

    // Explicit form: reports the result through `error`. Prefer this at a module
    // boundary; `error` is the public `Status` facade.
    bool load(const char *path, Status &error) noexcept {
        error = Status{};
        if (!_c) {
            error = CallError::load_failed;
            return false;
        }
        // The new module is loaded and indexed with no lock held, and the writer lock
        // is taken only for the swap (publish_image). Holding it across LoadLibrary +
        // the index build was the long critical section that made every other
        // operation's lock acquisition unbounded. A failed load now leaves the
        // previous image in place, which is what reload() already did.
        Image *new_img = load_image(path);
        if (!new_img) {
            ABIX_LOG_ERROR("Object::load: failed to load module '%s'", path);
            error = CallError::load_failed;
            return false;
        }
        // Read the entry count before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0u;
        if (!publish_image(new_img, rcu::State::active, path)) {
            discard_image(new_img);
            error = CallError::lock_timeout;
            return false;
        }
        ABIX_LOG_INFO("Object::load: loaded '%s' (%u entries)", path, entries);
        return true;
    }

    bool unload() noexcept {
        Status error;
        return unload_impl(/*bounded=*/true, &error);
    }

    // Explicit unload. On failure `error` names the reason and the object is
    // unchanged; on success it is a default (success) Status.
    bool unload(Status &error) noexcept { return unload_impl(/*bounded=*/true, &error); }

    void force_unload() noexcept {
        if (!_c) return;
        ABIX_LOG_WARNING("Object::force_unload: bypassing RCU, caller must ensure safety");
        // Deliberately unbounded: this is the path that must complete. The lock is
        // held only for the swap; the image is freed outside it.
        if (!lock_writer(/*bounded=*/false)) return;
        auto *img = util::exchange_acq_rel(&_c->image, nullptr);
        util::store_release(&_c->state, static_cast<uint32_t>(rcu::State::zombie));
        unlock_writer();
        if (img) {
            img->index.destroy();
            detail::unload_module(img->module);
            ::skl::abix::mem::destroy(img);
        }
    }

    bool reload(const char *path) noexcept {
        Status error;
        return reload(path, error);
    }

    // Explicit reload; reports the reason through `error`.
    bool reload(const char *path, Status &error) noexcept {
        error = Status{};
        if (!_c) {
            error = CallError::load_failed;
            return false;
        }
        ABIX_LOG_INFO("Object::reload: loading new module, then swap and retire old");

        Image *new_img = load_image(path);
        if (!new_img) {
            ABIX_LOG_ERROR("Object::reload: failed to load module '%s'", path);
            error = CallError::load_failed;
            return false;
        }
        // Read the entry count before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0u;
        if (!publish_image(new_img, rcu::State::active, path)) {
            discard_image(new_img);
            error = CallError::lock_timeout;
            return false;
        }
        ABIX_LOG_INFO("Object::reload: reloaded '%s' (%u entries)", path, entries);
        return true;
    }

    bool is_loaded() const noexcept {
        return _c
            && util::load_acquire(&_c->state) == static_cast<uint32_t>(rcu::State::active)
            && util::load_acquire(&_c->image) != nullptr;
    }
    const runtime::Table *get_table() const noexcept {
        if (!_c) return nullptr;
        auto *img = util::load_acquire(&_c->image);
        return img ? img->export_table : nullptr;
    }
    ModuleHandle module() const noexcept {
        if (!_c) return nullptr;
        auto *img = util::load_acquire(&_c->image);
        return img ? img->module : nullptr;
    }

    // The load path (owned by the Object; stable until the next load/reload).
    // Used to take a second OS-level reference on POSIX, where a dlopen handle
    // alone cannot re-open the object. Call it from the discovery/bind path, not
    // concurrently with another thread's load/reload; the returned pointer is
    // backed by the Object's string.
    const char *module_path() const noexcept { return _path.empty() ? nullptr : _path.c_str(); }

    // Resolve a raw exported symbol from the loaded module. This is the fixed
    // entry point path (for example the ABIX Interface discovery entry); it does
    // not go through the name+sig table, and it takes no protection: the symbol is
    // valid only for as long as the module stays loaded. `unload()` is refused
    // while a handle is alive, but `reload()` swaps the image whenever it is
    // asked to, so re-resolve after a reload instead of caching the result.
    void *resolve(const char *name) const noexcept { return detail::resolve_symbol(module(), name); }

    Image *image_acquire() const noexcept { return _c ? util::load_acquire(&_c->image) : nullptr; }

    uint32_t ref_count() const noexcept { return _c.use_count() > 0 ? _c.use_count() - 1 : 0; }

    const runtime::Table *enter_read() noexcept {
        rcu::Domain::instance().enter();
        auto *img = _c ? util::load_acquire(&_c->image) : nullptr;
        if (!img) {
            rcu::Domain::instance().exit();
            return nullptr;
        }
        return img->export_table;
    }

    void exit_read() noexcept { rcu::Domain::instance().exit(); }

    // Bounds how long a load/reload/unload waits for a retired image's grace period.
    // The value is a *duration*: every operation derives a fresh deadline from it, so
    // a configured timeout is never reused as an absolute instant. 0 (the default)
    // means unbounded, which keeps the batched behaviour - see the reclaim notes in
    // docs/abix/api.md. Enabling a bound is an explicit trade: the wait then asks for
    // a real grace period on every operation instead of sharing the batched one.
    void set_reclaim_timeout_ms(uint64_t ms) noexcept {
        if (_c) _c->reclaim_timeout_ms = ms;
    }
    uint64_t reclaim_timeout_ms() const noexcept { return _c ? _c->reclaim_timeout_ms : 0; }

    // What happened to the image retired by the most recent operation. Never reports
    // a failure of the operation itself: a reload that swapped the module in is still
    // successful when the previous image is deferred.
    ReclaimOutcome reclaim_outcome() const noexcept {
        return _c ? static_cast<ReclaimOutcome>(util::load_acquire(&_c->last_reclaim)) : ReclaimOutcome::not_attempted;
    }

private:
    static SharedPtr<Control> make_control() noexcept {
        auto *c = ::skl::abix::mem::create<Control>();
        if (!c) return SharedPtr<Control>{};
        return SharedPtr<Control>(c, detail::destroy_control);
    }

    // Takes the Control writer lock. `bounded == false` (the destructor and
    // force_unload: paths that must complete) always waits; otherwise a configured
    // reclaim timeout bounds the wait, because a host with a time budget should not
    // spin behind another operation. Returns false on timeout, in which case the
    // caller has changed nothing.
    bool lock_writer(bool bounded) noexcept {
        if (!_c) return false;
        if (!bounded || _c->reclaim_timeout_ms == 0) {
            while (!util::cas_relaxed(&_c->writer_lock, 0U, 1U)) {}
            SKL_ABIX_TSAN_ACQUIRE(&_c->writer_lock);
            return true;
        }
        const rcu::Deadline deadline = rcu::Deadline::after_ms(_c->reclaim_timeout_ms);
        unsigned polls = 0;
        while (!util::cas_relaxed(&_c->writer_lock, 0U, 1U)) {
            // Poll the clock rarely: a spin is cheap, an expired() read is not.
            if ((++polls & 0xFFu) == 0 && deadline.expired()) return false;
        }
        SKL_ABIX_TSAN_ACQUIRE(&_c->writer_lock);
        return true;
    }
    void unlock_writer() noexcept {
        if (_c) {
            SKL_ABIX_TSAN_RELEASE(&_c->writer_lock);
            util::store_relaxed(&_c->writer_lock, 0U);
        }
    }

    // Swaps `new_img` (nullptr for unload) into the object under the writer lock,
    // then retires the previous image **outside** the lock. Holding the lock only
    // for the swap is what keeps another operation's lock acquisition bounded:
    // LoadLibrary, the index build and the grace-period wait all happen elsewhere.
    // On a lock timeout nothing changes; `retired_out` (when given) receives the
    // previous image so the caller can tell whether anything was retired. The
    // load path is also stored under the same lock: concurrent reloads from
    // several writer threads must not race the `std::string`.
    bool publish_image(Image *new_img, rcu::State state, const char *path, Image **retired_out = nullptr) noexcept {
        OwnedText next_path;
        if (path != nullptr && !next_path.assign(path)) return false;
        if (!lock_writer(/*bounded=*/true)) return false;
        Image *previous = util::exchange_acq_rel(&_c->image, new_img);
        util::store_release(&_c->state, static_cast<uint32_t>(state));
        if (path != nullptr) _path = static_cast<OwnedText &&>(next_path);
        unlock_writer();
        if (retired_out) *retired_out = previous;
        if (previous) detail::retire_image(_c.get(), previous);
        return true;
    }

    // Loads and indexes a module without touching the writer lock. Returns nullptr
    // on any failure; nothing is published in that case.
    Image *load_image(const char *path) noexcept {
        ModuleHandle m = detail::load_module(path);
        if (!m) return nullptr;
        auto getter =
            reinterpret_cast<const runtime::Table *(*)(void)>(detail::resolve_symbol(m, SKL_ABIX_TABLE_GETTER));
        const runtime::Table *t = getter ? getter() : nullptr;
        if (t && (t->magic != SKL_ABIX_TABLE_MAGIC || t->format_version != SKL_ABIX_TABLE_FORMAT_VERSION)) {
            detail::unload_module(m);
            return nullptr;
        }
        auto *img = ::skl::abix::mem::create<Image>();
        if (!img) {
            detail::unload_module(m);
            return nullptr;
        }
        img->module = m;
        img->export_table = t;
        img->index = {};
        if (t && t->count >= SKL_ABIX_HASH_THRESHOLD) img->index.build(*t);
        return img;
    }

    // Frees an image that was never published, so no reader can observe it: no
    // grace period is needed.
    static void discard_image(Image *img) noexcept {
        if (!img) return;
        img->index.destroy();
        detail::unload_module(img->module);
        ::skl::abix::mem::destroy(img);
    }

    // Detaches the image under the writer lock and retires it outside. `bounded`
    // selects whether a configured reclaim timeout also bounds the lock wait; the
    // destructor passes false because it must complete.
    bool unload_impl(bool bounded, Status *error) noexcept {
        if (error) *error = Status{};
        if (!_c) return false;
        if (_c.use_count() > 1) {
            ABIX_LOG_WARNING("Object::unload: %u live handles, cannot unload", _c.use_count() - 1);
            if (error) *error = CallError::stale_handle;
            return false;
        }
        if (!lock_writer(bounded)) {
            if (error) *error = CallError::lock_timeout;
            return false;
        }
        Image *old = util::exchange_acq_rel(&_c->image, nullptr);
        util::store_release(&_c->state, static_cast<uint32_t>(rcu::State::zombie));
        unlock_writer();
        if (old) {
            detail::retire_image(_c.get(), old);
            ABIX_LOG_INFO("Object::unload: unloaded");
        }
        return true;
    }

    SharedPtr<Control> _c;
    OwnedText _path;
};

}   // namespace skl::abix::dll
#endif
