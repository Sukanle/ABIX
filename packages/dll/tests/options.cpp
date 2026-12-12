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

import std.compat;

import skl.abix.dll;
import skl.abix.conf;
import skl.abix.error;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::LOAD_OPTIONS_VERSION;

using skl::abix::dll::CallError;
using skl::abix::dll::LoadMode;
using skl::abix::dll::LoadOptions;
using skl::abix::dll::Object;

using skl::abix::version_number;

UTest case_2{"dll.options extensible layout round-trips through Control", tag{"[dll][options]"}, [] {
                 static_assert(LOAD_OPTIONS_VERSION == version_number(0, 1, 0), "options ABI v0.1.0");

                 LoadOptions options;
                 expect(static_cast<bool>(options.abi_version == LOAD_OPTIONS_VERSION));
                 expect(static_cast<bool>(options.struct_size == 0));
                 // loader_id 0 / resolver 0 / integrity 0 is the built-in OS
                 // loader. Non-zero values are covered by loader_backend.cpp.

                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options))));

                 const LoadOptions snapshot = lib.load_options();
                 expect(static_cast<bool>(snapshot.abi_version == LOAD_OPTIONS_VERSION));
                 expect(static_cast<bool>(snapshot.struct_size == static_cast<uint32_t>(sizeof(LoadOptions))));
                 expect(static_cast<bool>(snapshot.loader_id == 0));
                 expect(static_cast<bool>(snapshot.resolver == 0));
                 expect(static_cast<bool>(snapshot.integrity == 0));

                 // reload() without explicit options inherits the stored snapshot.
                 expect(fatal(static_cast<bool>(lib.reload(dll_path("math_dll").c_str()))));
                 expect(static_cast<bool>(lib.load_options().loader_id == 0));
             }};

UTest case_1061{"dll.options unknown abi version fails closed", tag{"[dll][options]"}, [] {
                    LoadOptions options;
                    options.abi_version = LOAD_OPTIONS_VERSION + 1;

                    Object lib;
                    expect(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options) == CallError::INVALID));
                    expect(static_cast<bool>(!(lib.is_loaded())));
                }};

UTest case_1445{"dll.options a smaller struct_size fails closed", tag{"[dll][options]"}, [] {
                    LoadOptions options;
                    options.struct_size = 4;

                    Object lib;
                    expect(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options) == CallError::INVALID));
                    expect(static_cast<bool>(!(lib.is_loaded())));
                }};

UTest case_1803{"dll.options an invalid mode fails closed", tag{"[dll][options]"}, [] {
                    LoadOptions options;
                    options.mode = static_cast<LoadMode>(9);

                    Object lib;
                    expect(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options) == CallError::INVALID));
                    expect(static_cast<bool>(!(lib.is_loaded())));
                }};
