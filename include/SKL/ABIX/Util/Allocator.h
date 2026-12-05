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
#ifndef SKL_ABIX_UTIL_ALLOCATOR_H
#define SKL_ABIX_UTIL_ALLOCATOR_H

// Process-wide allocator ABI.
//
// ABIX routes every internal allocation (Closure, Object::Control/Image,
// ModuleControl's private wait state, RCU nodes, hash-index slots, shared/ref
// control blocks) through this table. The default delegates to MICS's aligned
// malloc/free policy; a host that wants its own memory domain installs one
// table before ABIX creates any object.
//
// The adapter owns the allocation policy, alignment handling, thread safety and
// the lifetime of `context`. ABIX only guarantees:
//   * `set` is accepted once, before the first allocation;
//   * every pointer returned by `allocate`/`allocate_temporary` is handed back
//     to the matching `deallocate`/`deallocate_temporary` exactly once, with the
//     same `context`;
//   * `size` is non-zero and `align` is a power of two >= sizeof(void *).
//
// Temporary and persistent creation are separate on purpose: a host may use a
// per-frame arena for short-lived RCU nodes while keeping a general allocator
// for objects that outlive a frame. `allocate_temporary`/`deallocate_temporary`
// are optional; when both are null the temporary path calls the persistent one.
//
// This header deliberately has no dependency on Runtime/RuntimeABI.h so the
// contract layer can use Util/Mem.h without pulling the runtime state headers.

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_ALLOCATOR_ABI_VERSION_MAJOR 0
#define ABIX_ALLOCATOR_ABI_VERSION_MINOR 1
#define ABIX_ALLOCATOR_ABI_VERSION_PATCH 0

#define ABIX_ALLOCATOR_ABI_VERSION \
    SKL_ABIX_VERSION_NUMBER(       \
        ABIX_ALLOCATOR_ABI_VERSION_MAJOR, ABIX_ALLOCATOR_ABI_VERSION_MINOR, ABIX_ALLOCATOR_ABI_VERSION_PATCH)

#define ABIX_ALLOCATOR_ABI_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(       \
        ABIX_ALLOCATOR_ABI_VERSION_MAJOR, ABIX_ALLOCATOR_ABI_VERSION_MINOR, ABIX_ALLOCATOR_ABI_VERSION_PATCH)

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ABIX_ALLOCATOR_BUILDING)
#    define ABIX_ALLOCATOR_API __declspec(dllexport)
#  elif defined(ABIX_RUNTIME_STATIC)
#    define ABIX_ALLOCATOR_API
#  else
#    define ABIX_ALLOCATOR_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_ALLOCATOR_API __attribute__((visibility("default")))
#else
#  define ABIX_ALLOCATOR_API
#endif

typedef enum abix_allocator_result {
    ABIX_ALLOCATOR_OK = 0,
    ABIX_ALLOCATOR_INVALID = 1,
    ABIX_ALLOCATOR_ALREADY_SET = 2,
    // An allocation happened before set(); the default allocator is already in
    // use and switching would make free() mismatch.
    ABIX_ALLOCATOR_TOO_LATE = 3
} abix_allocator_result;

typedef struct abix_allocator {
    uint32_t abi_version;
    uint32_t struct_size;
    void *context;
    // Persistent objects: they may outlive the call/frame that created them.
    void *(*allocate)(void *context, size_t size, size_t align);
    void (*deallocate)(void *context, void *ptr);
    // Short-lived scratch objects. Both may be null, in which case the
    // persistent pair above is used. `temporary_context` may also be null, in
    // which case the persistent `context` is passed to the temporary pair.
    void *temporary_context;
    void *(*allocate_temporary)(void *context, size_t size, size_t align);
    void (*deallocate_temporary)(void *context, void *ptr);
} abix_allocator;

// Installs the process-wide table. Must be called before any ABIX allocation.
ABIX_ALLOCATOR_API abix_allocator_result abix_allocator_set(const abix_allocator *allocator);

// The installed table, or nullptr when the default allocator is in use.
ABIX_ALLOCATOR_API const abix_allocator *abix_allocator_get(void);

// Allocation entry points used by skl::abix::mem. `align` is clamped to at
// least sizeof(void*) and rounded up to a power of two.
ABIX_ALLOCATOR_API void *abix_allocator_alloc(size_t size, size_t align);
ABIX_ALLOCATOR_API void abix_allocator_free(void *ptr);

// Temporary entry points: these call the temporary pair when installed,
// otherwise they fall back to the persistent pair.
ABIX_ALLOCATOR_API void *abix_allocator_alloc_temporary(size_t size, size_t align);
ABIX_ALLOCATOR_API void abix_allocator_free_temporary(void *ptr);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
static_assert(ABIX_ALLOCATOR_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "allocator ABI v0.1.0");
static_assert(sizeof(abix_allocator) == sizeof(uint32_t) * 2 + sizeof(void *) * 6, "abix_allocator layout changed");
#endif

#endif   // SKL_ABIX_UTIL_ALLOCATOR_H
