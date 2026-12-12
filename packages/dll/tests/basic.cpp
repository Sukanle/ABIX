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
import skl.abix.runtime;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;
using abix::test::file_exists;

using skl::abix::DLL_SUFFIX;
using skl::abix::TABLE_MAGIC;

using skl::abix::Status;
using skl::abix::dll::CallError;
using skl::abix::dll::FnSig;
using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::runtime::Entry;
using skl::abix::runtime::HashIndex;
using skl::abix::runtime::Index;
using skl::abix::runtime::LookupResult;
using skl::abix::runtime::Table;

using skl::abix::runtime::find_index;

UTest case_1{"1.basic_math_linear_scan", tag{"[basic][prompt1]"}, [] {
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                 expect(fatal(static_cast<bool>(lib.is_loaded())));

                 auto add = Function<int(int, int)>(lib, "add");
                 expect(fatal(static_cast<bool>(add.valid())));
                 expect(fatal(static_cast<bool>(add.handle_id() == 0U)));
                 expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));
                 expect(fatal(static_cast<bool>(*add.call(-5, 5) == 0)));

                 auto mul = Function<double(double, double)>(lib, "multiply");
                 expect(fatal(static_cast<bool>(mul.valid())));
                 expect(fatal(static_cast<bool>(*mul.call(1.5, 4.0) == 6.0)));

                 const Table *t = lib.get_table();
                 expect(fatal(static_cast<bool>(t->magic == TABLE_MAGIC)));
                 static_assert(std::is_trivial_v<Entry>);
                 static_assert(std::is_trivial_v<Table>);

                 Index idx;
                 HashIndex empty_idx;
                 expect(fatal(static_cast<bool>(
                     find_index(*t, empty_idx, "add", FnSig<int(int, int)>::value, 0, idx) == LookupResult::OK)));
             }};

UTest case_1482{"API-01.try_call separates a zero result from a failure", tag{"[dll][error]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                    int out = 99;
                    Function<int(int, int)> add(lib, "add");
                    expect(fatal(static_cast<bool>(add.valid())));
                    expect(static_cast<bool>(add.try_call(out, 2, 3) == CallError::NONE));
                    expect(static_cast<bool>(out == 5));

                    Function<int(int, int)> missing(lib, "does_not_exist");
                    int untouched = 42;
                    const Status failure = missing.try_call(untouched, 2, 3);
                    expect(static_cast<bool>(failure != CallError::NONE));
                    expect(static_cast<bool>(untouched == 42));
                }};

UTest case_2116{"API-03.a raw view detects a reloaded image", tag{"[dll][lifetime]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                    Function<int(int, int)> add(lib, "add");
                    expect(fatal(static_cast<bool>(add.valid())));
                    auto view = add.raw();
                    expect(fatal(static_cast<bool>(view.valid())));
                    expect(fatal(static_cast<bool>(view.fn != nullptr)));
                    expect(static_cast<bool>(*add.call(1, 2) == 3));

                    expect(fatal(static_cast<bool>(lib.reload(dll_path("math_dll").c_str()))));
                    expect(static_cast<bool>(!(view.valid())));        // the old image is retired
                    expect(static_cast<bool>(view.fn != nullptr));     // but the pointer is still observable
                    expect(static_cast<bool>(*add.call(2, 3) == 5));   // call() revalidates against the new image
                    expect(static_cast<bool>(add.raw().valid()));
                }};

UTest case_2791{"API-02.Function owns the name it resolved with", tag{"[dll][lifetime]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                    std::string name = "add";
                    Function<int(int, int)> add(lib, name.c_str());
                    expect(fatal(static_cast<bool>(add.valid())));
                    // The temporary the caller used must not be part of the handle's lifetime.
                    name.assign(64, 'x');
                    expect(static_cast<bool>(*add.call(2, 3) == 5));
                }};

UTest case_3224{"2.cross_compiler_variant", tag{"[cross][prompt2]"}, [] {
                    for (const char *dir : {"./", "./variants/tool_x/version_dll", "./variants/tool_y/version_dll",
                             "./variants/msvc_x64/version_dll"}) {
                        std::string full = std::string(dir) + "/version_dll" + std::string(DLL_SUFFIX);
                        if (!file_exists(full)) continue;
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(full.c_str()))));
                        auto get_tag = Function<const char *()>(lib, "get_build_tag");
                        auto sum = Function<int(int, int)>(lib, "get_int_sum");
                        auto mul = Function<double(double, double)>(lib, "get_double_mul");
                        expect(fatal(static_cast<bool>(get_tag.valid())));
                        expect(fatal(static_cast<bool>(*sum.call(10, 20) == 30)));
                        expect(fatal(static_cast<bool>(*mul.call(2.5, 4.0) == 10.0)));
                        const char *tag = *get_tag.call();
                        expect(static_cast<bool>(tag != nullptr));
                    }
                }};

UTest case_4507{"3.signature_hash_check", tag{"[typesafe][prompt3]"}, [] {
                    skl::abix::dll::Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("sigcheck_dll").c_str()))));

                    auto ok = Function<void(int)>(lib, "process");
                    expect(fatal(static_cast<bool>(ok.valid())));
                    expect(static_cast<bool>(ok.call(42).ok()));

                    Function<void(double)> bad;
                    expect(fatal(static_cast<bool>(bad.try_resolve(lib, "process") == CallError::SIG_MISMATCH)));
                    expect(fatal(static_cast<bool>(!bad.valid())));
                    expect(static_cast<bool>(bad.try_call(1.0) == CallError::TABLE_CHANGED));

                    Index idx;
                    HashIndex empty_idx;
                    auto r = find_index(*lib.get_table(), empty_idx, "process", FnSig<void(double)>::value, 0, idx);
                    expect(fatal(static_cast<bool>(r == LookupResult::SIG_MISMATCH)));
                }};
