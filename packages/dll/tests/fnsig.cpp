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

import skl.abix.dll;
import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::dll::FnSigV;

namespace cc = skl::abix::cc;

// Function identity must include the parts that change the call ABI, not only
// the fixed parameter prefix. `int(int)` and `int(int, ...)` are different
// functions, and a calling-convention tag is part of the identity too.

UTest case_346{"function identity distinguishes variadic and calling convention", tag{"[dll][fnsig]"}, [] {
                   static_assert(FnSigV<int(int)> != FnSigV<int(int, ...)>);
                   static_assert(FnSigV<int(int, ...)> == FnSigV<int (*)(int, ...)>);
                   static_assert(FnSigV<int(int)> == FnSigV<int(int), cc::tag::Cdecl>);
                   static_assert(FnSigV<int(int)> != FnSigV<int(int), cc::tag::Stdcall>);
                   (void)0;
               }};
