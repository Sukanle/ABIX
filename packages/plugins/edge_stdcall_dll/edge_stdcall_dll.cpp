module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugins_edge_stdcall_dll_edge_stdcall_dll;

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

extern "C" SKL_ABIX_CALL_STDCALL int compute_std(int a, int b) { return a * b; }

// clang-format off
// This DLL registers compute with the stdcall tag.
SKL_ABIX_DEFINE_TABLE(
    SKL_ABIX_ENTRY_CC("compute", compute_std, Stdcall),
)
// clang-format on