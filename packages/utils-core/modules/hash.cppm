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

export module skl.abix.utils.core:hash;
import std.compat;

export namespace skl::abix {
namespace cc {
enum class tag : uint8_t {
    Cdecl = 0,
    Stdcall = 1,
    Fastcall = 2,
    Vectorcall = 3
};
}   // namespace cc

namespace utils {

struct Hash128 {
    uint64_t lo;
    uint64_t hi;

    // Member comparisons stay reachable through any module that exports the
    // type, even when the importer does not import this partition directly.
    constexpr bool operator==(const Hash128 &other) const noexcept = default;
};

static_assert(sizeof(Hash128) == 16, "Hash128 must have a fixed wire size");

using Hash64 = uint64_t;
using ABIHash = Hash64;

// FNV-1a 64 constants. `fnv1a_offset_basis` is the canonical `lo` seed shared
// with AMC's `hash_text`; the `hi` lane uses the FNV prime + domain and XXH64's
// PRIME64_2 as its multiplier.
inline constexpr Hash64 FNV1A_OFFSET_BASIS = 0XCBF29CE484222325;
inline constexpr Hash64 FNV1A_PRIME = 0X100000001B3;
inline constexpr Hash64 CANONICAL_HI_PRIME = 0XC2B2AE3D27D4EB4F;

inline constexpr ABIHash ABI_FNV1A_OFFSET_BASIS = FNV1A_OFFSET_BASIS;
inline constexpr ABIHash ABI_FNV1A_PRIME = FNV1A_PRIME;
inline constexpr ABIHash ABI_FNV1A_MIX = CANONICAL_HI_PRIME;

constexpr ABIHash cstr64(const char *s) noexcept {
    ABIHash h = ABI_FNV1A_OFFSET_BASIS;
    for (; s && *s; ++s) {
        h ^= static_cast<uint8_t>(*s);
        h *= ABI_FNV1A_PRIME;
    }
    return h;
}

constexpr ABIHash mix(ABIHash a, ABIHash b) noexcept { return a ^ (b + ABI_FNV1A_MIX + (a << 6) + (a >> 2)); }

constexpr ABIHash version(const char *v) noexcept { return cstr64(v); }

template<ABIHash RetHash, ABIHash... ArgHashes>
constexpr ABIHash compute_fn_hash() noexcept {
    ABIHash h = cstr64("fn(");
    h = mix(h, RetHash);
    ABIHash acc = cstr64("(");
    ((acc = mix(acc, ArgHashes)), ...);
    if constexpr (sizeof...(ArgHashes) == 0) acc = cstr64("()");
    h = mix(h, acc);
    h = mix(h, cstr64(")"));
    return h;
}

// The canonical hash engine. Every identity and digest in ABIX feeds the same
// state machine so that the same canonical bytes always produce the same
// Hash128. Semantic APIs (`canonical_type_id`, `method_signature`,
// `interface_id`, `layout_hash`, `abi_signature_hash`) differ in their domain
// and canonical input, never in the algorithm.
struct CanonicalState {
    uint64_t lo;
    uint64_t hi;
};

constexpr CanonicalState canonical_hash_begin(uint64_t domain) noexcept {
    return {FNV1A_OFFSET_BASIS ^ domain, FNV1A_PRIME + domain};
}

constexpr CanonicalState canonical_hash_byte(CanonicalState state, uint8_t byte) noexcept {
    state.lo = (state.lo ^ byte) * FNV1A_PRIME;
    state.hi = (state.hi ^ (byte + 31)) * CANONICAL_HI_PRIME;
    return state;
}

constexpr CanonicalState canonical_hash_bytes(CanonicalState state, const char *data, size_t size) noexcept {
    for (size_t i = 0; i < size; ++i)
        state = canonical_hash_byte(state, static_cast<uint8_t>(data[i]));
    return state;
}

// Fixed-width big-endian integer encoding. Used by structural digests so the
// canonical input never depends on host endianness or on decimal formatting.
constexpr CanonicalState canonical_hash_u16_be(CanonicalState state, uint16_t value) noexcept {
    state = canonical_hash_byte(state, static_cast<uint8_t>(value >> 8));
    state = canonical_hash_byte(state, static_cast<uint8_t>(value));
    return state;
}

constexpr CanonicalState canonical_hash_u32_be(CanonicalState state, uint32_t value) noexcept {
    for (int shift = 24; shift >= 0; shift -= 8)
        state = canonical_hash_byte(state, static_cast<uint8_t>(value >> shift));
    return state;
}

constexpr CanonicalState canonical_hash_u64_be(CanonicalState state, uint64_t value) noexcept {
    for (int shift = 56; shift >= 0; shift -= 8)
        state = canonical_hash_byte(state, static_cast<uint8_t>(value >> shift));
    return state;
}

constexpr Hash128 canonical_hash(const char *data, size_t size, uint64_t domain) noexcept {
    const CanonicalState state = canonical_hash_bytes(canonical_hash_begin(domain), data, size);
    return {state.lo, state.hi};
}
}   // namespace utils
}   // namespace skl::abix
