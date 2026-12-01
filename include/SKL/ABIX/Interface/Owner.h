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
#ifndef SKL_ABIX_INTERFACE_OWNER_H
#define SKL_ABIX_INTERFACE_OWNER_H

#include <stdint.h>

#include "SKL/ABIX/Interface/Lease.h"
#include "SKL/ABIX/Interface/OwnerLeaseABI.h"

// ABIX Interface layer — the owner ABI.
//
// Interface ABI answers "through what contract do I call this object"; the
// owner ABI answers "who owns it, who releases it, and where does the releasing
// code live". They are separate contracts.
//
// Rules this encodes:
//   * release must return to the creator's allocation domain — a consumer must
//     never free() or delete the pointer, and must never infer a deallocator
//     from the address or the layout;
//   * an object handle keeps the creating module loaded for as long as it
//     lives, so a long-lived object cannot outlive its destroy entry.
//
// Only three modes are formalised: borrowed, owned and copied. Shared/weak
// ownership is deliberately out of scope.

namespace skl::abix::owner {

using skl::abix::poly::acquire_lease;
using skl::abix::poly::invalid_module_instance;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleInstanceId;
using skl::abix::poly::ModuleLease;

constexpr uint32_t abix_owner_abi_version = ABIX_OWNER_ABI_VERSION;

enum class mode : uint32_t {
    borrowed = 0,   // non-owning reference; the borrower must not release it
    owned = 1,      // exclusive ownership transferred; released through destroy
    copied = 2,     // independent copy; released through its own destroy
};

static_assert(static_cast<uint32_t>(mode::borrowed) == ABIX_OWNER_BORROWED, "owner mode ABI changed");
static_assert(static_cast<uint32_t>(mode::owned) == ABIX_OWNER_OWNED, "owner mode ABI changed");
static_assert(static_cast<uint32_t>(mode::copied) == ABIX_OWNER_COPIED, "owner mode ABI changed");

constexpr const char *to_string(mode value) noexcept {
    switch (value) {
        case mode::borrowed: return "borrowed";
        case mode::owned:    return "owned";
        case mode::copied:   return "copied";
    }
    return "unknown";
}

// The creator's destruction entry, with a fixed C ABI. The creator owns both the
// allocation and the deallocator; the consumer only calls this.
using destroy_fn = ::abix_owner_destroy_fn;

// The canonical owner handle is the C-visible `abix_owner_handle`. This alias
// keeps the C++ spelling without introducing a second layout. `object` is opaque
// to the consumer; `destroy` is the creator's release binding (required for
// owned, optional for copied); `module_instance` is the creator's load identity.
using handle = ::abix_owner_handle;

inline bool valid(const handle &value) noexcept { return value.object != nullptr; }

inline handle make_borrowed(void *object) noexcept {
    return {object, static_cast<uint32_t>(mode::borrowed), 0, nullptr, invalid_module_instance};
}
inline handle make_owned(
    void *object, destroy_fn destroy, ModuleInstanceId module_instance = invalid_module_instance) noexcept {
    return {object, static_cast<uint32_t>(mode::owned), 0, destroy, module_instance};
}
inline handle make_copied(
    void *object, destroy_fn destroy, ModuleInstanceId module_instance = invalid_module_instance) noexcept {
    return {object, static_cast<uint32_t>(mode::copied), 0, destroy, module_instance};
}

// Runtime owner guard: the creator's POD handle plus a module lease that keeps
// the destroying module loaded for as long as the object lives.
//
// API-07: an owned/copied handle can only be adopted with the creating module's
// lifecycle control, and the adoption fails (returns an invalid ref) when a
// lease cannot be acquired. The invariant is therefore "owns() implies
// leased()", which is what makes release safe: if the module is already
// draining, `release()` never calls a destroy entry that may live in a module
// the host is about to unmap. A creation that fails returns an invalid handle
// (object == nullptr) rather than a partial one. `destroy` returns void: a
// release cannot fail, so any failure must be reported at creation time.
class guard {
public:
    guard() noexcept = default;
    guard(const guard &) = delete;
    guard &operator=(const guard &) = delete;
    guard(guard &&other) noexcept
        : _handle(other._handle)
        , _lease(static_cast<ModuleLease &&>(other._lease)) {
        other._handle = {};
    }
    guard &operator=(guard &&other) noexcept {
        if (this != &other) {
            release();
            _handle = other._handle;
            _lease = static_cast<ModuleLease &&>(other._lease);
            other._handle = {};
        }
        return *this;
    }
    ~guard() { release(); }

    // Adopt a creator-returned handle together with the creating module's lease.
    // This is the only way to adopt an owning handle: there is deliberately no
    // overload that takes an owned handle without a `ModuleControl`.
    //
    // On failure (the module is not active, so no lease can be acquired) the
    // returned ref is invalid and the caller still owns the raw handle; destroy
    // was not called and no lease was taken.
    static guard adopt(const handle &value, ModuleControl &control) noexcept {
        guard result;
        if (value.object == nullptr) return result;
        const mode kind = static_cast<mode>(value.mode);
        if (kind == mode::borrowed) {
            result._handle = value;
            result._lease = acquire_lease(control);
            return result;
        }
        ModuleLease lease = acquire_lease(control);
        if (!lease.valid()) return result;   // never own without a live lease
        result._handle = value;
        result._lease = static_cast<ModuleLease &&>(lease);
        return result;
    }

    // Borrow without taking ownership. A lease is optional: a borrowed handle is
    // only valid while the caller can prove the module is alive by other means.
    static guard adopt_borrowed(const handle &value, ModuleControl *control = nullptr) noexcept {
        guard result;
        if (value.object == nullptr) return result;
        result._handle = value;
        if (control != nullptr) result._lease = acquire_lease(*control);
        return result;
    }

    static guard borrow(void *object, ModuleControl *control = nullptr) noexcept {
        return adopt_borrowed(make_borrowed(object), control);
    }

    bool valid() const noexcept { return _handle.object != nullptr; }
    void *object() const noexcept { return _handle.object; }
    mode ownership() const noexcept { return static_cast<mode>(_handle.mode); }
    bool owns() const noexcept { return ownership() == mode::owned || ownership() == mode::copied; }
    bool leased() const noexcept { return _lease.valid(); }
    // The invariant this type maintains: an owning ref always has a live lease.
    bool safe_to_destroy() const noexcept { return !owns() || _lease.valid(); }
    const handle &raw() const noexcept { return _handle; }

    // Release exactly once: for an owned/copied handle call the creator's
    // destroy entry, then drop the module lease. A borrowed handle is not
    // destroyed (the borrower never owned it). Releasing twice is a no-op
    // because the handle is cleared.
    //
    // If the invariant were ever broken (no lease), the destroy entry is not
    // called: leaking is the only safe outcome when the creating module may
    // already be unmapped. `adopt()` makes that state unreachable through the
    // public constructors.
    void release() noexcept {
        if (_handle.object != nullptr && owns() && _lease.valid() && _handle.destroy != nullptr)
            _handle.destroy(_handle.object);
        _lease.release();
        _handle = {};
    }

private:
    handle _handle{};
    ModuleLease _lease;
};

}   // namespace skl::abix::owner

#endif   // SKL_ABIX_INTERFACE_OWNER_H
