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
#ifndef SKL_ABIX_CABI_WASM_ABI_H
#define SKL_ABIX_CABI_WASM_ABI_H

/*
 * ABIX WASM profile v1: the canonical bridge/guest value shapes and constants.
 *
 * This header is valid C11 and C++17. It includes no host runtime, MICS, STL,
 * exceptions, RTTI or allocator. A bridge only needs `ABIX::loader`,
 * `ABIX::contract` and `ABIX::wasm`; a guest SDK includes this file directly.
 *
 * The wire format is documented in docs/abix/wasm-contract.md and
 * docs/abix/wasm-profile.md. Fixed-width integers in the canonical value region
 * are little-endian; canonical contract hashes use big-endian structural input
 * (see WASM/Contract.h).
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Util/Version.h"

#define ABIX_WASM_PROFILE_VERSION_MAJOR 0
#define ABIX_WASM_PROFILE_VERSION_MINOR 1
#define ABIX_WASM_PROFILE_VERSION_PATCH 0
#define ABIX_WASM_CONTRACT_VERSION_MAJOR 0
#define ABIX_WASM_CONTRACT_VERSION_MINOR 1
#define ABIX_WASM_CONTRACT_VERSION_PATCH 0

#define ABIX_WASM_PROFILE_VERSION \
    SKL_ABIX_VERSION_NUMBER(      \
        ABIX_WASM_PROFILE_VERSION_MAJOR, ABIX_WASM_PROFILE_VERSION_MINOR, ABIX_WASM_PROFILE_VERSION_PATCH)
#define ABIX_WASM_CONTRACT_VERSION \
    SKL_ABIX_VERSION_NUMBER(       \
        ABIX_WASM_CONTRACT_VERSION_MAJOR, ABIX_WASM_CONTRACT_VERSION_MINOR, ABIX_WASM_CONTRACT_VERSION_PATCH)

#define ABIX_WASM_PROFILE_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(      \
        ABIX_WASM_PROFILE_VERSION_MAJOR, ABIX_WASM_PROFILE_VERSION_MINOR, ABIX_WASM_PROFILE_VERSION_PATCH)
#define ABIX_WASM_CONTRACT_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(       \
        ABIX_WASM_CONTRACT_VERSION_MAJOR, ABIX_WASM_CONTRACT_VERSION_MINOR, ABIX_WASM_CONTRACT_VERSION_PATCH)

#define ABIX_WASM_GUEST_POINTER_BITS 32U

// Canonical string encoding for profile v1. Kept independent from STD/String.h
// so a guest SDK can include only this header.
#define ABIX_WASM_ENCODING_UTF8 0U

// FNV-1a 64 of "ABIX-WASM-CONTRACT\0" (ASCII including the NUL). It is the
// numeric domain passed to the canonical hash; the tag is documented so another
// implementation can reproduce the value from the string instead of copying it.
#define ABIX_WASM_CONTRACT_DOMAIN UINT64_C(0x6388d8a6274480d9)
#define ABIX_WASM_CONTRACT_DOMAIN_TAG "ABIX-WASM-CONTRACT"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum abix_wasm_status {
    ABIX_WASM_OK = 0,
    ABIX_WASM_INVALID_ARGUMENT = 1,
    ABIX_WASM_BUFFER_TOO_SMALL = 2,
    ABIX_WASM_TRUNCATED = 3,
    ABIX_WASM_INVALID_VALUE = 4,
    ABIX_WASM_INVALID_OFFSET = 5,
    ABIX_WASM_INVALID_UTF8 = 6,
    ABIX_WASM_INVALID_ENCODING = 7,
    ABIX_WASM_INVALID_FLAGS = 8,
    ABIX_WASM_INVALID_HANDLE = 9,
    ABIX_WASM_UNSUPPORTED_PROFILE = 10,
    ABIX_WASM_UNSUPPORTED_CONTRACT = 11,
    ABIX_WASM_CONTRACT_MISMATCH = 12,
    ABIX_WASM_TOO_MANY_DYNAMIC_FIELDS = 13,
} abix_wasm_status;

typedef struct abix_wasm_hash128 {
    uint64_t lo;
    uint64_t hi;
} abix_wasm_hash128;

// Guest-visible handle: a bridge table id plus generation, never a host pointer.
typedef struct abix_wasm_handle {
    uint64_t id;
} abix_wasm_handle;

// Canonical string header. The bytes live at region[offset] and `len` counts
// UTF-8 bytes. `flags` is 0 in profile v1.
typedef struct abix_wasm_str {
    uint32_t offset;
    uint32_t len;
    uint32_t encoding;
    uint32_t flags;
} abix_wasm_str;

// Canonical span header. `len` is an element count, not a byte count.
typedef struct abix_wasm_span {
    uint32_t offset;
    uint32_t len;
} abix_wasm_span;

// EPCD value shape. ABIX does not include or link EPCD.
typedef struct abix_wasm_error {
    uint64_t domain;
    int32_t value;
    uint32_t reserved;
} abix_wasm_error;

typedef struct abix_wasm_interface {
    uint64_t id_lo;
    uint64_t id_hi;
    uint32_t version;
    uint32_t slot;
} abix_wasm_interface;

// Event identity as carried by the bridge. The guest entry point itself is
// `i32 on_event(u32 event_id, u32 payload_ptr, u32 payload_len)`.
typedef struct abix_wasm_event {
    uint32_t event_id;
    uint32_t payload_offset;
    uint32_t payload_len;
    uint32_t flags;
} abix_wasm_event;

typedef struct abix_wasm_identity {
    uint32_t profile_version;
    uint32_t contract_version;
    abix_wasm_hash128 contract_id;
} abix_wasm_identity;

static inline int abix_wasm_hash128_equal(abix_wasm_hash128 lhs, abix_wasm_hash128 rhs) {
    return lhs.lo == rhs.lo && lhs.hi == rhs.hi;
}

// Load gate: unknown profile/contract versions fail closed; a different
// contract id is a mismatch. `expected` is what the host/guest requires and
// `actual` is what the .wasmcontract carries.
static inline abix_wasm_status abix_wasm_check_contract(abix_wasm_identity expected, abix_wasm_identity actual) {
    if (expected.profile_version != ABIX_WASM_PROFILE_VERSION || actual.profile_version != ABIX_WASM_PROFILE_VERSION)
        return ABIX_WASM_UNSUPPORTED_PROFILE;
    if (expected.contract_version == 0U || actual.contract_version == 0U) return ABIX_WASM_INVALID_ARGUMENT;
    if (expected.contract_version != actual.contract_version) return ABIX_WASM_UNSUPPORTED_CONTRACT;
    if (!abix_wasm_hash128_equal(expected.contract_id, actual.contract_id)) return ABIX_WASM_CONTRACT_MISMATCH;
    return ABIX_WASM_OK;
}

#ifdef __cplusplus
}   // extern "C"
#endif

#if defined(__cplusplus)
static_assert(sizeof(abix_wasm_handle) == 8, "abix_wasm_handle is one u64");
static_assert(sizeof(abix_wasm_str) == 16, "abix_wasm_str is four u32 fields");
static_assert(sizeof(abix_wasm_span) == 8, "abix_wasm_span is two u32 fields");
static_assert(sizeof(abix_wasm_error) == 16, "abix_wasm_error matches the EPCD value shape");
static_assert(sizeof(abix_wasm_interface) == 24, "abix_wasm_interface is two u64 + two u32");
static_assert(sizeof(abix_wasm_event) == 16, "abix_wasm_event is four u32 fields");
static_assert(sizeof(abix_wasm_identity) == 24, "abix_wasm_identity is two u32 + Hash128");
#else
// clang-format off
#  if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(abix_wasm_handle) == 8, "abix_wasm_handle is one u64");
_Static_assert(sizeof(abix_wasm_str) == 16, "abix_wasm_str is four u32 fields");
_Static_assert(sizeof(abix_wasm_span) == 8, "abix_wasm_span is two u32 fields");
_Static_assert(sizeof(abix_wasm_error) == 16, "abix_wasm_error matches the EPCD value shape");
_Static_assert(sizeof(abix_wasm_interface) == 24, "abix_wasm_interface is two u64 + two u32");
_Static_assert(sizeof(abix_wasm_event) == 16, "abix_wasm_event is four u32 fields");
_Static_assert(sizeof(abix_wasm_identity) == 24, "abix_wasm_identity is two u32 + Hash128");
#  endif
// clang-format on
#endif

#endif   // SKL_ABIX_CABI_WASM_ABI_H
