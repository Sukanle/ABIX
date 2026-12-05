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

/*
 * Compile-time proof that the C ABI umbrella and its headers are valid C11.
 *
 * The runtime manifest path is covered by test/cross_compiler/c_consumer.c,
 * which is built only when the cross-compiler fixture is enabled. This target
 * is part of the ordinary test build so a C++-only construct cannot slip into
 * the C spelling unnoticed.
 */

#include "SKL/ABIX/CAPI.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(abix_interface_method) == 32, "abix_interface_method layout");
_Static_assert(sizeof(abix_interface_manifest_entry) == 40, "abix_interface_manifest_entry layout");
_Static_assert(sizeof(abix_module_manifest) == 40, "abix_module_manifest layout");
_Static_assert(offsetof(abix_interface_manifest_entry, methods) == 24, "methods offset");
_Static_assert(offsetof(abix_module_manifest, interfaces) == 16, "interfaces offset");
_Static_assert(offsetof(abix_module_manifest, extensions) == 32, "extensions offset");
#endif

_Static_assert(ABIX_C_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "C ABI surface version");
_Static_assert(ABIX_MANIFEST_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "manifest ABI version");
_Static_assert(SKL_ABIX_PROJECT_VERSION == SKL_ABIX_VERSION_NUMBER(0, 7, 0), "Version.h macros expand in C11");

int main(void) {
    abix_module_manifest manifest;
    memset(&manifest, 0, sizeof(manifest));
    manifest.manifest_version = ABIX_MANIFEST_VERSION;
    manifest.module_abi_version = 1;

    if (manifest.manifest_version != ABIX_MANIFEST_VERSION) return 1;
    if (manifest.module_abi_version != 1u) return 2;
    if (manifest.interface_count != 0u) return 3;

    printf("module ABI C header: ok\n");
    return 0;
}
