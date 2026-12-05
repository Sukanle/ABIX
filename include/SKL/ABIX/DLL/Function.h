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
#ifndef SKL_ABIX_DLL_FUNCTION_H
#define SKL_ABIX_DLL_FUNCTION_H

#include <string.h>

#include "SKL/ABIX/Contract/View.h"
#include "SKL/ABIX/Runtime/Search.h"
#include "SKL/ABIX/DLL/FnSig.h"
#include "SKL/ABIX/DLL/Object.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Error/Status.h"
#include "SKL/ABIX/Error/StatusOr.h"

namespace skl::abix::dll {

template<cc::tag C, typename Sig>
class FunctionCC;

template<cc::tag C, typename Sig>
class BoundFunctionCC;

// A raw function pointer plus the image it was resolved from. A reload swaps
// `Control::image`; `valid()` then reports false instead of letting a caller
// invoke a pointer whose module may be on its way out. Take `.fn` only after
// checking `valid()`. This is a pointer snapshot, not a callable handle; use
// `Object::resolve_raw<Sig>()` for the lifetime-checked callable form.
template<typename FnPtr>
struct RawPointer {
    FnPtr fn = nullptr;
    const Image *image = nullptr;
    const Control *control = nullptr;

    [[nodiscard]] bool valid() const noexcept {
        return fn != nullptr && image != nullptr && control != nullptr && util::load_acquire(&control->image) == image;
    }
    [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
};

// A callable, lifetime-checked handle for a C-linkage symbol resolved without an
// ABIX table. It is the raw-mode counterpart of `Function`: the same RCU and
// image-identity checks protect the call, but no name hash, signature, version,
// layout or interface validation is performed. The caller owns that contract.
template<typename Sig>
class RawFunction;

template<typename R, typename... Args>
class RawFunction<R(Args...)> {
    using FnPtr = R (*)(Args...);

public:
    RawFunction() noexcept = default;
    RawFunction(const RawFunction &) noexcept = default;
    RawFunction &operator=(const RawFunction &) noexcept = default;
    RawFunction(RawFunction &&) noexcept = default;
    RawFunction &operator=(RawFunction &&) noexcept = default;

    [[nodiscard]] bool valid() const noexcept {
        return _control
            && _image
            && _fn
            && util::load_acquire(&_control->state) == static_cast<uint32_t>(rcu::State::active)
            && util::load_acquire(&_control->image) == _image;
    }
    [[nodiscard]] explicit operator bool() const noexcept { return valid(); }

    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(Args... args) const noexcept {
        R result{};
        const CallError error = invoke(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(to_error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(Args... args) const noexcept {
        return Status{to_error_code(invoke(nullptr, args...))};
    }

    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return StatusOr<R>::failure(to_error_code(guard_error));
        R result{};
        const CallError error = invoke_guarded(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(to_error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{to_error_code(guard_error)};
        return Status{to_error_code(invoke_guarded(nullptr, args...))};
    }

    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(Out &out, Args... args) const noexcept {
        return Status{to_error_code(invoke(&out, args...))};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(Args... args) const noexcept {
        return Status{to_error_code(invoke(nullptr, args...))};
    }

    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Out &out, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{to_error_code(guard_error)};
        return Status{to_error_code(invoke_guarded(&out, args...))};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{to_error_code(guard_error)};
        return Status{to_error_code(invoke_guarded(nullptr, args...))};
    }

    // Explicit pointer escape hatch. The same caveat as Function::raw(): the
    // returned pointer has no lifetime protection.
    [[nodiscard]] RawPointer<FnPtr> raw() const noexcept {
        if (!valid()) return {};
        return RawPointer<FnPtr>{_fn, _image, _control.get()};
    }

private:
    friend class Object;

    RawFunction(SharedPtr<Control> control, const Image *image, FnPtr fn) noexcept
        : _control(static_cast<SharedPtr<Control> &&>(control))
        , _image(image)
        , _fn(fn) {}

    static CallError validate_guard(const rcu::LockGuard &guard) noexcept {
        if (!guard.valid()) return CallError::invalid;
        if (&guard.domain() != &rcu::Domain::instance()) return CallError::invalid;
        return CallError::none;
    }

    CallError invoke(R *out, Args... args) const noexcept {
        if (!_control) return CallError::not_loaded;
        rcu::LockGuard guard(rcu::Domain::instance());
        if (!guard.valid()) return CallError::runtime_unavailable;
        return invoke_guarded(out, args...);
    }

    CallError invoke_guarded(R *out, Args... args) const noexcept {
        if (!_control || !_image || !_fn) return CallError::not_loaded;
        if (util::load_acquire(&_control->state) != static_cast<uint32_t>(rcu::State::active))
            return CallError::not_loaded;
        const Image *image = util::load_acquire(&_control->image);
        if (image == nullptr) return CallError::unloading;
        if (image != _image) return CallError::table_changed;
        if constexpr (std::is_void_v<R>) {
            _fn(args...);
        } else {
            R result = _fn(args...);
            *out = static_cast<R &&>(result);
        }
        return CallError::none;
    }

    SharedPtr<Control> _control;
    const Image *_image = nullptr;
    FnPtr _fn = nullptr;
};

template<typename Sig>
StatusOr<RawFunction<Sig>> Object::resolve_raw(const char *name) noexcept {
    using Handle = RawFunction<Sig>;
    using FnPtr = typename Handle::FnPtr;
    if (name == nullptr) return StatusOr<Handle>::failure(to_error_code(CallError::invalid));
    if (!_c) return StatusOr<Handle>::failure(to_error_code(CallError::not_loaded));

    // The lookup runs inside the read-side section: outside it, a concurrent
    // reload could retire (and eventually unmap) the image between the symbol
    // lookup and the returned handle.
    rcu::LockGuard guard(rcu::Domain::instance());
    if (!guard.valid()) return StatusOr<Handle>::failure(to_error_code(CallError::runtime_unavailable));
    Image *image = util::load_acquire(&_c->image);
    if (image == nullptr) return StatusOr<Handle>::failure(to_error_code(CallError::not_loaded));

    void *symbol = image->module.symbol(name);
    if (symbol == nullptr) return StatusOr<Handle>::failure(to_error_code(CallError::not_found));
    FnPtr fn = reinterpret_cast<FnPtr>(symbol);
    return StatusOr<Handle>{Handle(_c, image, fn)};
}

template<cc::tag C, typename R, typename... Args>
class FunctionCC<C, R(Args...)> {
    static constexpr runtime::sig_t _sig = FnSig<R(Args...), C>::value;
    using FnPtr = R (*)(Args...);

public:
    FunctionCC() noexcept = default;
    FunctionCC(Object &lib, const char *name, runtime::version_t ver = 0) noexcept { resolve(lib, name, ver); }
    ~FunctionCC() noexcept { release_lib(); }
    FunctionCC(const FunctionCC &) = delete;
    FunctionCC &operator=(const FunctionCC &) = delete;
    FunctionCC(FunctionCC &&o) noexcept
        : _control(static_cast<SharedPtr<Control> &&>(o._control))
        , _name(static_cast<OwnedText &&>(o._name))
        , _name_hash(o._name_hash)
        , _index(o._index)
        , _valid(o._valid) {
        o._name.clear();
        o._name_hash = 0;
        o._index = ~runtime::index_t{0};
        o._valid = false;
        o._verified_image = nullptr;
    }
    FunctionCC &operator=(FunctionCC &&o) noexcept {
        if (this != &o) {
            release_lib();
            _control = static_cast<SharedPtr<Control> &&>(o._control);
            _name = static_cast<OwnedText &&>(o._name);
            _name_hash = o._name_hash;
            _index = o._index;
            _valid = o._valid;
            _verified_image = nullptr;
            o._name.clear();
            o._name_hash = 0;
            o._index = ~runtime::index_t{0};
            o._valid = false;
            o._verified_image = nullptr;
        }
        return *this;
    }

    Status resolve(Object &lib, const char *name, runtime::version_t ver = 0) noexcept {
        return try_resolve(lib, name, ver);
    }

    // Explicit form: returns the resolve result. Use this when the failure must be
    // propagated at a module or binding boundary.
    [[nodiscard]] Status try_resolve(Object &lib, const char *name, runtime::version_t ver = 0) noexcept {
        release_lib();
        if (name == nullptr) return CallError::invalid;
        _control = lib.control();
        if (!_name.assign(name)) return CallError::load_failed;
        // The table stores (and the index probes) the 32-bit folded name hash, so
        // cache that form explicitly: find_index() below takes it, which keeps the
        // hash from being recomputed on every resolve.
        _name_hash = runtime::name_hash(name);
        _index = ~runtime::index_t{0};
        _valid = false;
        if (!_control) return CallError::load_failed;

        rcu::LockGuard guard(rcu::Domain::instance());
        Image *image = util::load_acquire(&_control->image);
        if (!image) return CallError::not_loaded;
        const runtime::Table *t = image->export_table;
        if (!t) return CallError::not_loaded;

        runtime::index_t idx = ~runtime::index_t{0};
        // `contract::View` is the linear contract path; the hash index stays in
        // the dll layer for large tables. Both return the same result shape.
        runtime::LookupResult r;
        if (image->index.valid()) {
            r = runtime::find_hash(*t, image->index, name, _name_hash, _sig, ver, idx);
        } else {
            r = contract::View::from_table(t).find(name, _name_hash, _sig, ver, idx);
        }
        switch (r) {
            case runtime::LookupResult::ok:
                _index = idx;
                _valid = true;
                return CallError::none;
            case runtime::LookupResult::sig_mismatch:     _index = idx; return CallError::sig_mismatch;
            case runtime::LookupResult::version_mismatch: return CallError::version_mismatch;
            case runtime::LookupResult::not_found:        return CallError::not_found;
            default:                                      return CallError::load_failed;
        }
    }

    bool valid() const noexcept {
        return _valid
            && _control
            && util::load_acquire(&_control->state) == static_cast<uint32_t>(rcu::State::active)
            && util::load_acquire(&_control->image) != nullptr;
    }
    explicit operator bool() const noexcept { return valid(); }
    runtime::index_t index() const noexcept { return _index; }
    uint64_t handle_id() const noexcept { return static_cast<uint64_t>(_index); }

    // Validate the cached name/hash/signature once and return a callable that
    // holds (control, image, index, raw pointer). The bound call still enters the
    // RCU read-side section and checks that the image is still current, but it
    // does not repeat strcmp/hash/signature checks on every call. Rebind after a
    // reload; a bound handle from the old image fails with table_changed.
    [[nodiscard]] BoundFunctionCC<C, R(Args...)> bind() const noexcept;

    // The pointer is handed out *after* the read-side section has been released, so
    // nothing ties it to a live image: it is only valid while the image it came from
    // is still the current one. A `reload()` (or `unload()` from another thread)
    // invalidates it. Use `call()`, which revalidates on every call, or hold an
    // Interface lease, if the target has to stay valid across reloads.
    RawPointer<FnPtr> raw() const noexcept {
        if (!valid()) return {};
        rcu::LockGuard guard(rcu::Domain::instance());
        auto *image = util::load_acquire(&_control->image);
        if (!image || !image->export_table) return {};
        if (_index >= image->export_table->count) return {};
        const auto &e = image->export_table->entries[_index];
        FnPtr fn = nullptr;
        memcpy(&fn, &e.fnptr, sizeof(fn));
        return RawPointer<FnPtr>{fn, image, _control.get()};
    }

    // Checked call. The non-void overload returns StatusOr<R> so a valid
    // zero/null payload is distinguishable from a failure; the void overload
    // returns Status. Use try_call(out, ...) when an output reference is more
    // convenient.
    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(Args... args) const noexcept {
        R result{};
        const CallError error = invoke(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(Args... args) const noexcept {
        return Status{error_code(invoke(nullptr, args...))};
    }

    // Guarded call: the caller already holds `guard`, so this skips the internal
    // enter/exit but keeps the image/entry/signature validation. The guard must
    // protect `Domain::instance()` on this thread and stay alive for the call.
    // Hold it for a bounded batch; do not block inside it. Release checks the
    // domain only, so thread affinity is a precondition there rather than a
    // runtime check (Debug additionally rejects a guard owned by another
    // thread).
    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return StatusOr<R>::failure(error_code(guard_error));
        R result{};
        const CallError error = invoke_guarded(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(nullptr, args...)};
    }

    // Explicit call form. Returns the failure reason and leaves `out` untouched
    // when the call was not made.
    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(Out &out, Args... args) const noexcept {
        return invoke(&out, args...);
    }

    // Void-returning explicit form.
    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(Args... args) const noexcept {
        return invoke(nullptr, args...);
    }

    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Out &out, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(&out, args...)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(nullptr, args...)};
    }

private:
    static constexpr ErrorCode error_code(CallError error) noexcept {
        return error == CallError::none ? success() : ErrorCode{call_domain, static_cast<int32_t>(error), 0};
    }

    // Guard preconditions. A mismatch is a caller precondition violation and is
    // reported as `invalid`, so the numeric CallError surface stays unchanged.
    // A destroyed guard has its member cleared, so a stale `valid()` fails in
    // every build; Debug also checks the calling thread's construction ledger.
    // Using a destroyed guard is still undefined behavior, not a supported path.
    static CallError validate_guard(const rcu::LockGuard &guard) noexcept {
        if (!guard.valid()) return CallError::invalid;
        if (&guard.domain() != &rcu::Domain::instance()) return CallError::invalid;
        return CallError::none;
    }

    // Shared call body for a caller that already holds a read-side section.
    // `out` is null for a void return; every failure is reported through the
    // return value, never through TLS.
    CallError invoke_guarded(R *out, Args... args) const noexcept {
        if (!_control) return CallError::not_loaded;

        // Fast path. The section is already held, so confirm the cached snapshot
        // with a single relaxed load. `_index` is reused only when the current
        // image is the one it was validated against *and* the entry still carries
        // the resolved name and signature. The 32-bit `name_hash` is only a
        // filter, not an identity: keep the `strcmp` so a hash collision or a
        // reloaded index cannot turn into a call to the wrong function.
        //
        // The callee must not let an exception escape: a C ABI boundary is not an
        // exception boundary. The guard's destructor would still release the
        // section on unwind, but throwing through the callee is not supported.
        const Image *image = util::load_acquire(&_control->image);
        if (image != nullptr
            && image == util::load_relaxed(&_verified_image)
            && image->export_table != nullptr
            && _index < image->export_table->count) {
            const auto &entry = image->export_table->entries[_index];
            if (entry.name_hash == _name_hash
                && entry.sig == _sig
                && entry.fnptr != 0
                && entry.name != nullptr
                && strcmp(entry.name, _name.c_str()) == 0) {
                FnPtr verified = nullptr;
                memcpy(&verified, &entry.fnptr, sizeof(verified));
                if constexpr (std::is_void_v<R>) {
                    verified(args...);
                } else {
                    R result = verified(args...);
                    *out = static_cast<R &&>(result);
                }
                return CallError::none;
            }
        }

        // Slow path: full re-validation (state, table, bounds, hash + sig + name).
        if (util::load_acquire(&_control->state) != static_cast<uint32_t>(rcu::State::active))
            return CallError::not_loaded;
        // Read the image *before* the table: the snapshot recorded below can then
        // only be older than the table it was validated against, and an image
        // that moved in between simply fails the pointer comparison next time.
        const Image *validated_against = util::load_acquire(&_control->image);
        if (validated_against == nullptr || validated_against->export_table == nullptr) return CallError::unloading;
        const auto *t = validated_against->export_table;
        if (_index >= t->count) return CallError::table_changed;
        const auto &e = t->entries[_index];
        if (e.name_hash != _name_hash || e.sig != _sig || strcmp(e.name, _name.c_str()) != 0)
            return CallError::table_changed;
        if (e.fnptr == 0) return CallError::invalid;
        FnPtr fn = nullptr;
        memcpy(&fn, &e.fnptr, sizeof(fn));
        util::store_relaxed(&_verified_image, validated_against);
        if constexpr (std::is_void_v<R>) {
            fn(args...);
        } else {
            R ret = fn(args...);
            *out = static_cast<R &&>(ret);
        }
        return CallError::none;
    }

    // Ordinary call: establish the section, then share the guarded body.
    CallError invoke(R *out, Args... args) const noexcept {
        if (!_control) return CallError::not_loaded;
        rcu::LockGuard guard(rcu::Domain::instance());
        if (!guard.valid()) return CallError::runtime_unavailable;
        return invoke_guarded(out, args...);
    }

    void release_lib() noexcept {
        _control = SharedPtr<Control>{};
        _name.clear();
        _name_hash = 0;
        _index = ~runtime::index_t{0};
        _valid = false;
        _verified_image = nullptr;
    }

    SharedPtr<Control> _control;
    // Owned copy: callers may pass a temporary std::string::c_str().
    OwnedText _name;
    runtime::name_hash_t _name_hash = 0;
    runtime::index_t _index = ~runtime::index_t{0};
    bool _valid = false;
    // `Image` against which `_index` was last validated, or nullptr. Only one
    // pointer is needed: `Object` swaps `_control->image` on every load, reload,
    // unload and force-unload, so an unchanged pointer means unchanged entries.
    // It is a hint, re-confirmed by the entry's name hash and signature before a
    // call, and `mutable` because `call()` is const and may be called from
    // several threads. Access goes through the `util::` atomic helpers, and every
    // lifecycle path (resolve / move / release) clears it.
    mutable const Image *_verified_image = nullptr;
};

// A validated snapshot of one Function entry. It is copyable and holds a strong
// reference to Control, so it can outlive the Function handle that produced it.
// The bound path is intentionally narrower than Function::call():
//   * bind() does the full name/hash/signature validation once;
//   * call() enters the RCU section and checks state + image identity;
//   * the entry name is never compared again.
// A reload or unload invalidates the snapshot; rebind to follow the new image.
template<cc::tag C, typename R, typename... Args>
class BoundFunctionCC<C, R(Args...)> {
    using FnPtr = R (*)(Args...);

public:
    BoundFunctionCC() noexcept = default;
    BoundFunctionCC(const BoundFunctionCC &) noexcept = default;
    BoundFunctionCC &operator=(const BoundFunctionCC &) noexcept = default;
    BoundFunctionCC(BoundFunctionCC &&) noexcept = default;
    BoundFunctionCC &operator=(BoundFunctionCC &&) noexcept = default;

    [[nodiscard]] bool valid() const noexcept {
        return _control
            && _image
            && _fn
            && util::load_acquire(&_control->state) == static_cast<uint32_t>(rcu::State::active)
            && util::load_acquire(&_control->image) == _image;
    }
    [[nodiscard]] explicit operator bool() const noexcept { return valid(); }
    [[nodiscard]] runtime::index_t index() const noexcept { return _index; }
    [[nodiscard]] uint64_t handle_id() const noexcept { return static_cast<uint64_t>(_index); }

    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(Args... args) const noexcept {
        R result{};
        const CallError error = invoke(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(Args... args) const noexcept {
        return Status{error_code(invoke(nullptr, args...))};
    }

    template<typename U = R, std::enable_if_t<!std::is_void_v<U>, int> = 0>
    StatusOr<R> call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return StatusOr<R>::failure(error_code(guard_error));
        R result{};
        const CallError error = invoke_guarded(&result, args...);
        if (error != CallError::none) return StatusOr<R>::failure(error_code(error));
        return StatusOr<R>{static_cast<R &&>(result)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(nullptr, args...)};
    }

    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(Out &out, Args... args) const noexcept {
        return invoke(&out, args...);
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(Args... args) const noexcept {
        return invoke(nullptr, args...);
    }

    template<typename Out, typename U = R, std::enable_if_t<!std::is_void_v<U> && std::is_same_v<Out, U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Out &out, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(&out, args...)};
    }

    template<typename U = R, std::enable_if_t<std::is_void_v<U>, int> = 0>
    Status try_call(rcu::LockGuard &guard, Args... args) const noexcept {
        const CallError guard_error = validate_guard(guard);
        if (guard_error != CallError::none) return Status{guard_error};
        return Status{invoke_guarded(nullptr, args...)};
    }

private:
    template<cc::tag, typename>
    friend class FunctionCC;

    BoundFunctionCC(SharedPtr<Control> control, const Image *image, runtime::index_t index, FnPtr fn) noexcept
        : _control(static_cast<SharedPtr<Control> &&>(control))
        , _image(image)
        , _index(index)
        , _fn(fn) {}

    static constexpr ErrorCode error_code(CallError error) noexcept {
        return error == CallError::none ? success() : ErrorCode{call_domain, static_cast<int32_t>(error), 0};
    }

    static CallError validate_guard(const rcu::LockGuard &guard) noexcept {
        if (!guard.valid()) return CallError::invalid;
        if (&guard.domain() != &rcu::Domain::instance()) return CallError::invalid;
        return CallError::none;
    }

    CallError invoke(R *out, Args... args) const noexcept {
        if (!_control) return CallError::not_loaded;
        rcu::LockGuard guard(rcu::Domain::instance());
        if (!guard.valid()) return CallError::runtime_unavailable;
        return invoke_guarded(out, args...);
    }

    CallError invoke_guarded(R *out, Args... args) const noexcept {
        if (!_control || !_image || !_fn) return CallError::not_loaded;
        if (util::load_acquire(&_control->state) != static_cast<uint32_t>(rcu::State::active))
            return CallError::not_loaded;
        const Image *image = util::load_acquire(&_control->image);
        if (image == nullptr) return CallError::unloading;
        if (image != _image) return CallError::table_changed;
        if constexpr (std::is_void_v<R>) {
            _fn(args...);
        } else {
            R result = _fn(args...);
            *out = static_cast<R &&>(result);
        }
        return CallError::none;
    }

    SharedPtr<Control> _control;
    const Image *_image = nullptr;
    runtime::index_t _index = ~runtime::index_t{0};
    FnPtr _fn = nullptr;
};

template<cc::tag C, typename R, typename... Args>
BoundFunctionCC<C, R(Args...)> FunctionCC<C, R(Args...)>::bind() const noexcept {
    if (!_control) return {};
    rcu::LockGuard guard(rcu::Domain::instance());
    if (!guard.valid()) return {};
    if (util::load_acquire(&_control->state) != static_cast<uint32_t>(rcu::State::active)) return {};
    const Image *image = util::load_acquire(&_control->image);
    if (!image || !image->export_table) return {};
    if (_index >= image->export_table->count) return {};
    const auto &entry = image->export_table->entries[_index];
    if (entry.name_hash != _name_hash
        || entry.sig != _sig
        || entry.fnptr == 0
        || entry.name == nullptr
        || strcmp(entry.name, _name.c_str()) != 0)
        return {};
    FnPtr fn = nullptr;
    memcpy(&fn, &entry.fnptr, sizeof(fn));
    return BoundFunctionCC<C, R(Args...)>(_control, image, _index, fn);
}

template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
using BoundFunction = BoundFunctionCC<C, Sig>;

template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
class Function : public FunctionCC<C, Sig> {
    using BaseType = FunctionCC<C, Sig>;

public:
    Function() noexcept = default;
    Function(Object &lib, const char *name, runtime::version_t ver = 0) noexcept { BaseType::resolve(lib, name, ver); }
    Function(Function &&) noexcept = default;
    Function &operator=(Function &&) noexcept = default;
    Function(const Function &) = delete;
    Function &operator=(const Function &) = delete;
};

}   // namespace skl::abix::dll
#endif
