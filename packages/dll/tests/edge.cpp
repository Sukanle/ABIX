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

module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.dll_tests_edge;

import std.compat;

import skl.abix.dll;
import skl.abix.utils;
import skl.abix.error;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;
using abix::test::file_exists;

using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::Object;

UTest case_1{"10.edge_handling", tag{"[edge][prompt10]"}, [] {
                 {
                     Object lib;
                     expect(fatal(static_cast<bool>(lib.load(dll_path("edge_dll").c_str()))));
                     Function<int(int, int)> missing;
                     expect(static_cast<bool>(missing.try_resolve(lib, "no_such_fn") == CallError::NOT_FOUND));
                     expect(fatal(static_cast<bool>(!missing.valid())));
                 }

                 {
                     auto *lib = new Object;
                     expect(fatal(static_cast<bool>(lib->load(dll_path("edge_dll").c_str()))));
                     auto fn = Function<int(int, int)>(*lib, "compute");
                     expect(fatal(static_cast<bool>(fn.valid())));
                     lib->force_unload();
                     expect(fatal(static_cast<bool>(!fn.valid())));
                     int r = 99;
                     expect(static_cast<bool>(fn.try_call(r, 3, 2) == CallError::NOT_LOADED));
                     expect(static_cast<bool>(r == 99));

                     delete lib;
                     expect(static_cast<bool>(!fn.call(
                         1, 2)));   // handle outlives the Object: shared Control keeps it safe and reports not_loaded
                 }

                 {
                     Object lib;
                     expect(fatal(static_cast<bool>(lib.load(dll_path("edge_dll").c_str()))));
                     auto fn = Function<int(int, int)>(lib, "compute");
                     expect(fatal(static_cast<bool>(fn.valid())));
                     expect(fatal(static_cast<bool>(!(lib.unload()))));
                     expect(fatal(static_cast<bool>(lib.is_loaded())));
                     expect(fatal(static_cast<bool>(*fn.call(10, 4) == 6)));
                 }

                 {
                     if (!file_exists(dll_path("edge_stdcall_dll"))) {
                         (void)0 /* WARN: "missing edge_stdcall_dll, skip calling convention test" */;
                         return;
                     }
                     Object lib;
                     expect(fatal(static_cast<bool>(lib.load(dll_path("edge_stdcall_dll").c_str()))));
                     Function<int(int, int)> wrong;
                     expect(static_cast<bool>(wrong.try_resolve(lib, "compute") == CallError::SIG_MISMATCH));
                     expect(fatal(static_cast<bool>(!wrong.valid())));

                     auto right = Function<int(int, int), SKL_ABIX_CCPICK(Stdcall)>(lib, "compute");
                     expect(fatal(static_cast<bool>(right.valid())));
                     expect(fatal(static_cast<bool>(*right.call(6, 7) == 42)));
                 }
             }};
