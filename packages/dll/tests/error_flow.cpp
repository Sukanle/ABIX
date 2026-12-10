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
import skl.abix.error;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::CALL_DOMAIN;

using skl::abix::ErrorCode;
using skl::abix::Status;
using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::Object;

using skl::abix::is_canonical;
using skl::abix::is_success;
using skl::abix::to_error_code;

UTest case_3{"error_flow.load_reports_explicitly", tag{"[error][dll]"}, [] {
                 Object lib;
                 const std::string path = dll_path("math_dll");

                 const Status loaded = lib.load(path.c_str());
                 expect(fatal(static_cast<bool>(loaded)));
                 expect(static_cast<bool>(loaded == CallError::NONE));
                 expect(static_cast<bool>(lib.unload()));

                 const Status failed = lib.load("/nonexistent/abix/error_flow_test");
                 expect(static_cast<bool>(!(failed)));
                 expect(static_cast<bool>(failed == CallError::LOAD_FAILED));
             }};

UTest case_512{"error_flow.reload_reports_explicitly", tag{"[error][dll]"}, [] {
                   Object lib;
                   const std::string path = dll_path("math_dll");

                   expect(fatal(static_cast<bool>(lib.load(path.c_str()))));
                   expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));

                   // A failed reload leaves the previous image in place.
                   const Status error = lib.reload("/nonexistent/abix/error_flow_test");
                   expect(static_cast<bool>(!(error)));
                   expect(static_cast<bool>(error == CallError::LOAD_FAILED));
                   expect(static_cast<bool>(lib.is_loaded()));
               }};

UTest case_1040{"error_flow.resolve_reports_explicitly", tag{"[error][dll]"}, [] {
                    Object lib;
                    const std::string path = dll_path("math_dll");
                    expect(fatal(static_cast<bool>(lib.load(path.c_str()))));

                    Function<int(int, int)> add;
                    expect(static_cast<bool>(add.try_resolve(lib, "add") == CallError::NONE));
                    expect(static_cast<bool>(add.valid()));

                    expect(static_cast<bool>(add.try_resolve(lib, "missing") == CallError::NOT_FOUND));
                    expect(static_cast<bool>(!add.valid()));

                    Function<double(double, double)> wrong_signature;
                    expect(static_cast<bool>(wrong_signature.try_resolve(lib, "add") == CallError::SIG_MISMATCH));
                    expect(static_cast<bool>(!wrong_signature.valid()));

                    Function<int(int, int)> compat;
                    expect(static_cast<bool>(compat.resolve(lib, "missing") == CallError::NOT_FOUND));
                }};

UTest case_1810{"error_flow.unload_is_explicit_and_codes_survive", tag{"[error][lifecycle]"}, [] {
                    const ErrorCode saved = to_error_code(CallError::STALE_HANDLE);
                    expect(static_cast<bool>(saved.domain == CALL_DOMAIN));
                    expect(static_cast<bool>(saved.value == static_cast<int32_t>(CallError::STALE_HANDLE)));
                    expect(static_cast<bool>(is_canonical(saved)));
                    expect(static_cast<bool>(!is_success(saved)));

                    {
                        Object lib;
                        const std::string path = dll_path("math_dll");
                        expect(fatal(static_cast<bool>(lib.load(path.c_str()))));

                        Function<int(int, int)> add;
                        expect(fatal(static_cast<bool>(add.try_resolve(lib, "add") == CallError::NONE)));

                        const Status error = lib.unload();
                        expect(static_cast<bool>(!(error)));
                        expect(static_cast<bool>(error == CallError::STALE_HANDLE));

                        // The handle keeps the module alive; the saved code is already independent
                        // of it and stays comparable after the object goes away.
                        expect(static_cast<bool>(*add.call(2, 3) == 5));
                    }

                    expect(static_cast<bool>(saved.domain == CALL_DOMAIN));
                    expect(static_cast<bool>(saved.value == static_cast<int32_t>(CallError::STALE_HANDLE)));
                    expect(static_cast<bool>(is_canonical(saved)));
                    expect(static_cast<bool>(!is_success(saved)));
                }};
