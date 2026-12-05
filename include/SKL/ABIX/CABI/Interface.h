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
#ifndef SKL_ABIX_CABI_INTERFACE_H
#define SKL_ABIX_CABI_INTERFACE_H

/*
 * C ABI for the ABIX Interface contract.
 *
 * This header groups the cross-language contract records: the interface
 * identity, the method adapter table, the module manifest entry, the owner
 * handle and the lease. They are stable layouts that a C, Rust or Zig consumer
 * can read without a C++ compiler.
 *
 * The polymorphic forwarding layer (`InterfaceRef`, `Proxy`, `Declaration`)
 * deliberately stays header-only C++; it is not part of this header. A ref
 * resolves an adapter once and then calls the native function pointer directly,
 * so routing each call through the C ABI would add an indirect hop and lose the
 * template type safety that makes the Interface layer useful. The admission
 * gate for that boundary is `test/interface/check_inline_only.py`.
 *
 * `ABIX_INTERFACE_CONTRACT_VERSION` versions these records, not the provider's
 * interfaces. Each interface's own identity is `abix_interface_id`.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/CABI/Module.h"
#include "SKL/ABIX/CABI/OwnerLease.h"
#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_INTERFACE_CONTRACT_VERSION_MAJOR 0
#define ABIX_INTERFACE_CONTRACT_VERSION_MINOR 1
#define ABIX_INTERFACE_CONTRACT_VERSION_PATCH 0

#define ABIX_INTERFACE_CONTRACT_VERSION                                                                   \
    SKL_ABIX_VERSION_NUMBER(ABIX_INTERFACE_CONTRACT_VERSION_MAJOR, ABIX_INTERFACE_CONTRACT_VERSION_MINOR, \
        ABIX_INTERFACE_CONTRACT_VERSION_PATCH)

#define ABIX_INTERFACE_CONTRACT_VERSION_STRING                                                                   \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_INTERFACE_CONTRACT_VERSION_MAJOR, ABIX_INTERFACE_CONTRACT_VERSION_MINOR, \
        ABIX_INTERFACE_CONTRACT_VERSION_PATCH)

/* Stable interface identity: the AMC content hash of the interface name,
 * version and ordered method signatures. Never a class name or a vtable. */
typedef abix_hash128 abix_interface_id;

/* One method's ABI signature hash. */
typedef abix_hash128 abix_interface_method_hash;

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus)
static_assert(ABIX_INTERFACE_CONTRACT_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "interface contract ABI v0.1.0");
static_assert(sizeof(abix_interface_id) == 16, "abix_interface_id must stay 16 bytes");
static_assert(sizeof(abix_interface_method_hash) == 16, "abix_interface_method_hash must stay 16 bytes");
#else
_Static_assert(ABIX_INTERFACE_CONTRACT_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "interface contract ABI v0.1.0");
_Static_assert(sizeof(abix_interface_id) == 16, "abix_interface_id must stay 16 bytes");
_Static_assert(sizeof(abix_interface_method_hash) == 16, "abix_interface_method_hash must stay 16 bytes");
#endif

#endif /* SKL_ABIX_CABI_INTERFACE_H */
