/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 */
#ifndef SKL_ABIX_UTIL_ABI_HASH_H
#define SKL_ABIX_UTIL_ABI_HASH_H

#include <stddef.h>
#include <stdint.h>

namespace skl::abix {

// Calling conventions are ABI/loader metadata, not reflection metadata.  MICS
// deliberately does not encode them; ABIX owns this enum and mixes it into the
// function signature identity.
namespace cc {
enum class tag : uint8_t {
    Cdecl = 0,
    Stdcall = 1,
    Fastcall = 2,
    Vectorcall = 3
};
}   // namespace cc

namespace util {

using abi_hash64_t = uint64_t;

constexpr abi_hash64_t abi_fnv1a_offset_basis = 14'695'981'039'346'656'037ULL;
constexpr abi_hash64_t abi_fnv1a_prime = 1'099'511'628'211ULL;
constexpr abi_hash64_t abi_fnv1a_mix = 0x9e3779b97f4a7c15ULL;

constexpr abi_hash64_t cstr64(const char *s) noexcept {
    abi_hash64_t h = abi_fnv1a_offset_basis;
    for (; s && *s; ++s) {
        h ^= static_cast<uint8_t>(*s);
        h *= abi_fnv1a_prime;
    }
    return h;
}

constexpr abi_hash64_t mix(abi_hash64_t a, abi_hash64_t b) noexcept {
    return a ^ (b + abi_fnv1a_mix + (a << 6) + (a >> 2));
}

constexpr abi_hash64_t version(const char *v) noexcept { return cstr64(v); }

template<abi_hash64_t RetHash, abi_hash64_t... ArgHashes>
constexpr abi_hash64_t compute_fn_hash() noexcept {
    abi_hash64_t h = cstr64("fn(");
    h = mix(h, RetHash);
    abi_hash64_t acc = cstr64("(");
    ((acc = mix(acc, ArgHashes)), ...);
    if constexpr (sizeof...(ArgHashes) == 0) acc = cstr64("()");
    h = mix(h, acc);
    h = mix(h, cstr64(")"));
    return h;
}

}   // namespace util
}   // namespace skl::abix

#endif   // SKL_ABIX_UTIL_ABI_HASH_H
