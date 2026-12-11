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
#include <stddef.h>
#include "SKL/ABIX/CABI/Interface.h"

export module skl.abix.proxy:interface.contract;
import std.compat;
import skl.abix.conf;
import skl.abix.error;
import skl.abix.model;
import skl.abix.utils;
import skl.mics.utils;

// ABIX Interface layer — the cross-language interface contract.
//
// An interface is an independent contract, not a class hierarchy and not any
// compiler's native vtable. A provider keeps its own object layout, inheritance
// and virtual functions; a generated adapter (which receives the provider's
// object handle as its first argument) realises each interface method.
//
//   * Interface identity is the content hash AMC computes over the interface
//     name, version and ordered method signatures.
//   * Method identity is (interface_id, slot).
//   * A binding names the adapter by signature, never a vtable slot.
//
// Neither identity is derived from a class name or a vtable address, so two
// languages agree without sharing an object model. These are contracts, not
// layout facts, so nothing here participates in the type/layout/ABI identity.

export namespace skl::abix::poly {

// Stable interface identity: the AMC-computed content hash. Never a class name
// or a vtable address.
using InterfaceId = skl::abix::utils::Hash128;

// One method's ABI signature, derived the same way as a function signature.
using InterfaceMethodHash = model::SignatureHash;

// One interface method's adapter. `signature` is the method ABI signature hash
// recorded by AMC; `entry` is the adapter entry point, called with the object
// handle as its first argument. A zero `entry` means the slot is unbound.
//
// Trust model (SIG-02): `signature` is a provider-supplied checksum that `bind`
// compares against the consumer's expected hash. It detects accidental drift
// (stale generated code, a wrong adapter table, a version mix-up); it is not a
// cryptographic proof and cannot stop a malicious provider or a hash collision.
// A stronger guarantee needs signed artifacts/manifests and a process-local
// public-key check, which is a separate design.
struct InterfaceMethod {
    InterfaceMethodHash signature;
    uintptr_t entry;
    uint32_t slot;
    uint32_t flags;
};

// The C spelling in CABI/Module.h is the header a C consumer reads.
// These assertions are the bridge: a field change on either side fails the C++
// build instead of letting the two layouts drift.
static_assert(sizeof(InterfaceMethod) == sizeof(::abix_interface_method), "InterfaceMethod wire layout changed");
static_assert(offsetof(InterfaceMethod, signature) == offsetof(::abix_interface_method, signature),
    "InterfaceMethod::signature offset changed");
static_assert(offsetof(InterfaceMethod, entry) == offsetof(::abix_interface_method, entry),
    "InterfaceMethod::entry offset changed");
static_assert(
    offsetof(InterfaceMethod, slot) == offsetof(::abix_interface_method, slot), "InterfaceMethod::slot offset changed");
static_assert(offsetof(InterfaceMethod, flags) == offsetof(::abix_interface_method, flags),
    "InterfaceMethod::flags offset changed");
static_assert(sizeof(InterfaceId) == sizeof(::abix_hash128), "InterfaceId must stay 16 bytes");
static_assert(offsetof(InterfaceId, lo) == offsetof(::abix_hash128, lo), "InterfaceId::lo offset changed");
static_assert(offsetof(InterfaceId, hi) == offsetof(::abix_hash128, hi), "InterfaceId::hi offset changed");

// A concrete type's implementation of one interface. The method table is
// supplied by the provider (generated from the native adapters); the concrete
// type itself is not modified. `version` is the interface version.
struct InterfaceImplementation {
    InterfaceId interface_id;
    model::TypeId concrete_type;
    const InterfaceMethod *methods;
    uint32_t method_count;
    uint32_t version;
    uint32_t flags;
};

// A method's signature paired with its dispatch slot. Used to compute an
// interface identity from a method list that is not yet in slot order.
struct InterfaceMethodKey {
    InterfaceMethodHash signature;
    uint32_t slot;
};

// The interface identity for a canonical name, a version and method signatures
// already ordered by slot. This is exactly the byte string and algorithm
// `AMC::interface_identity` hashes, so a hand-written provider and AMC derive
// the same id. `name` must be the same canonical spelling AMC uses.
//
// Canonical input: "AMC-IFACE" + u16 version + u32 name length + name bytes +
// u32 interface version + u32 method count + each signature as two u64 values,
// all integers big-endian. Lengths and counts remove the separator ambiguity.
constexpr InterfaceId interface_id(
    const char *name, uint32_t version, const InterfaceMethodHash *signatures, size_t count) noexcept {
    utils::CanonicalState state = utils::canonical_hash_begin(INTERFACE_IDENTITY_DOMAIN);
    state = utils::canonical_hash_bytes(state, "AMC-IFACE", sizeof("AMC-IFACE") - 1);
    state = utils::canonical_hash_u16_be(state, INTERFACE_IDENTITY_ENCODING_VERSION);
    size_t name_length = 0;
    while (name != nullptr && name[name_length] != '\0')
        ++name_length;
    state = utils::canonical_hash_u32_be(state, static_cast<uint32_t>(name_length));
    state = utils::canonical_hash_bytes(state, name, name_length);
    state = utils::canonical_hash_u32_be(state, version);
    state = utils::canonical_hash_u32_be(state, static_cast<uint32_t>(count));
    for (size_t i = 0; i < count; ++i) {
        state = utils::canonical_hash_u64_be(state, signatures[i].lo);
        state = utils::canonical_hash_u64_be(state, signatures[i].hi);
    }
    return InterfaceId{state.lo, state.hi};
}

// The interface identity for a canonical name, a version and method signatures
// already ordered by slot. This is exactly the byte string and algorithm
// `AMC::interface_identity` hashes, so a hand-written provider and AMC derive
// the same id. `name` must be the same canonical spelling AMC uses.
//   interface_id("Shape", 1, skl::mics::utils::array{sig_a, sig_b})
template<size_t Count>
constexpr InterfaceId interface_id(const char *name, uint32_t version,
    const skl::mics::utils::array<InterfaceMethodHash, Count> &signatures) noexcept {
    return interface_id(name, version, signatures.data(), Count);
}

// Variadic signature list, zero allocation:
//   interface_id("Shape", 1, sig_a, sig_b)
template<typename... Signatures>
    requires(std::same_as<Signatures, InterfaceMethodHash> && ...)
constexpr InterfaceId interface_id(const char *name, uint32_t version, Signatures... signatures) noexcept {
    if constexpr (sizeof...(Signatures) == 0) {
        return interface_id(name, version, skl::mics::utils::array<InterfaceMethodHash, 0>{});
    } else {
        const skl::mics::utils::array<InterfaceMethodHash, sizeof...(Signatures)> list = {signatures...};
        return interface_id(name, version, list);
    }
}

// Overload for a method list that is not yet ordered: the entries are sorted by
// slot before hashing, matching `AMC::interface_hash`. `ABIX_DECLARE_INTERFACE`
// uses this so the method list can be written in any order.
//   interface_id("Shape", 1, skl::mics::utils::array{InterfaceMethodKey{...}, ...})
template<size_t Count>
constexpr InterfaceId interface_id(
    const char *name, uint32_t version, const skl::mics::utils::array<InterfaceMethodKey, Count> &methods) noexcept {
    InterfaceMethodKey sorted[Count == 0 ? 1 : Count] = {};
    skl::mics::utils::array<InterfaceMethodHash, Count> signatures = {};
    for (size_t i = 0; i < Count; ++i)
        sorted[i] = methods[i];
    for (size_t i = 1; i < Count; ++i) {
        InterfaceMethodKey key = sorted[i];
        size_t j = i;
        while (j > 0 && sorted[j - 1].slot > key.slot) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = key;
    }
    for (size_t i = 0; i < Count; ++i)
        signatures[i] = sorted[i].signature;
    return interface_id(name, version, signatures);
}

// AMC's method signature hash, matching `AMC::signature_hash` for the
// [[interface]] path. Canonical input: "AMC-SIG" + u16 version + u32 name
// length + name bytes + u32 parameter count + return TypeID + each parameter
// TypeID, with TypeIDs encoded as two big-endian u64 values. Parameter names
// are deliberately absent: AMC does not hash them. `name` must be the canonical
// spelling AMC records and the TypeIDs come from `model::canonical_type_id` or
// an AMC artifact. This removes the 64-bit constants from a hand-written
// contract, but it still needs the same inputs AMC used: it cannot infer a C++
// spelling such as `int32_t` (AMC keys that as `prim:i32`) from the
// preprocessor.
constexpr InterfaceMethodHash method_signature(
    const char *name, model::TypeId return_type, const model::TypeId *parameters, size_t count) noexcept {
    utils::CanonicalState state = utils::canonical_hash_begin(SIGNATURE_DOMAIN);
    state = utils::canonical_hash_bytes(state, "AMC-SIG", sizeof("AMC-SIG") - 1);
    state = utils::canonical_hash_u16_be(state, SIGNATURE_ENCODING_VERSION);
    size_t name_length = 0;
    while (name != nullptr && name[name_length] != '\0')
        ++name_length;
    state = utils::canonical_hash_u32_be(state, static_cast<uint32_t>(name_length));
    state = utils::canonical_hash_bytes(state, name, name_length);
    state = utils::canonical_hash_u32_be(state, static_cast<uint32_t>(count));
    state = utils::canonical_hash_u64_be(state, return_type.lo);
    state = utils::canonical_hash_u64_be(state, return_type.hi);
    for (size_t i = 0; i < count; ++i) {
        state = utils::canonical_hash_u64_be(state, parameters[i].lo);
        state = utils::canonical_hash_u64_be(state, parameters[i].hi);
    }
    return InterfaceMethodHash{state.lo, state.hi};
}

// Inline parameter list, zero allocation:
//   method_signature("resize", void_id, skl::mics::utils::array{i32, i32})
template<size_t Count>
constexpr InterfaceMethodHash method_signature(const char *name, model::TypeId return_type,
    const skl::mics::utils::array<model::TypeId, Count> &parameters) noexcept {
    return method_signature(name, return_type, parameters.data(), Count);
}

constexpr InterfaceMethodHash method_signature(const char *name, model::TypeId return_type,
    const skl::mics::utils::array<skl::mics::utils::empty_element, 0> &parameters) noexcept {
    (void)parameters;
    return method_signature(name, return_type, nullptr, 0);
}

// Same inline form with an explicit count (the declaration macro passes one).
// The array's own size is authoritative; `count` exists only to keep the macro
// entry shape uniform.
template<size_t Count>
constexpr InterfaceMethodHash method_signature(const char *name, model::TypeId return_type,
    const skl::mics::utils::array<model::TypeId, Count> &parameters, size_t) noexcept {
    return method_signature(name, return_type, parameters.data(), Count);
}

// Variadic parameter list, zero allocation:
//   method_signature("resize", void_id, i32, i32)
// The `requires` clause keeps this overload out of the pointer + count calls and the
// `skl::mics::utils::array` form; a non-TypeId argument is a compile error, not a silent
// conversion.
template<typename... Params>
    requires(std::same_as<Params, model::TypeId> && ...)
constexpr InterfaceMethodHash method_signature(
    const char *name, model::TypeId return_type, Params... parameters) noexcept {
    if constexpr (sizeof...(Params) == 0) {
        return method_signature(name, return_type, nullptr, 0);
    } else {
        const model::TypeId list[] = {parameters...};
        return method_signature(name, return_type, list, sizeof...(Params));
    }
}

// Copy a function pointer into the opaque `entry` slot. Kept here so generated
// registrations and callers spell it the same way.
template<typename Fn>
inline uintptr_t interface_entry(Fn fn) noexcept {
    static_assert(sizeof(Fn) <= sizeof(uintptr_t), "function pointer wider than uintptr_t");
    uintptr_t entry = 0;
    memcpy(&entry, &fn, sizeof(Fn));
    return entry;
}

}   // namespace skl::abix::poly
