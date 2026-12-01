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
#ifndef SKL_ABIX_RUNTIME_RUNTIME_ABI_H
#define SKL_ABIX_RUNTIME_RUNTIME_ABI_H

// Process-wide ABIX runtime C ABI.
//
// ABIX's RCU domain, hash-index buffer pool, module-instance counter and
// diagnostic error slot are process state, not translation-unit state. Keeping
// them in an inline header (`static` local in an inline function) gives every
// DSO its own copy as soon as the host builds with `-fvisibility=hidden`, which
// breaks cross-DSO lease, reclamation and error semantics.
//
// The runtime is split by state ownership:
//
//   abix-runtime-rcu          Domain, reader TLS, module ids
//   abix-runtime-pool         hash-index slot-buffer pool
//   abix-runtime-diagnostics  per-thread last_error slot
//
// Consumers link the aggregate `ABIX::runtime` target, which carries all three.
// The inline C++ accessors in RCU/Domain.h, Runtime/Search.h, Interface/Lease.h
// and DLL/Object.h call through this ABI, so every DSO observes the same state.

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_RUNTIME_ABI_VERSION UINT32_C(1)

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

// Opaque RCU reader registration. The object lives in the support library's TLS
// (one per thread, process-wide), so a plugin unloading cannot leave a TLS
// destructor pointing into unmapped code.
typedef struct abix_rcu_thread abix_rcu_thread;

// Version of this C ABI. A caller that does not understand the returned value
// must not use the accessors beyond this probe.
ABIX_RUNTIME_API uint32_t abix_runtime_abi_version(void);

// The process-wide runtime handle. Never null in a working build; a null return
// means the support library failed to initialise and the caller must not
// proceed.
ABIX_RUNTIME_API abix_runtime *abix_runtime_process(void);

// The process-wide RCU domain, the hash-index capacity pool, and the monotonic
// module-instance counter. Each returns null when `runtime` is null.
ABIX_RUNTIME_API void *abix_runtime_domain(abix_runtime *runtime);
ABIX_RUNTIME_API void *abix_runtime_slot_pool(abix_runtime *runtime);
ABIX_RUNTIME_API uint64_t abix_runtime_next_module_id(abix_runtime *runtime);

// The calling thread's process-wide diagnostic error slot (one byte, the
// `dll::CallError` value). It lives in `abix-runtime-diagnostics`, so a value
// written by one DSO is observable by another on the same thread. Returns null
// when `runtime` is null.
ABIX_RUNTIME_API uint8_t *abix_runtime_last_error(abix_runtime *runtime);

// The calling thread's process-wide RCU reader registration. The returned
// object is owned by the support library and stays valid until the thread exits.
ABIX_RUNTIME_API abix_rcu_thread *abix_runtime_rcu_thread(abix_runtime *runtime);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
static_assert(ABIX_RUNTIME_ABI_VERSION == 1, "the initial runtime C ABI version is 1");
#endif

#endif   // SKL_ABIX_RUNTIME_RUNTIME_ABI_H
