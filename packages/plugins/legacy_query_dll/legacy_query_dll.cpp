module;
#define SKL_ABIX_ALLOW_REMOVED_V1 1
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Module.h"

export module skl.abix.test.plugins_legacy_query_dll_legacy_query_dll;

import skl.abix;
import skl.mics.utils;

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
 * A 0.5-style provider that only exports the removed `abix_module_query_v1`
 * entry. The 0.6.0 host looks up `abix_module_query`, so discovery must fail
 * closed and report that the legacy symbol is still present. The escape hatch
 * only exists so this fixture can name the removed symbol.
 */

namespace {

const abix_module_manifest g_manifest = {
    ABIX_MANIFEST_VERSION,
    0U,
    0U,
    0U,
    nullptr,
    0U,
    0U,
    nullptr,
};

}   // namespace

extern "C" SKL_ABIX_DLL_EXPORT const abix_module_manifest *abix_module_query_v1(void) { return &g_manifest; }