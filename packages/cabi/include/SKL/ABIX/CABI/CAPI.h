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
#ifndef SKL_ABIX_CABI_CAPI_H
#define SKL_ABIX_CABI_CAPI_H

#include "SKL/ABIX/CABI/Config.h"

/*
 * ABIX C ABI umbrella (core).
 *
 * This header is the complete core C surface of the runtime package. It is
 * valid C11 and C++17; a C consumer should include only this file and link the
 * `ABIX::capi` target (or the `libabix-runtime-*` shared libraries).
 *
 * Included:
 *   - process runtime, RCU domain bracket and layout probe;
 *   - process-wide allocator;
 *   - owner handles and the Host-provided lease table;
 *   - the module manifest C layout and the fixed provider entry;
 *   - the Interface contract records: interface identity, method adapter
 *     table and the owner/lease pair;
 *   - the C ABI loader (`SKL/ABIX/CABI/Loader.h`);
 *   - STD callback and owned-string records.
 *
 * Deliberately not included:
 *   - the compiled hash-index (`SKL/ABIX/CABI/Search.h`);
 *   - the ELF/Mach-O/PE parser (`SKL/ABIX/CABI/Binary.h`);
 *   - the WASM profile/codec/contract (`SKL/ABIX/CABI/WASM.h`);
 *   - the C++ `dll::Object` / `dll::Function` wrapper over that loader;
 *   - the C++ Interface proxy/lease/table classes;
 *   - the C++ ABIX-STD templates.
 *
 * Each optional sub-umbrella carries its own `abi_version` probe; a consumer
 * checks the ones it uses.
 *
 * Versioning: `ABIX_C_API_VERSION` is the compile-time surface version. The
 * individual contracts keep their own versions (`ABIX_RUNTIME_ABI_VERSION`,
 * `ABIX_ALLOCATOR_ABI_VERSION`, `ABIX_DOMAIN_API_VERSION`,
 * `ABIX_OWNER_LEASE_ABI_VERSION`, `ABIX_MANIFEST_VERSION`). A consumer must
 * check each one it uses.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/CABI/Allocator.h"
#include "SKL/ABIX/CABI/Interface.h"
#include "SKL/ABIX/CABI/Loader.h"
#include "SKL/ABIX/CABI/Module.h"
#include "SKL/ABIX/CABI/OwnerLease.h"
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/STD/Callback.h"
#include "SKL/ABIX/CABI/STD/OwnedString.h"
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/Macros.h"

ABIX_CABI_EXTERN_BEGIN

#define ABIX_C_API_VERSION_MAJOR 0
#define ABIX_C_API_VERSION_MINOR 1
#define ABIX_C_API_VERSION_PATCH 0

#define ABIX_C_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_C_API_VERSION_MAJOR, ABIX_C_API_VERSION_MINOR, ABIX_C_API_VERSION_PATCH)

#define ABIX_C_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_C_API_VERSION_MAJOR, ABIX_C_API_VERSION_MINOR, ABIX_C_API_VERSION_PATCH)

ABIX_CABI_EXTERN_END

#if ABIX_C_API_VERSION != SKL_ABIX_VERSION_NUMBER(0, 1, 0)
#  error the C ABI surface version is 0.1.0
#endif

#endif   // SKL_ABIX_CABI_CAPI_H
