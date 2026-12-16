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
import skl.abix.runtime;

import abix.test.support;

import mcpplibs.mtest;

using abix::test::dll_path;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::runtime::Closure;

UTest case_1{"6.abi_function_callback", tag{"[callback][prompt6]"}, [] {
                 static_assert(
                     sizeof(Closure<void(int)>) == 8, "skl::abix::runtime::Closure must be 8 bytes (uint 64_t handle)");
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("callback_dll").c_str()))));

                 auto reg = Function<void(Closure<void(int)>)>(lib, "register_callback");
                 auto has = Function<int()>(lib, "has_callback");
                 auto inv = Function<int(int)>(lib, "invoke_callback");
                 auto last = Function<int()>(lib, "get_last_invoked");
                 auto clear = Function<void()>(lib, "clear_callback");
                 expect(fatal(static_cast<bool>(reg.valid())));

                 int captured = 100;
                 Closure<void(int)> cb = [&captured](int x) { captured += x; };
                 expect(fatal(static_cast<bool>(cb)));
                 expect(static_cast<bool>(reg.call(std::move(cb)).ok()));
                 expect(fatal(static_cast<bool>(*has.call() == 1)));

                 expect(fatal(static_cast<bool>(*inv.call(5) == 0)));
                 expect(fatal(static_cast<bool>(*last.call() == 5)));

                 expect(static_cast<bool>(clear.call().ok()));
                 expect(fatal(static_cast<bool>(*has.call() == 0)));
                 expect(fatal(static_cast<bool>(*inv.call(1) == -1)));
             }};
