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
#ifndef SKL_ABIX_CABI_RUNTIME_H
#define SKL_ABIX_CABI_RUNTIME_H

#include "SKL/ABIX/CABI/Config.h"

// Process-wide ABIX runtime C ABI.
//
// ABIX's RCU domain, hash-index buffer pool and module-instance counter are
// process state, not translation-unit state. Keeping
// them in an inline header (`static` local in an inline function) gives every
// DSO its own copy as soon as the host builds with `-fvisibility=hidden`, which
// breaks cross-DSO lease, reclamation and error semantics.
//
// The runtime is split by state ownership:
//
//   abix-runtime-rcu          Domain, reader TLS, module ids, allocator table
//   abix-runtime-pool         hash-index slot-buffer pool
//
// Consumers link the aggregate `ABIX::runtime` target, which carries both.
// The inline C++ accessors in RCU/Domain.h, Runtime/Search.h, Interface/Lease.h
// and DLL/Object.h call through this ABI, so every DSO observes the same state.

#include <stdint.h>

#include "SKL/ABIX/CABI/Allocator.h"
#include "SKL/ABIX/Macros.h"

ABIX_CABI_EXTERN_BEGIN
// Runtime ABI v0.3.0. Internal ABI versions are packed with
// SKL_ABIX_VERSION_NUMBER after the v0.6.0 break: the component version is
// independent from the project version, `minor` is the breaking axis while
// 0.x, and `patch` is reserved for compatible fixes. A v0.2 consumer must be
// rebuilt; there is no dual layout.
#define ABIX_RUNTIME_ABI_VERSION_MAJOR 0
#define ABIX_RUNTIME_ABI_VERSION_MINOR 3
#define ABIX_RUNTIME_ABI_VERSION_PATCH 0

#define ABIX_RUNTIME_ABI_VERSION \
    SKL_ABIX_VERSION_NUMBER(     \
        ABIX_RUNTIME_ABI_VERSION_MAJOR, ABIX_RUNTIME_ABI_VERSION_MINOR, ABIX_RUNTIME_ABI_VERSION_PATCH)

#define ABIX_RUNTIME_ABI_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(     \
        ABIX_RUNTIME_ABI_VERSION_MAJOR, ABIX_RUNTIME_ABI_VERSION_MINOR, ABIX_RUNTIME_ABI_VERSION_PATCH)

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ABIX_RUNTIME_BUILDING)
#    define ABIX_RUNTIME_API __declspec(dllexport)
#  elif defined(ABIX_RUNTIME_STATIC)
#    define ABIX_RUNTIME_API
#  else
#    define ABIX_RUNTIME_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_RUNTIME_API __attribute__((visibility("default")))
#else
#  define ABIX_RUNTIME_API
#endif

// Opaque process-runtime handle. `abix_runtime_process()` returns the one
// process-wide handle; every accessor below takes it explicitly, so the ABI
// stays usable from a future host that wants to select a runtime instance
// without changing the function signatures.
typedef struct abix_runtime abix_runtime;

// Opaque RCU domain handle. `abix_runtime_domain_handle()` returns the same
// object as `abix_runtime_domain()`, typed for the operation table below. A
// consumer must not dereference it.
typedef struct abix_domain abix_domain;

// Opaque RCU reader registration. The object lives in the support library's TLS
// (one per thread, process-wide), so a plugin unloading cannot leave a TLS
// destructor pointing into unmapped code.
typedef struct abix_rcu_thread abix_rcu_thread;

// Version of this C ABI. A caller that does not understand the returned value
// must not use the accessors beyond this probe.
ABIX_RUNTIME_API uint32_t abix_runtime_abi_version(void);
ABIX_RUNTIME_API uint8_t abix_runtime_rcu_stats_enabled(void);

// The process-wide runtime handle. Never null in a working build; a null return
// means the support library failed to initialise and the caller must not
// proceed.
ABIX_RUNTIME_API abix_runtime *abix_runtime_process(void);

// Create an independent runtime instance. The returned handle owns its own RCU
// domain and module-id counter; `abix_runtime_process()` remains the default
// process runtime. Returns null when the allocation fails.
ABIX_RUNTIME_API abix_runtime *abix_runtime_create(void);

// Destroy a runtime returned by `abix_runtime_create`. The default process
// runtime is never destroyed by this call. The caller must ensure no lease or
// active reader remains in the instance (MultiDomain first version).
ABIX_RUNTIME_API void abix_runtime_destroy(abix_runtime *runtime);

// The process-wide RCU domain, the hash-index capacity pool, and the monotonic
// module-instance counter. Each returns null when `runtime` is null.
ABIX_RUNTIME_API void *abix_runtime_domain(abix_runtime *runtime);
ABIX_RUNTIME_API void *abix_runtime_slot_pool(abix_runtime *runtime);
ABIX_RUNTIME_API uint64_t abix_runtime_next_module_id(abix_runtime *runtime);

// Portable RCU domain operations. `abix_runtime_domain()` is kept for the
// inline `rcu::Domain` accessor; this table is the C ABI a consumer can use
// without including any RCU class definition. `enter` returns 0 or 1.
//
// The table is process-wide and is never freed. A consumer must check
// `abi_version` and `struct_size` before using an entry.
#define ABIX_DOMAIN_API_VERSION_MAJOR 0
#define ABIX_DOMAIN_API_VERSION_MINOR 2
#define ABIX_DOMAIN_API_VERSION_PATCH 0

#define ABIX_DOMAIN_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_DOMAIN_API_VERSION_MAJOR, ABIX_DOMAIN_API_VERSION_MINOR, ABIX_DOMAIN_API_VERSION_PATCH)

#define ABIX_DOMAIN_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(    \
        ABIX_DOMAIN_API_VERSION_MAJOR, ABIX_DOMAIN_API_VERSION_MINOR, ABIX_DOMAIN_API_VERSION_PATCH)

/* The stats record is defined below; the table only stores a pointer to it. */
struct abix_rcu_stats;

typedef struct abix_domain_api {
    uint32_t abi_version;
    uint32_t struct_size;
    uint8_t (*enter)(abix_domain *domain);
    void (*exit)(abix_domain *domain);
    // Retire queues an object in the support library's process-wide batch. Both
    // the queue and the thread-local batch live in abix-runtime-rcu; a caller
    // in another DSO must not keep its own copy.
    void (*retire)(abix_domain *domain, void *object, void (*reclaim)(void *object));
    void (*retire_eager)(abix_domain *domain, void *object, void (*reclaim)(void *object));
    uint64_t (*retire_token)(abix_domain *domain, void *object, void (*reclaim)(void *object));
    // Writer-side slow path. These run on reload/unload, never per call.
    void (*synchronize)(abix_domain *domain);
    void (*synchronize_eager)(abix_domain *domain);
    uint8_t (*synchronize_until)(abix_domain *domain, uint64_t deadline_at);
    void (*try_collect)(abix_domain *domain);
    void (*stats)(abix_domain *domain, struct abix_rcu_stats *out);
    void (*reset_stats)(abix_domain *domain);
} abix_domain_api;

// Snapshot of the optional RCU advancement diagnostics. Mirrors
// `rcu::Domain::Stats`; both sides are fixed-width counters and gauges.
typedef struct abix_rcu_stats {
    uint64_t advance_attempts;
    uint64_t advance_contentions;
    uint64_t advance_retries;
    uint64_t advance_timeouts;
    uint64_t advance_max_wait_ns;
    uint64_t grace_period_timeouts;
    uint64_t retired_backlog;
    uint64_t retired_oldest_age_ns;
    uint64_t registered_threads;
} abix_rcu_stats;

ABIX_RUNTIME_API abix_domain *abix_runtime_domain_handle(abix_runtime *runtime);
ABIX_RUNTIME_API const abix_domain_api *abix_runtime_domain_api(void);
ABIX_RUNTIME_API uint64_t abix_runtime_domain_thread_epoch(abix_domain *domain);
ABIX_RUNTIME_API uint64_t abix_runtime_domain_global_epoch(abix_domain *domain);
ABIX_RUNTIME_API uint8_t abix_runtime_domain_reclaimed_through(abix_domain *domain, uint64_t token, uint8_t cls);
ABIX_RUNTIME_API void *abix_runtime_domain_acquire_reader(abix_domain *domain);
ABIX_RUNTIME_API void abix_runtime_domain_release_reader(abix_domain *domain, void *slot);
ABIX_RUNTIME_API void abix_runtime_set_enter_hook(abix_domain *domain, void (*fn)(uint64_t, void *), void *ctx);

// The calling thread's process-wide RCU reader registration. The returned
// object is owned by the support library and stays valid until the thread exits.
// Returns null when the process reader table is full or when the caller's RCU
// layout does not match the library's; the caller must report the failure rather
// than dereference it.
ABIX_RUNTIME_API abix_rcu_thread *abix_runtime_rcu_thread(abix_runtime *runtime);

// The RCU layout the support library was built with. `SKL_ABIX_RCU_MAX_READERS`,
// the cache-line size and the reader/epoch layouts are compile-time choices in
// every image, but the Domain object is process-wide: a mismatch would make one
// image index another image's reader table with the wrong stride. A consumer
// compares this record with its own constants before it enters a section.
#define ABIX_RUNTIME_RCU_LAYOUT_VERSION_MAJOR 0
#define ABIX_RUNTIME_RCU_LAYOUT_VERSION_MINOR 1
#define ABIX_RUNTIME_RCU_LAYOUT_VERSION_PATCH 0

#define ABIX_RUNTIME_RCU_LAYOUT_VERSION                                                                   \
    SKL_ABIX_VERSION_NUMBER(ABIX_RUNTIME_RCU_LAYOUT_VERSION_MAJOR, ABIX_RUNTIME_RCU_LAYOUT_VERSION_MINOR, \
        ABIX_RUNTIME_RCU_LAYOUT_VERSION_PATCH)

#define ABIX_RUNTIME_RCU_LAYOUT_VERSION_STRING                                                                   \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_RUNTIME_RCU_LAYOUT_VERSION_MAJOR, ABIX_RUNTIME_RCU_LAYOUT_VERSION_MINOR, \
        ABIX_RUNTIME_RCU_LAYOUT_VERSION_PATCH)

typedef struct abix_rcu_layout {
    uint32_t version;
    uint32_t max_readers;
    uint32_t cache_line_size;
    uint32_t thread_state_size;
    uint32_t epoch_size;
    uint32_t epoch_align;
} abix_rcu_layout;

ABIX_RUNTIME_API const abix_rcu_layout *abix_runtime_rcu_layout(void);
// Test-only override. A separate test process can report a different layout and
// verify that shared_layout_ok() fails closed. Never call this in production.
ABIX_RUNTIME_API void abix_runtime_set_rcu_layout_for_test(uint32_t max_readers, uint32_t cache_line_size,
    uint32_t thread_state_size, uint32_t epoch_size, uint32_t epoch_align);

ABIX_CABI_EXTERN_END
static_assert(ABIX_RUNTIME_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 3, 0), "the frozen runtime ABI version is 0.3.0");
static_assert(ABIX_DOMAIN_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 2, 0), "the portable domain API version is 0.2.0");
static_assert(offsetof(abix_domain_api, enter) == sizeof(uint32_t) * 2, "abix_domain_api layout changed");
static_assert(offsetof(abix_domain_api, synchronize) == sizeof(uint32_t) * 2 + sizeof(void *) * 5,
    "abix_domain_api layout changed");
#if UINTPTR_MAX == UINT64_MAX
static_assert(sizeof(abix_domain_api) == 96, "abix_domain_api layout changed");
static_assert(sizeof(abix_rcu_stats) == 72, "abix_rcu_stats layout changed");
#endif

#endif   // SKL_ABIX_CABI_RUNTIME_H
