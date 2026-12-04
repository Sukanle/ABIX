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
#include "SKL/ABIX/Error/StatusOr.h"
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

// How a module is loaded. `contract` requires a valid ABIX name+sig table;
// `raw` skips the table entirely and only makes C-linkage symbols resolvable
// through `resolve_raw`; `automatic` uses the contract when a valid table is
// present and otherwise falls back to raw, recording that degradation.
enum class LoadMode : uint8_t {
    contract = 0,
    raw = 1,
    automatic = 2,
};

// Platform loading options. The defaults are the historical `RTLD_NOW |
// RTLD_LOCAL` / `LoadLibraryW` behaviour, so callers that do not opt in see no
// change.
struct LoadOptions {
    LoadMode mode = LoadMode::contract;
    bool lazy = false;       // POSIX: RTLD_LAZY; Windows: no-op (/DELAYLOAD is link-time)
    bool global = false;     // POSIX: RTLD_GLOBAL; Windows: no-op
    bool nodelete = false;   // POSIX: RTLD_NODELETE; Windows: pin the module
};

class Object;

// Defined in Function.h; declared here because Object::resolve_raw returns it.
template<typename Sig>
class RawFunction;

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

struct Image {
    ModuleHandle module;
    const runtime::Table *export_table;
    runtime::HashIndex index;
    // Immutable snapshot for lock-free diagnostics. `mode` is the mode that was
    // actually used (automatic resolves to contract or raw); `degraded` is true
    // only when automatic fell back to raw because no table was present.
    LoadMode mode = LoadMode::contract;
    bool degraded = false;
    bool nodelete = false;
};

namespace detail {
// `LoadOptions` is four small fields. Packing it into one word lets the
// canonical value live on `Control` without adding a second lock: reload()
// inherits the options with a single acquire load.
inline uint32_t encode_options(const LoadOptions &options) noexcept {
    uint32_t bits = static_cast<uint32_t>(options.mode) & 0x3U;
    if (options.lazy) bits |= 1U << 2;
    if (options.global) bits |= 1U << 3;
    if (options.nodelete) bits |= 1U << 4;
    return bits;
}
inline LoadOptions decode_options(uint32_t bits) noexcept {
    LoadOptions options;
    options.mode = static_cast<LoadMode>(bits & 0x3U);
    options.lazy = (bits & (1U << 2)) != 0;
    options.global = (bits & (1U << 3)) != 0;
    options.nodelete = (bits & (1U << 4)) != 0;
    return options;
}

inline ModuleHandle load_module(const char *path, const LoadOptions &options = {}) noexcept {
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
    if (options.nodelete) {
        // Pin the module for the life of the process. FreeLibrary still drops the
        // reference, but the address space stays mapped; this is the Windows
        // equivalent of RTLD_NODELETE.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                reinterpret_cast<LPCWSTR>(module), &pinned)) {
            ABIX_LOG_ERROR("GetModuleHandleExW(PIN, '%s') failed (GetLastError()=%lu)", path,
                static_cast<unsigned long>(GetLastError()));
            FreeLibrary(module);
            return nullptr;
        }
    }
    return module;
#else
    int flags = options.lazy ? RTLD_LAZY : RTLD_NOW;
    flags |= options.global ? RTLD_GLOBAL : RTLD_LOCAL;
#  if defined(RTLD_NODELETE)
    if (options.nodelete) flags |= RTLD_NODELETE;
#  endif
    ModuleHandle m = dlopen(path, flags);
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
    // Canonical options for reload(); packed by detail::encode_options(). Kept
    // on Control so a handle that outlives the Object still carries the mode.
    uint32_t options = 0;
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
    ~Object() { (void)unload_impl(/*bounded=*/false); }
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;

    SharedPtr<Control> control() const noexcept { return _c; }

    // Load a module. The default options are the historical contract-only load;
    // raw mode must be requested explicitly. A failed load leaves the previous
    // image in place, which is what reload() already did.
    Status load(const char *path, const LoadOptions &options = {}) noexcept {
        if (!_c) return CallError::load_failed;
        // The new module is loaded and indexed with no lock held, and the writer lock
        // is taken only for the swap (publish_image). Holding it across LoadLibrary +
        // the index build was the long critical section that made every other
        // operation's lock acquisition unbounded.
        Image *new_img = load_image(path, options);
        if (!new_img) {
            ABIX_LOG_ERROR("Object::load: failed to load module '%s'", path);
            return CallError::load_failed;
        }
        // Read diagnostics before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0u;
        const bool raw = new_img->mode == LoadMode::raw;
        const bool degraded = new_img->degraded;
        if (!publish_image(new_img, rcu::State::active, path, options)) {
            discard_image(new_img);
            return CallError::lock_timeout;
        }
        ABIX_LOG_INFO("Object::load: loaded '%s' (%u entries, mode=%s%s)", path, entries, raw ? "raw" : "contract",
            degraded ? ", degraded" : "");
        return Status{};
    }

    // Unload the current image. Fails with `stale_handle` while any live handle
    // pins the Control, and with `lock_timeout` when a configured reclaim bound
    // expires before the writer lock can be taken.
    Status unload() noexcept { return unload_impl(/*bounded=*/true); }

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

    // Reload while inheriting the options of the current load. A raw object
    // therefore stays raw instead of silently returning to contract mode.
    Status reload(const char *path) noexcept {
        if (!_c) return CallError::load_failed;
        return reload(path, detail::decode_options(util::load_acquire(&_c->options)));
    }

    // Reload with explicit options; the new options become the inherited value
    // once the image is published.
    Status reload(const char *path, const LoadOptions &options) noexcept {
        if (!_c) return CallError::load_failed;
        ABIX_LOG_INFO("Object::reload: loading new module, then swap and retire old");

        Image *new_img = load_image(path, options);
        if (!new_img) {
            ABIX_LOG_ERROR("Object::reload: failed to load module '%s'", path);
            return CallError::load_failed;
        }
        // Read diagnostics before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0u;
        const bool raw = new_img->mode == LoadMode::raw;
        const bool degraded = new_img->degraded;
        if (!publish_image(new_img, rcu::State::active, path, options)) {
            discard_image(new_img);
            return CallError::lock_timeout;
        }
        ABIX_LOG_INFO("Object::reload: reloaded '%s' (%u entries, mode=%s%s)", path, entries, raw ? "raw" : "contract",
            degraded ? ", degraded" : "");
        return Status{};
    }

    bool is_loaded() const noexcept {
        return _c
            && util::load_acquire(&_c->state) == static_cast<uint32_t>(rcu::State::active)
            && util::load_acquire(&_c->image) != nullptr;
    }

    // Actual mode of the current image. `automatic` is resolved to the mode that
    // was used, so it never reports `automatic`; when nothing is loaded this
    // reports the default (contract).
    LoadMode load_mode() const noexcept {
        auto *img = _c ? util::load_acquire(&_c->image) : nullptr;
        return img ? img->mode : LoadMode::contract;
    }
    // True only when an `automatic` load found no table and fell back to raw.
    bool is_degraded() const noexcept {
        auto *img = _c ? util::load_acquire(&_c->image) : nullptr;
        return img != nullptr && img->degraded;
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

    // Untyped, unprotected OS symbol lookup. This is the fixed entry point path
    // (for example the ABIX Interface discovery entry); it does not go through
    // the name+sig table, and it takes no protection: the symbol is valid only
    // for as long as the module stays loaded. `unload()` is refused while a
    // handle is alive, but `reload()` swaps the image whenever it is asked to,
    // so re-resolve after a reload instead of caching the result.
    void *find_symbol(const char *name) const noexcept { return detail::resolve_symbol(module(), name); }

    // Typed, lifetime-checked raw resolution. The lookup happens inside an RCU
    // read-side section and the returned handle pins the Control; its calls fail
    // with `table_changed` after a reload and `not_found` when the symbol is
    // missing. It performs no signature, version or layout validation: the
    // caller owns that contract. Defined in Function.h.
    template<typename Sig>
    StatusOr<RawFunction<Sig>> resolve_raw(const char *name) noexcept;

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
    bool publish_image(Image *new_img, rcu::State state, const char *path, const LoadOptions &options,
        Image **retired_out = nullptr) noexcept {
        OwnedText next_path;
        if (path != nullptr && !next_path.assign(path)) return false;
        if (!lock_writer(/*bounded=*/true)) return false;
        Image *previous = util::exchange_acq_rel(&_c->image, new_img);
        util::store_release(&_c->state, static_cast<uint32_t>(state));
        util::store_release(&_c->options, detail::encode_options(options));
        if (path != nullptr) _path = static_cast<OwnedText &&>(next_path);
        unlock_writer();
        if (retired_out) *retired_out = previous;
        if (previous) detail::retire_image(_c.get(), previous);
        return true;
    }

    // Loads and indexes a module without touching the writer lock. Returns nullptr
    // on any failure; nothing is published in that case. The mode only controls
    // whether the ABIX table is required, skipped, or allowed to fall back; the
    // module and index mechanics are identical for every mode.
    Image *load_image(const char *path, const LoadOptions &options) noexcept {
        if (static_cast<uint8_t>(options.mode) > static_cast<uint8_t>(LoadMode::automatic)) {
            ABIX_LOG_ERROR("Object::load: invalid load mode %u", static_cast<unsigned>(options.mode));
            return nullptr;
        }
        ModuleHandle m = detail::load_module(path, options);
        if (!m) return nullptr;

        const runtime::Table *t = nullptr;
        LoadMode actual_mode = options.mode;
        bool degraded = false;
        if (options.mode != LoadMode::raw) {
            auto getter =
                reinterpret_cast<const runtime::Table *(*)(void)>(detail::resolve_symbol(m, SKL_ABIX_TABLE_GETTER));
            if (getter) t = getter();
            // A present but malformed table is always a hard failure, including
            // under automatic: a broken contract must not be mistaken for "no
            // contract".
            if (t && (t->magic != SKL_ABIX_TABLE_MAGIC || t->format_version != SKL_ABIX_TABLE_FORMAT_VERSION)) {
                detail::unload_module(m);
                return nullptr;
            }
            if (options.mode == LoadMode::contract && t == nullptr) {
                detail::unload_module(m);
                return nullptr;
            }
            if (options.mode == LoadMode::automatic) {
                if (t == nullptr) {
                    actual_mode = LoadMode::raw;
                    degraded = true;
                    ABIX_LOG_WARNING("Object::load: '%s' has no ABIX table; automatic mode degraded to raw", path);
                } else {
                    actual_mode = LoadMode::contract;
                }
            }
        } else {
            // raw never consults the getter, even if the module exports one.
            actual_mode = LoadMode::raw;
        }

        auto *img = ::skl::abix::mem::create<Image>();
        if (!img) {
            detail::unload_module(m);
            return nullptr;
        }
        img->module = m;
        img->export_table = t;
        img->index = {};
        img->mode = actual_mode;
        img->degraded = degraded;
        img->nodelete = options.nodelete;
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
    Status unload_impl(bool bounded) noexcept {
        if (!_c) return CallError::not_loaded;
        if (_c.use_count() > 1) {
            ABIX_LOG_WARNING("Object::unload: %u live handles, cannot unload", _c.use_count() - 1);
            return CallError::stale_handle;
        }
        if (!lock_writer(bounded)) return CallError::lock_timeout;
        Image *old = util::exchange_acq_rel(&_c->image, nullptr);
        util::store_release(&_c->state, static_cast<uint32_t>(rcu::State::zombie));
        unlock_writer();
        if (old) {
            if (old->nodelete) {
                ABIX_LOG_INFO("Object::unload: released the reference; nodelete keeps the image mapped");
            }
            detail::retire_image(_c.get(), old);
            ABIX_LOG_INFO("Object::unload: unloaded");
        }
        return Status{};
    }

    SharedPtr<Control> _c;
    OwnedText _path;
};

}   // namespace skl::abix::dll
#endif
