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
#ifndef SKL_ABIX_CAPI_H
#define SKL_ABIX_CAPI_H

/*
 * ABIX C ABI umbrella.
 *
 * This header is the complete C surface of the runtime package. It is valid
 * C11 and C++17; a C consumer should include only this file and link the
 * `ABIX::c` target (or the two `libabix-runtime-*` shared libraries).
 *
 * Included:
 *   - process runtime, RCU domain bracket and layout probe;
 *   - process-wide allocator;
 *   - owner handles and the Host-provided lease table;
 *   - the module manifest C layout and the fixed provider entry;
 *   - STD callback and owned-string records.
 *
 * Deliberately not included:
 *   - the C++ `dll::Object` / `dll::Function` loader (use the manifest entry
 *     and the raw adapter, or keep those in C++);
 *   - the C++ Interface proxy/lease/table classes;
 *   - the C++ ABIX-STD templates (`abix_str<T>`, `abix_span<T>`,
 *     `abix_result<T>`, `abix_optional<T>`); the concrete C records are added
 *     separately when a consumer needs them;
 *   - Error/Status/Log C++ types.
 *
 * The compiled slow-path records have their own headers:
 *   - `SKL/ABIX/Runtime/SearchABI.h` for the hash-index build/lookup;
 *   - `SKL/ABIX/Binary/BinaryABI.h` for the ELF/Mach-O/PE parser.
 * Each has its own `abi_version` probe; a consumer checks the ones it uses.
 *
 * Versioning: `ABIX_C_API_VERSION` is the compile-time surface version. The
 * individual contracts keep their own versions (`ABIX_RUNTIME_ABI_VERSION`,
 * `ABIX_ALLOCATOR_ABI_VERSION`, `ABIX_DOMAIN_API_VERSION`,
 * `ABIX_OWNER_LEASE_ABI_VERSION`, `ABIX_MANIFEST_VERSION`). A consumer must
 * check each one it uses.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Interface/ModuleABI.h"
#include "SKL/ABIX/Interface/OwnerLeaseABI.h"
#include "SKL/ABIX/Runtime/RuntimeABI.h"
#include "SKL/ABIX/STD/Callback.h"
#include "SKL/ABIX/STD/OwnedString.h"
#include "SKL/ABIX/Util/Allocator.h"
#include "SKL/ABIX/Util/Config.h"
#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_C_API_VERSION_MAJOR 0
#define ABIX_C_API_VERSION_MINOR 1
#define ABIX_C_API_VERSION_PATCH 0

#define ABIX_C_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_C_API_VERSION_MAJOR, ABIX_C_API_VERSION_MINOR, ABIX_C_API_VERSION_PATCH)

#define ABIX_C_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_C_API_VERSION_MAJOR, ABIX_C_API_VERSION_MINOR, ABIX_C_API_VERSION_PATCH)

#ifdef __cplusplus
}
#endif

#if ABIX_C_API_VERSION != SKL_ABIX_VERSION_NUMBER(0, 1, 0)
#  error the C ABI surface version is 0.1.0
#endif

#endif /* SKL_ABIX_CAPI_H */
