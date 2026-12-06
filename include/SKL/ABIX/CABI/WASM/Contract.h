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
#ifndef SKL_ABIX_CABI_WASM_CONTRACT_H
#define SKL_ABIX_CABI_WASM_CONTRACT_H

#include "SKL/ABIX/CABI/Config.h"

/*
 * canonical `wasm_contract_id` over a `.wasmcontract` body.
 *
 * The body bytes are defined in docs/abix/wasm-contract.md: fixed-width
 * integers are big-endian, text is length-prefixed UTF-8, and entities are
 * stable-sorted. ABIX owns the domain, the profile/contract version prefix and
 * the hash state machine; AMC owns the generator that writes the body.
 *
 * The hash is the same canonical Hash128 state machine as Util/Hash.h, written
 * in C here so a bridge or guest tool can include only the WASM headers.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/CABI/WASM/ABI.h"

ABIX_CABI_EXTERN_BEGIN
#define ABIX_WASM_HASH_LO_OFFSET UINT64_C(0xCBF29CE484222325)
#define ABIX_WASM_HASH_LO_PRIME UINT64_C(0x100000001B3)
#define ABIX_WASM_HASH_HI_PRIME UINT64_C(0xC2B2AE3D27D4EB4F)

typedef struct abix_wasm_hash_state {
    uint64_t lo;
    uint64_t hi;
} abix_wasm_hash_state;

static inline abix_wasm_hash_state abix_wasm_hash_begin(uint64_t domain) {
    abix_wasm_hash_state state;
    state.lo = ABIX_WASM_HASH_LO_OFFSET ^ domain;
    state.hi = ABIX_WASM_HASH_LO_PRIME + domain;
    return state;
}

static inline abix_wasm_hash_state abix_wasm_hash_byte(abix_wasm_hash_state state, uint8_t byte) {
    state.lo = (state.lo ^ (uint64_t)byte) * ABIX_WASM_HASH_LO_PRIME;
    state.hi = (state.hi ^ (uint64_t)(byte + 31U)) * ABIX_WASM_HASH_HI_PRIME;
    return state;
}

static inline abix_wasm_hash_state abix_wasm_hash_bytes(abix_wasm_hash_state state, const uint8_t *data, size_t size) {
    if (data == NULL) return state;
    for (size_t i = 0; i < size; ++i)
        state = abix_wasm_hash_byte(state, data[i]);
    return state;
}

static inline abix_wasm_hash_state abix_wasm_hash_u32_be(abix_wasm_hash_state state, uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8)
        state = abix_wasm_hash_byte(state, (uint8_t)((value >> (unsigned)shift) & 0xFFU));
    return state;
}

static inline abix_wasm_hash_state abix_wasm_hash_u64_be(abix_wasm_hash_state state, uint64_t value) {
    for (int shift = 56; shift >= 0; shift -= 8)
        state = abix_wasm_hash_byte(state, (uint8_t)((value >> (unsigned)shift) & 0xFFU));
    return state;
}

// `canonical_body` is the bounded WASM-safe contract body. The profile and
// contract versions, the feature mask and the guest pointer width are part of
// the hashed prefix; AMC maps the sorted feature names to the same mask.
static inline abix_wasm_hash128 abix_wasm_contract_id(uint32_t profile_version, uint32_t contract_version,
    uint32_t features, uint32_t guest_pointer_bits, const uint8_t *canonical_body, size_t canonical_body_size) {
    abix_wasm_hash_state state = abix_wasm_hash_begin(ABIX_WASM_CONTRACT_DOMAIN);
    state = abix_wasm_hash_u32_be(state, profile_version);
    state = abix_wasm_hash_u32_be(state, contract_version);
    state = abix_wasm_hash_u32_be(state, features);
    state = abix_wasm_hash_u32_be(state, guest_pointer_bits);
    state = abix_wasm_hash_bytes(state, canonical_body, canonical_body_size);
    abix_wasm_hash128 id;
    id.lo = state.lo;
    id.hi = state.hi;
    return id;
}



ABIX_CABI_EXTERN_END
#endif   // SKL_ABIX_CABI_WASM_CONTRACT_H
