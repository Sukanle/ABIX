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
 * The base records below are frozen; the feature records only append new shapes
 * and entry points. See docs/abix/wasm-profile.md for the feature set.
 *
 * This header is valid C11 and C++17. It includes no host runtime, MICS, STL,
 * exceptions, RTTI or allocator. A bridge only needs `ABIX::loader`,
 * `ABIX::contract` and `ABIX::wasm`; a guest SDK includes this file directly.
 *
 * The wire format is documented in docs/abix/wasm-contract.md and
 * docs/abix/wasm-profile.md. Fixed-width integers in the canonical value region
 * are little-endian; canonical contract hashes use big-endian structural input
 * (see CABI/WASM/Contract.h).
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/CABI/Config.h"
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

/* Default guest pointer width. The identity and the contract id carry the
 * chosen width; the `wasm64` feature must agree with it. */
#define ABIX_WASM_GUEST_POINTER_BITS 32U
#define ABIX_WASM_GUEST_POINTER_BITS_32 32U
#define ABIX_WASM_GUEST_POINTER_BITS_64 64U

/* Feature mask. The mask is part of the identity/load gate; the canonical body
 * carries the sorted feature names, so it is also covered by
 * `wasm_contract_id`. A host must support every guest feature. */
#define ABIX_WASM_FEATURE_COPY_IN_OUT 1U
#define ABIX_WASM_FEATURE_SHARED_MEMORY (1U << 1)
#define ABIX_WASM_FEATURE_ASYNC_EVENTS (1U << 2)
#define ABIX_WASM_FEATURE_NESTED_RECORDS (1U << 3)
#define ABIX_WASM_FEATURE_WASM64 (1U << 4)

#define ABIX_WASM_FEATURES_COPY_IN_OUT ABIX_WASM_FEATURE_COPY_IN_OUT
#define ABIX_WASM_FEATURES_ALL             \
    (ABIX_WASM_FEATURE_COPY_IN_OUT         \
        | ABIX_WASM_FEATURE_SHARED_MEMORY  \
        | ABIX_WASM_FEATURE_ASYNC_EVENTS   \
        | ABIX_WASM_FEATURE_NESTED_RECORDS \
        | ABIX_WASM_FEATURE_WASM64)

#define ABIX_WASM_FEATURE_COPY_IN_OUT_NAME "copy-in-out"
#define ABIX_WASM_FEATURE_SHARED_MEMORY_NAME "shared-memory"
#define ABIX_WASM_FEATURE_ASYNC_EVENTS_NAME "async-events"
#define ABIX_WASM_FEATURE_NESTED_RECORDS_NAME "nested-records"
#define ABIX_WASM_FEATURE_WASM64_NAME "wasm64"

// Canonical string encoding for profile v1. Kept independent from STD/String.h
// so a guest SDK can include only this header.
#define ABIX_WASM_ENCODING_UTF8 0U

// FNV-1a 64 of "ABIX-WASM-CONTRACT\0" (ASCII including the NUL). It is the
// numeric domain passed to the canonical hash; the tag is documented so another
// implementation can reproduce the value from the string instead of copying it.
#define ABIX_WASM_CONTRACT_DOMAIN UINT64_C(0x6388d8a6274480d9)
#define ABIX_WASM_CONTRACT_DOMAIN_TAG "ABIX-WASM-CONTRACT"

ABIX_CABI_EXTERN_BEGIN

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
    ABIX_WASM_UNSUPPORTED_FEATURE = 14,
    ABIX_WASM_INVALID_BUFFER = 15,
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

/* Contract identity: the feature mask and the guest pointer width are part of
 * the load gate. The contract id covers the mask, the width and the canonical
 * body, which carries the sorted feature names. */
typedef struct abix_wasm_identity {
    uint32_t profile_version;
    uint32_t contract_version;
    uint32_t features;
    uint32_t guest_pointer_bits;
    abix_wasm_hash128 contract_id;
} abix_wasm_identity;

/* Shared span (shared-memory feature). The 8-byte abix_wasm_span stays the
 * copy-in/copy-out form; this form carries the generation and the copy/shared
 * flag. The bridge owns the buffer and its release. */
typedef struct abix_wasm_shared_span {
    uint32_t offset;
    uint32_t len;
    uint32_t flags; /* 0 = copy, 1 = shared */
    uint32_t generation;
} abix_wasm_shared_span;

#define ABIX_WASM_SHARED_SPAN_FLAG_SHARED 1U
#define ABIX_WASM_SHARED_SPAN_FLAGS_MASK ABIX_WASM_SHARED_SPAN_FLAG_SHARED

/* Async event/task descriptor (async-events feature). The synchronous
 * `on_event` entry stays; `on_event_ex` receives this record. */
typedef struct abix_wasm_event_ex {
    uint32_t event_id;
    uint32_t flags;
    uint64_t task_id;
    uint32_t state; /* abix_wasm_async_state */
    uint32_t timeout_ms;
    uint32_t payload_offset;
    uint32_t payload_len;
} abix_wasm_event_ex;

/* Record shape descriptor (nested-records feature). The existing flat POD
 * records and their layouts are unchanged. */
typedef struct abix_wasm_record_desc {
    uint32_t kind; /* abix_wasm_record_kind */
    uint32_t flags;
    uint32_t field_count;
    uint32_t element_size;
} abix_wasm_record_desc;

typedef enum abix_wasm_record_kind {
    ABIX_WASM_RECORD_FLAT = 0,
    ABIX_WASM_RECORD_NESTED = 1,
    ABIX_WASM_RECORD_FIXED_ARRAY = 2,
    ABIX_WASM_RECORD_OPTIONAL = 3,
} abix_wasm_record_kind;

/* Guest-side async token. `flags` marks a cancelable future or a timer. */
typedef struct abix_wasm_async_token {
    uint64_t id;
    uint32_t flags;
    uint32_t reserved;
} abix_wasm_async_token;

#define ABIX_WASM_ASYNC_CANCELABLE 1U
#define ABIX_WASM_ASYNC_TIMER 2U
#define ABIX_WASM_ASYNC_FLAGS_MASK (ABIX_WASM_ASYNC_CANCELABLE | ABIX_WASM_ASYNC_TIMER)

typedef enum abix_wasm_async_state {
    ABIX_WASM_ASYNC_PENDING = 0,
    ABIX_WASM_ASYNC_READY = 1,
    ABIX_WASM_ASYNC_CANCELLED = 2,
    ABIX_WASM_ASYNC_FAILED = 3,
} abix_wasm_async_state;

/* Completion delivered to the guest. `status` is 0 unless state is FAILED. */
typedef struct abix_wasm_async_completion {
    abix_wasm_async_token token;
    uint32_t state;
    uint32_t status;
    uint32_t payload_offset;
    uint32_t payload_len;
} abix_wasm_async_completion;

/* Event ids carried by abix_wasm_event for the additive async entry points.
 * Event id 0 remains the synchronous entry payload. */
#define ABIX_WASM_EVENT_ASYNC_COMPLETE 1U
#define ABIX_WASM_EVENT_CANCEL 2U

/* Export names for the guest entry points. A guest may export the
 * synchronous `on_event` plus the async/cancel entries it needs. */
#define ABIX_WASM_ENTRY_ON_EVENT "abix_wasm_on_event"
#define ABIX_WASM_ENTRY_ON_EVENT_EX "abix_wasm_on_event_ex"
#define ABIX_WASM_ENTRY_ON_ASYNC "abix_wasm_on_async"
#define ABIX_WASM_ENTRY_ON_CANCEL "abix_wasm_on_cancel"

static inline int abix_wasm_hash128_equal(abix_wasm_hash128 lhs, abix_wasm_hash128 rhs) {
    return lhs.lo == rhs.lo && lhs.hi == rhs.hi;
}

// A host must support every feature the guest requires.
static inline abix_wasm_status abix_wasm_check_features(uint32_t host_features, uint32_t guest_features) {
    if ((guest_features & ~host_features) != 0U) return ABIX_WASM_UNSUPPORTED_FEATURE;
    return ABIX_WASM_OK;
}

// Load gate. `expected` describes the host capabilities and `actual` the guest
// declaration: the host must support every guest feature and the wasm64 feature
// must agree with the guest pointer width.
static inline abix_wasm_status abix_wasm_check_contract(abix_wasm_identity expected, abix_wasm_identity actual) {
    if (expected.profile_version != ABIX_WASM_PROFILE_VERSION || actual.profile_version != ABIX_WASM_PROFILE_VERSION)
        return ABIX_WASM_UNSUPPORTED_PROFILE;
    if (expected.contract_version != ABIX_WASM_CONTRACT_VERSION
        || actual.contract_version != ABIX_WASM_CONTRACT_VERSION)
        return ABIX_WASM_UNSUPPORTED_CONTRACT;
    const abix_wasm_status feature_status = abix_wasm_check_features(expected.features, actual.features);
    if (feature_status != ABIX_WASM_OK) return feature_status;
    const int wants_64 = (actual.features & ABIX_WASM_FEATURE_WASM64) != 0U;
    if (wants_64 != (actual.guest_pointer_bits == ABIX_WASM_GUEST_POINTER_BITS_64))
        return ABIX_WASM_UNSUPPORTED_FEATURE;
    if (actual.guest_pointer_bits != ABIX_WASM_GUEST_POINTER_BITS_32
        && actual.guest_pointer_bits != ABIX_WASM_GUEST_POINTER_BITS_64)
        return ABIX_WASM_UNSUPPORTED_FEATURE;
    if (!abix_wasm_hash128_equal(expected.contract_id, actual.contract_id)) return ABIX_WASM_CONTRACT_MISMATCH;
    return ABIX_WASM_OK;
}

ABIX_CABI_EXTERN_END

static_assert(sizeof(abix_wasm_handle) == 8, "abix_wasm_handle is one u64");
static_assert(sizeof(abix_wasm_str) == 16, "abix_wasm_str is four u32 fields");
static_assert(sizeof(abix_wasm_span) == 8, "abix_wasm_span is two u32 fields");
static_assert(sizeof(abix_wasm_error) == 16, "abix_wasm_error matches the EPCD value shape");
static_assert(sizeof(abix_wasm_interface) == 24, "abix_wasm_interface is two u64 + two u32");
static_assert(sizeof(abix_wasm_event) == 16, "abix_wasm_event is four u32 fields");
static_assert(sizeof(abix_wasm_identity) == 32, "abix_wasm_identity is four u32 + Hash128");
static_assert(sizeof(abix_wasm_shared_span) == 16, "abix_wasm_shared_span is four u32 fields");
static_assert(sizeof(abix_wasm_event_ex) == 32, "abix_wasm_event_ex is 32 bytes");
static_assert(sizeof(abix_wasm_record_desc) == 16, "abix_wasm_record_desc is four u32 fields");
static_assert(sizeof(abix_wasm_async_token) == 16, "abix_wasm_async_token is u64 + two u32");
static_assert(sizeof(abix_wasm_async_completion) == 32, "abix_wasm_async_completion is token + four u32");

#endif   // SKL_ABIX_CABI_WASM_ABI_H
