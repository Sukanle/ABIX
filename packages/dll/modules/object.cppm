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

module;
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Loader.h"

export module skl.abix.dll:object;
import std.compat;
import skl.abix.conf;
import skl.abix.runtime;
import skl.abix.error;
import :ptr.shared;
import skl.abix.loader;
import skl.abix.rcu;
import skl.abix.utils;

export namespace skl::abix::dll {

using ModuleHandle = ::skl::abix::loader::NativeHandle;

// How a module is loaded. `contract` requires a valid ABIX name+sig table;
// `raw` skips the table entirely and only makes C-linkage symbols resolvable
// through `resolve_raw`; `automatic` uses the contract when a valid table is
// present and otherwise falls back to raw, recording that degradation.
enum class LoadMode : uint8_t {
    CONTRACT = 0,
    RAW = 1,
    AUTOMATIC = 2,
};

// Platform loading options. The defaults are the historical `RTLD_NOW |
// RTLD_LOCAL` / `LoadLibraryW` behaviour, so callers that do not opt in see no
// change.
//
// 0.6.0 makes the layout extensible instead of a four-byte packed word:
// `abi_version`/`struct_size` lead the record, the 0.6.0 fields follow, and the
// 0.7.0 loader backend / resolver / integrity fields are reserved now so adding
// their semantics is an append, not a layout break. `Object` normalises a zero
// `struct_size` to `sizeof(LoadOptions)` before use and stores the canonical
// snapshot on its `Control`; `reload()` inherits exactly that snapshot.
struct LoadOptions {
    uint32_t abi_version = skl::abix::LOAD_OPTIONS_VERSION;
    uint32_t struct_size = 0;   // filled with sizeof(LoadOptions) when zero

    LoadMode mode = LoadMode::CONTRACT;
    bool lazy = false;       // POSIX: RTLD_LAZY; Windows: no-op (/DELAYLOAD is link-time)
    bool global = false;     // POSIX: RTLD_GLOBAL; Windows: no-op
    bool nodelete = false;   // POSIX: RTLD_NODELETE; Windows: pin the module

    // 0.7.0 loader selection. `loader_id == 0` is the built-in OS loader.
    // A non-zero id is looked up in the process registry; an unknown id fails
    // closed with CallError::LOADER_MISSING and never falls back to dlopen.
    // `resolver` / `integrity` are optional direct `abix_symbol_resolver *` /
    // `abix_integrity_provider *` overrides for a custom backend; they are not
    // used by the built-in OS loader.
    uint32_t loader_id = 0;
    uint32_t reserved0 = 0;
    uintptr_t resolver = 0;
    uintptr_t integrity = 0;
    uint64_t reserved1 = 0;

    // Detached signature envelope handed to abix_integrity_provider::verify.
    // Borrowed for the duration of load()/reload(); null means "no signature".
    const uint8_t *signature = nullptr;
    size_t signature_size = 0;

    // Optional domain injection. Null selects the process default; a handle from
    // abix_runtime_create() binds this Object and every Function resolved from
    // it to that runtime. Memory and metadata caches remain process-wide.
    abix_runtime *runtime = nullptr;
};

class Object;

// Defined in Function.h; declared here because Object::resolve_raw returns it.
template<typename Sig>
class RawFunction;

// What happened to the image retired by the most recent load/reload/unload. Kept
// separate from the operation's own success: swapping in a new module can succeed
// while the previous one is still on its way out.
enum class ReclaimOutcome : uint8_t {
    NOT_ATTEMPTED = 0,      // this operation retired nothing
    RECLAIMED = 1,          // the retired image was released
    DEFERRED_BATCHED = 2,   // no timeout configured, and the batched schedule had not
                            // advanced yet: it is released by a later operation
    DEFERRED_TIMEOUT = 3,   // a reclaim timeout was configured and the grace period was
                            // not proven in time; the image stays retired and mapped
};

// Non-owning view of the raw ABIX metadata region supplied by a custom loader
// backend. ABIX does not parse the region here; AMC materialises descriptors.
// The pointer is owned by the backend and stays valid until the image is
// unmapped, so it must not outlive the current load. `data == nullptr` (or a
// zero `size`) means the image has no metadata region.
struct MetadataRegion {
    const uint8_t *data = nullptr;
    size_t size = 0;

    [[nodiscard]] constexpr bool empty() const noexcept { return data == nullptr || size == 0; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return !empty(); }
};

struct Image {
    // Exactly one of `module` (built-in OS loader) and `loader_image` (custom
    // backend) is populated.
    loader::Module module;
    abix_loader_image *loader_image = nullptr;
    const abix_loader_backend *backend = nullptr;
    const abix_symbol_resolver *resolver = nullptr;
    const abix_integrity_provider *integrity = nullptr;
    // Built-in fallback for a backend that exposes a standard mapped image but
    // neither `symbol` nor a registered resolver. Empty when unused.
    loader::ImageResolver image_resolver;
    const runtime::Table *export_table = nullptr;
    // Raw metadata region from a custom backend. Borrowed; valid until unmap.
    const uint8_t *metadata_data = nullptr;
    size_t metadata_size = 0;
    runtime::HashIndex index;
    // Immutable snapshot for lock-free diagnostics. `mode` is the mode that was
    // actually used (automatic resolves to contract or raw); `degraded` is true
    // only when automatic fell back to raw because no table was present.
    LoadMode mode = LoadMode::CONTRACT;
    bool degraded = false;
    bool nodelete = false;

    // Custom backends never silently fall back to dlsym: a registered resolver is
    // the only symbol source, then the backend's optional `symbol`, and only the
    // built-in OS path uses the platform handle.
    void *resolve(const char *name) const noexcept {
        if (backend == nullptr) return module.is_open() ? module.symbol(name) : nullptr;
        if (resolver != nullptr && resolver->resolve != nullptr) {
            void *fn = nullptr;
            if (resolver->resolve(resolver->ctx, loader_image, name, &fn) == ABIX_SUCCESS) return fn;
            return nullptr;
        }
        if (backend->symbol != nullptr) {
            void *fn = nullptr;
            if (backend->symbol(backend->ctx, loader_image, name, &fn) == ABIX_SUCCESS) return fn;
        }
        if (image_resolver.valid()) return image_resolver.resolve(name);
        return nullptr;
    }
};

namespace detail {
// Validate an extensible `LoadOptions`. A zero `struct_size` means "the layout
// I was compiled against", so the caller's own sizeof is the canonical value; a
// smaller explicit size is a consumer built against a layout this library no
// longer supports, and a newer abi_version fails closed. A larger size is a
// newer consumer whose appended fields this library safely ignores.
inline bool normalize_options(LoadOptions &options) noexcept {
    if (options.struct_size == 0) options.struct_size = static_cast<uint32_t>(sizeof(LoadOptions));
    if (options.abi_version != LOAD_OPTIONS_VERSION) return false;
    if (options.struct_size < sizeof(LoadOptions)) return false;
    return static_cast<uint8_t>(options.mode) <= static_cast<uint8_t>(LoadMode::AUTOMATIC);
}

inline ModuleHandle load_module(const char *path, const LoadOptions &options = {}) noexcept {
    loader::Options loader_options;
    loader_options.lazy = options.lazy;
    loader_options.global = options.global;
    loader_options.nodelete = options.nodelete;
    return loader::open_native(path, loader_options, loader::default_allocator());
}
inline bool valid_resolver(const abix_symbol_resolver *resolver, CallError &error) noexcept {
    if (resolver == nullptr) return true;
    if (resolver->abi_version != ABIX_SYMBOL_RESOLVER_VERSION
        || (resolver->struct_size != 0 && resolver->struct_size < sizeof(abix_symbol_resolver))
        || resolver->resolve == nullptr) {
        error = CallError::LOADER_ABI_MISMATCH;
        return false;
    }
    return true;
}

inline bool valid_integrity(const abix_integrity_provider *integrity, CallError &error) noexcept {
    if (integrity == nullptr) return true;
    if (integrity->abi_version != ABIX_INTEGRITY_PROVIDER_VERSION
        || (integrity->struct_size != 0 && integrity->struct_size < sizeof(abix_integrity_provider))
        || integrity->artifact_digest == nullptr
        || integrity->verify == nullptr) {
        error = CallError::LOADER_ABI_MISMATCH;
        return false;
    }
    return true;
}

struct LoaderBinding {
    const abix_loader_backend *backend = nullptr;
    const abix_symbol_resolver *resolver = nullptr;
    const abix_integrity_provider *integrity = nullptr;
};

// Resolve the LoadOptions loader fields before any module is opened. The
// built-in OS loader is the only path that ignores the registry; every custom
// id must resolve to a registered backend or the load fails closed.
inline bool bind_loader(const LoadOptions &options, LoaderBinding &binding, CallError &error) noexcept {
    binding = {};
    if (options.loader_id == 0) {
        // The built-in OS loader can still be integrity-checked; a direct
        // resolver override remains a custom-backend-only setting.
        if (options.resolver != 0) {
            error = CallError::INVALID;
            return false;
        }
        if (options.integrity != 0) {
            binding.integrity = reinterpret_cast<const abix_integrity_provider *>(options.integrity);
            if (!valid_integrity(binding.integrity, error)) return false;
        }
        return true;
    }

    abix_loader_registry *registry = abix_loader_registry_process();
    if (registry == nullptr) {
        error = CallError::LOADER_MISSING;
        return false;
    }

    if (abix_loader_registry_find_backend(registry, options.loader_id, &binding.backend) != ABIX_SUCCESS
        || binding.backend == nullptr) {
        error = CallError::LOADER_MISSING;
        return false;
    }
    if (binding.backend->abi_version != ABIX_LOADER_BACKEND_VERSION
        || (binding.backend->struct_size != 0 && binding.backend->struct_size < sizeof(abix_loader_backend))
        || binding.backend->open == nullptr
        || binding.backend->map == nullptr
        || binding.backend->unmap == nullptr) {
        error = CallError::LOADER_ABI_MISMATCH;
        return false;
    }

    if (options.resolver != 0) {
        binding.resolver = reinterpret_cast<const abix_symbol_resolver *>(options.resolver);
    } else {
        (void)abix_loader_registry_find_resolver(registry, options.loader_id, &binding.resolver);
    }
    if (options.integrity != 0) {
        binding.integrity = reinterpret_cast<const abix_integrity_provider *>(options.integrity);
    } else {
        (void)abix_loader_registry_find_integrity(registry, options.loader_id, &binding.integrity);
    }
    if (!valid_resolver(binding.resolver, error) || !valid_integrity(binding.integrity, error)) return false;

    if (options.mode != LoadMode::RAW
        && binding.resolver == nullptr
        && binding.backend->symbol == nullptr
        && binding.backend->image_view == nullptr) {
        error = CallError::RESOLVER_MISSING;
        return false;
    }
    return true;
}

// Verify the distributed bytes before any decrypt/open/map. The provider owns
// the signature format and keys; ABIX only supplies the artifact path, the
// digest output and the detached envelope bytes from LoadOptions.
inline CallError verify_artifact(const LoadOptions &options, const LoaderBinding &binding, const char *path) noexcept {
    if (binding.integrity == nullptr) return CallError::NONE;
    uint8_t digest[32]{};
    if (binding.integrity->artifact_digest(binding.integrity->ctx, path, digest) != ABIX_SUCCESS) {
        return CallError::INTEGRITY_FAILED;
    }
    if (binding.integrity->verify(binding.integrity->ctx, digest, options.signature, options.signature_size)
        != ABIX_SUCCESS) {
        return CallError::INTEGRITY_FAILED;
    }
    return CallError::NONE;
}

inline void close_image(Image *img) noexcept {
    if (img == nullptr) return;
    if (img->backend != nullptr && img->loader_image != nullptr) {
        (void)img->backend->unmap(img->backend->ctx, img->loader_image);
        img->loader_image = nullptr;
    }
    if (img->module.is_open()) (void)img->module.close();
}

inline void reclaim_image(void *p) noexcept {
    auto *img = static_cast<Image *>(p);
    img->index.destroy();
    close_image(img);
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
    uint32_t state = static_cast<uint32_t>(rcu::State::ZOMBIE);
    uint32_t writer_lock = 0;
    // Reclaim policy. The *duration* is configuration; every operation derives a
    // fresh deadline from it, so a configured timeout is never reused as an absolute
    // instant. 0 means unbounded, which is the default and keeps the batched
    // behaviour described in docs/abix/api.md.
    uint64_t reclaim_timeout_ms = 0;
    uint32_t last_reclaim = static_cast<uint32_t>(ReclaimOutcome::NOT_ATTEMPTED);
    // Canonical options snapshot: replaced under the writer lock on every
    // successful load/reload. A handle that outlives the Object still carries
    // the full value, and reload() inherits it without re-packing a word.
    LoadOptions options;
    // The explicit environment for this module. Defaults to the process runtime;
    // Object::load may replace it from LoadOptions::runtime before the first
    // image is published.
    rcu::DomainProxy domain;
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
    if (c == nullptr) return;
    auto &dom = c->domain;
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
        const bool done = dom.reclaimed_through(token, rcu::ReclaimClass::BATCHED);
        ReclaimOutcome outcome = ReclaimOutcome::DEFERRED_BATCHED;
        if (done) {
            outcome = ReclaimOutcome::RECLAIMED;
        } else if (bounded && !proven) {
            outcome = ReclaimOutcome::DEFERRED_TIMEOUT;
        }
        utils::store_release(&c->last_reclaim, static_cast<uint32_t>(outcome));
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
    Object(Object &&other) noexcept
        : _c(static_cast<SharedPtr<Control> &&>(other._c))
        , _path(static_cast<OwnedText &&>(other._path)) {}
    Object &operator=(Object &&other) noexcept {
        if (this != &other) {
            (void)unload_impl(/*bounded=*/false);
            _c = static_cast<SharedPtr<Control> &&>(other._c);
            _path = static_cast<OwnedText &&>(other._path);
        }
        return *this;
    }

    // Takes ownership of an already-open loader module. The Object owns the OS
    // handle from this point; the caller must not close it separately. No ABIX
    // table is consulted, so the resulting object is in raw mode.
    static StatusOr<Object> from_module(loader::Module &&module) noexcept {
        if (!module.is_open()) return StatusOr<Object>::failure(to_error_code(dll::CallError::INVALID));
        auto *img = ::skl::abix::mem::create<Image>();
        if (!img) return StatusOr<Object>::failure(to_error_code(dll::CallError::LOAD_FAILED));
        img->module = static_cast<loader::Module &&>(module);
        img->mode = LoadMode::RAW;
        Object object;
        LoadOptions options;
        options.mode = LoadMode::RAW;
        const char *path = img->module.path();
        if (!object.publish_image(img, rcu::State::ACTIVE, path, options)) {
            discard_image(img);
            return StatusOr<Object>::failure(to_error_code(dll::CallError::LOCK_TIMEOUT));
        }
        return object;
    }

    SharedPtr<Control> control() const noexcept { return _c; }

    // Load a module. The default options are the historical contract-only load;
    // raw mode must be requested explicitly. A failed load leaves the previous
    // image in place, which is what reload() already did.
    Status load(const char *path, const LoadOptions &options = {}) noexcept {
        if (!_c) return CallError::LOAD_FAILED;
        LoadOptions normalized = options;
        if (!detail::normalize_options(normalized)) {
            utils::log(utils::LogLevel::ERROR, "Object::load: invalid LoadOptions (abi 0x%08X, size %u)",
                static_cast<unsigned>(normalized.abi_version), static_cast<unsigned>(normalized.struct_size));
            return CallError::INVALID;
        }
        if (normalized.runtime != nullptr) _c->domain = rcu::DomainProxy(normalized.runtime);
        // The new module is loaded and indexed with no lock held, and the writer lock
        // is taken only for the swap (publish_image). Holding it across LoadLibrary +
        // the index build was the long critical section that made every other
        // operation's lock acquisition unbounded.
        CallError load_error = CallError::NONE;
        Image *new_img = load_image(path, normalized, &load_error);
        if (!new_img) {
            utils::log(utils::LogLevel::ERROR, "Object::load: failed to load module '%s'", path);
            return load_error;
        }
        // Read diagnostics before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0U;
        const bool raw = new_img->mode == LoadMode::RAW;
        const bool degraded = new_img->degraded;
        if (!publish_image(new_img, rcu::State::ACTIVE, path, normalized)) {
            discard_image(new_img);
            return CallError::LOCK_TIMEOUT;
        }
        utils::log(utils::LogLevel::INFO, "Object::load: loaded '%s' (%u entries, mode=%s%s)", path, entries,
            raw ? "raw" : "contract", degraded ? ", degraded" : "");
        return Status{};
    }

    // Unload the current image. Fails with `stale_handle` while any live handle
    // pins the Control, and with `lock_timeout` when a configured reclaim bound
    // expires before the writer lock can be taken.
    Status unload() noexcept { return unload_impl(/*bounded=*/true); }

    void force_unload() noexcept {
        if (!_c) return;
        utils::log(utils::LogLevel::WARN, "Object::force_unload: bypassing RCU, caller must ensure safety");
        // Deliberately unbounded: this is the path that must complete. The lock is
        // held only for the swap; the image is freed outside it.
        if (!lock_writer(/*bounded=*/false)) return;
        auto *img = utils::exchange_acq_rel(&_c->image, nullptr);
        utils::store_release(&_c->state, static_cast<uint32_t>(rcu::State::ZOMBIE));
        unlock_writer();
        if (img) {
            img->index.destroy();
            detail::close_image(img);
            ::skl::abix::mem::destroy(img);
        }
    }

    // Reload while inheriting the options snapshot of the current load. A raw
    // object therefore stays raw instead of silently returning to contract mode.
    Status reload(const char *path) noexcept {
        if (!_c) return CallError::LOAD_FAILED;
        if (!lock_writer(/*bounded=*/true)) return CallError::LOCK_TIMEOUT;
        LoadOptions inherited = _c->options;
        unlock_writer();
        return reload(path, inherited);
    }

    // Snapshot of the options that produced the current image. A reload without
    // explicit options inherits exactly this value.
    LoadOptions load_options() const noexcept {
        if (!_c) return {};
        if (!lock_writer(/*bounded=*/true)) return {};
        LoadOptions snapshot = _c->options;
        unlock_writer();
        return snapshot;
    }

    // Reload with explicit options; the new options become the inherited value
    // once the image is published.
    Status reload(const char *path, const LoadOptions &options) noexcept {
        if (!_c) return CallError::LOAD_FAILED;
        LoadOptions normalized = options;
        if (!detail::normalize_options(normalized)) {
            utils::log(utils::LogLevel::ERROR, "Object::reload: invalid LoadOptions (abi 0x%08X, size %u)",
                static_cast<unsigned>(normalized.abi_version), static_cast<unsigned>(normalized.struct_size));
            return CallError::INVALID;
        }
        if (normalized.runtime != nullptr) _c->domain = rcu::DomainProxy(normalized.runtime);
        utils::log(utils::LogLevel::INFO, "Object::reload: loading new module, then swap and retire old");

        CallError load_error = CallError::NONE;
        Image *new_img = load_image(path, normalized, &load_error);
        if (!new_img) {
            utils::log(utils::LogLevel::ERROR, "Object::reload: failed to load module '%s'", path);
            return load_error;
        }
        // Read diagnostics before publishing: once published, another operation
        // may retire the image and free it.
        const uint32_t entries = new_img->export_table ? new_img->export_table->count : 0U;
        const bool raw = new_img->mode == LoadMode::RAW;
        const bool degraded = new_img->degraded;
        if (!publish_image(new_img, rcu::State::ACTIVE, path, normalized)) {
            discard_image(new_img);
            return CallError::LOCK_TIMEOUT;
        }
        utils::log(utils::LogLevel::INFO, "Object::reload: reloaded '%s' (%u entries, mode=%s%s)", path, entries,
            raw ? "raw" : "contract", degraded ? ", degraded" : "");
        return Status{};
    }

    bool is_loaded() const noexcept {
        return _c
            && utils::load_acquire(&_c->state) == static_cast<uint32_t>(rcu::State::ACTIVE)
            && utils::load_acquire(&_c->image) != nullptr;
    }

    // Actual mode of the current image. `automatic` is resolved to the mode that
    // was used, so it never reports `automatic`; when nothing is loaded this
    // reports the default (contract).
    LoadMode load_mode() const noexcept {
        auto *img = _c ? utils::load_acquire(&_c->image) : nullptr;
        return img ? img->mode : LoadMode::CONTRACT;
    }
    // True only when an `automatic` load found no table and fell back to raw.
    bool is_degraded() const noexcept {
        auto *img = _c ? utils::load_acquire(&_c->image) : nullptr;
        return img != nullptr && img->degraded;
    }

    const runtime::Table *get_table() const noexcept {
        if (!_c) return nullptr;
        auto *img = utils::load_acquire(&_c->image);
        return img ? img->export_table : nullptr;
    }
    ModuleHandle module() const noexcept {
        if (!_c) return nullptr;
        auto *img = utils::load_acquire(&_c->image);
        return img ? img->module.native() : nullptr;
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
    void *find_symbol(const char *name) const noexcept {
        auto *img = image_acquire();
        return img != nullptr ? img->resolve(name) : nullptr;
    }

    // Raw metadata region of the current image. Only a custom backend can supply
    // one today; the built-in OS loader leaves it empty. The view is borrowed
    // from the image and must not outlive the next load/reload/unload. Callers
    // that cross a reload should copy the bytes while the image is current.
    MetadataRegion metadata() const noexcept {
        auto *img = image_acquire();
        if (img == nullptr) return {};
        return MetadataRegion{img->metadata_data, img->metadata_size};
    }

    bool metadata_available() const noexcept { return static_cast<bool>(metadata()); }

    // Fail-closed form for a contract gate: a missing region is an explicit
    // diagnostic, not an implicit pass.
    Status metadata_region(MetadataRegion &out) const noexcept {
        out = metadata();
        return out ? Status{} : dll::CallError::METADATA_UNAVAILABLE;
    }

    // Typed, lifetime-checked raw resolution. The lookup happens inside an RCU
    // read-side section and the returned handle pins the Control; its calls fail
    // with `table_changed` after a reload and `not_found` when the symbol is
    // missing. It performs no signature, version or layout validation: the
    // caller owns that contract. Defined in Function.h.
    template<typename Sig>
    StatusOr<RawFunction<Sig>> resolve_raw(const char *name) noexcept;

    Image *image_acquire() const noexcept { return _c ? utils::load_acquire(&_c->image) : nullptr; }

    uint32_t ref_count() const noexcept { return _c.use_count() > 0 ? _c.use_count() - 1 : 0; }

    const runtime::Table *enter_read() noexcept {
        auto &domain = _c ? _c->domain : rcu::DomainProxy::process();
        domain.enter();
        auto *img = _c ? utils::load_acquire(&_c->image) : nullptr;
        if (!img) {
            domain.exit();
            return nullptr;
        }
        return img->export_table;
    }

    void exit_read() noexcept {
        auto &domain = _c ? _c->domain : rcu::DomainProxy::process();
        domain.exit();
    }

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
        return _c ? static_cast<ReclaimOutcome>(utils::load_acquire(&_c->last_reclaim)) : ReclaimOutcome::NOT_ATTEMPTED;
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
    bool lock_writer(bool bounded) const noexcept {
        if (!_c) return false;
        if (!bounded || _c->reclaim_timeout_ms == 0) {
            while (!utils::cas_relaxed(&_c->writer_lock, 0U, 1U)) {}
            SKL_ABIX_TSAN_ACQUIRE(&_c->writer_lock);
            return true;
        }
        const rcu::Deadline deadline = rcu::Deadline::after_ms(_c->reclaim_timeout_ms);
        unsigned polls = 0;
        while (!utils::cas_relaxed(&_c->writer_lock, 0U, 1U)) {
            // Poll the clock rarely: a spin is cheap, an expired() read is not.
            if ((++polls & 0XFFU) == 0 && deadline.expired()) return false;
        }
        SKL_ABIX_TSAN_ACQUIRE(&_c->writer_lock);
        return true;
    }
    void unlock_writer() const noexcept {
        if (_c) {
            SKL_ABIX_TSAN_RELEASE(&_c->writer_lock);
            utils::store_relaxed(&_c->writer_lock, 0U);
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
        Image *previous = utils::exchange_acq_rel(&_c->image, new_img);
        utils::store_release(&_c->state, static_cast<uint32_t>(state));
        _c->options = options;
        if (path != nullptr) _path = static_cast<OwnedText &&>(next_path);
        unlock_writer();
        if (retired_out) *retired_out = previous;
        if (previous) detail::retire_image(_c.get(), previous);
        return true;
    }

    // Loads and indexes a module without touching the writer lock. Returns nullptr
    // on any failure; nothing is published in that case. The mode only controls
    // whether the ABIX table is required, skipped, or allowed to fall back; the
    // image mechanics are shared by the built-in loader and a custom backend.
    Image *load_image(const char *path, const LoadOptions &options, CallError *error = nullptr) noexcept {
        if (error != nullptr) *error = CallError::NONE;
        if (static_cast<uint8_t>(options.mode) > static_cast<uint8_t>(LoadMode::AUTOMATIC)) {
            utils::log(
                utils::LogLevel::ERROR, "Object::load: invalid load mode %u", static_cast<unsigned>(options.mode));
            if (error != nullptr) *error = CallError::INVALID;
            return nullptr;
        }

        detail::LoaderBinding binding;
        CallError bind_error = CallError::NONE;
        if (!detail::bind_loader(options, binding, bind_error)) {
            utils::log(utils::LogLevel::ERROR, "Object::load: loader selection failed (loader_id=%u, error=%s)",
                static_cast<unsigned>(options.loader_id), to_string(bind_error));
            if (error != nullptr) *error = bind_error;
            return nullptr;
        }

        // Verify before any backend open/decrypt or OS load. A failure never
        // reaches the loader, so an untrusted artifact gets no execution.
        if (const CallError integrity_error = detail::verify_artifact(options, binding, path);
            integrity_error != CallError::NONE) {
            utils::log(utils::LogLevel::ERROR, "Object::load: artifact integrity check failed for '%s'", path);
            if (error != nullptr) *error = integrity_error;
            return nullptr;
        }

        auto *img = ::skl::abix::mem::create<Image>();
        if (!img) {
            if (error != nullptr) *error = CallError::LOAD_FAILED;
            return nullptr;
        }
        img->backend = binding.backend;
        img->resolver = binding.resolver;
        img->integrity = binding.integrity;
        img->nodelete = options.nodelete;

        if (binding.backend != nullptr) {
            abix_loader_image *loader_image = nullptr;
            if (binding.backend->open(binding.backend->ctx, path, &loader_image) != ABIX_SUCCESS
                || loader_image == nullptr) {
                if (error != nullptr) *error = CallError::IMAGE_INVALID;
                discard_image(img);
                return nullptr;
            }
            img->loader_image = loader_image;
            if (binding.backend->map(binding.backend->ctx, loader_image) != ABIX_SUCCESS) {
                if (error != nullptr) *error = CallError::IMAGE_INVALID;
                discard_image(img);
                return nullptr;
            }
            if (binding.backend->image_view != nullptr) {
                const void *base = nullptr;
                size_t size = 0;
                const bool viewed =
                    binding.backend->image_view(binding.backend->ctx, loader_image, &base, &size) == ABIX_SUCCESS
                    && base != nullptr
                    && size != 0;
                if (viewed) {
                    img->image_resolver.reset(base, size);
                } else if (binding.resolver == nullptr && binding.backend->symbol == nullptr) {
                    // No resolver, no backend symbol source and no image view:
                    // fail closed instead of pretending symbol lookup can work.
                    if (error != nullptr) *error = CallError::IMAGE_INVALID;
                    discard_image(img);
                    return nullptr;
                }
            }
            if (binding.backend->run_initializers != nullptr
                && binding.backend->run_initializers(binding.backend->ctx, loader_image) != ABIX_SUCCESS) {
                if (error != nullptr) *error = CallError::IMAGE_INVALID;
                discard_image(img);
                return nullptr;
            }
            if (binding.backend->metadata != nullptr) {
                const uint8_t *data = nullptr;
                size_t size = 0;
                if (binding.backend->metadata(binding.backend->ctx, loader_image, &data, &size) == ABIX_SUCCESS
                    && data != nullptr
                    && size != 0) {
                    img->metadata_data = data;
                    img->metadata_size = size;
                }
                // A missing region is not a load failure here. Phase C turns it
                // into METADATA_UNAVAILABLE when a contract gate needs metadata_id.
            }
        } else {
            loader::Options loader_options;
            loader_options.lazy = options.lazy;
            loader_options.global = options.global;
            loader_options.nodelete = options.nodelete;
            auto opened = loader::Module::open(path, loader_options);
            if (!opened) {
                if (error != nullptr) *error = CallError::LOAD_FAILED;
                discard_image(img);
                return nullptr;
            }
            img->module = static_cast<loader::Module &&>(*opened);
        }

        const bool custom = binding.backend != nullptr;
        const runtime::Table *t = nullptr;
        LoadMode actual_mode = options.mode;
        bool degraded = false;
        if (options.mode != LoadMode::RAW) {
            auto getter = reinterpret_cast<const runtime::Table *(*)(void)>(img->resolve(TABLE_GETTER.data()));
            if (getter) t = getter();
            // A present but malformed table is always a hard failure, including
            // under automatic: a broken contract must not be mistaken for "no
            // contract".
            if (t && (t->magic != TABLE_MAGIC || t->format_version != TABLE_FORMAT_VERSION)) {
                if (error != nullptr) *error = custom ? CallError::IMAGE_INVALID : CallError::LOAD_FAILED;
                discard_image(img);
                return nullptr;
            }
            if (options.mode == LoadMode::CONTRACT && t == nullptr) {
                if (error != nullptr) *error = custom ? CallError::IMAGE_INVALID : CallError::LOAD_FAILED;
                discard_image(img);
                return nullptr;
            }
            if (options.mode == LoadMode::AUTOMATIC) {
                if (t == nullptr) {
                    actual_mode = LoadMode::RAW;
                    degraded = true;
                    utils::log(utils::LogLevel::WARN,
                        "Object::load: '%s' has no ABIX table; automatic mode degraded to raw", path);
                } else {
                    actual_mode = LoadMode::CONTRACT;
                }
            }
        } else {
            // raw never consults the getter, even if the image exports one.
            actual_mode = LoadMode::RAW;
        }

        img->export_table = t;
        img->index = {};
        img->mode = actual_mode;
        img->degraded = degraded;
        if (t && t->count >= skl::abix::HASH_THRESHOLD) img->index.build(*t);
        return img;
    }

    // Frees an image that was never published, so no reader can observe it: no
    // grace period is needed.
    static void discard_image(Image *img) noexcept {
        if (!img) return;
        img->index.destroy();
        detail::close_image(img);
        ::skl::abix::mem::destroy(img);
    }

    // Detaches the image under the writer lock and retires it outside. `bounded`
    // selects whether a configured reclaim timeout also bounds the lock wait; the
    // destructor passes false because it must complete.
    Status unload_impl(bool bounded) noexcept {
        if (!_c) return CallError::NOT_LOADED;
        if (_c.use_count() > 1) {
            utils::log(utils::LogLevel::WARN, "Object::unload: %u live handles, cannot unload", _c.use_count() - 1);
            return CallError::STALE_HANDLE;
        }
        if (!lock_writer(bounded)) return CallError::LOCK_TIMEOUT;
        Image *old = utils::exchange_acq_rel(&_c->image, nullptr);
        utils::store_release(&_c->state, static_cast<uint32_t>(rcu::State::ZOMBIE));
        unlock_writer();
        if (old) {
            if (old->nodelete) {
                utils::log(
                    utils::LogLevel::INFO, "Object::unload: released the reference; nodelete keeps the image mapped");
            }
            detail::retire_image(_c.get(), old);
            utils::log(utils::LogLevel::INFO, "Object::unload: unloaded");
        }
        return Status{};
    }

    SharedPtr<Control> _c;
    OwnedText _path;
};

}   // namespace skl::abix::dll
