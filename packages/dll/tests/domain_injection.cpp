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
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.dll_tests_domain_injection;

import std.compat;
import skl.abix.dll;
import skl.abix.rcu;
import abix.test.support;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;
using skl::abix::dll::Function;
using skl::abix::dll::LoadOptions;
using skl::abix::dll::Object;

UTest domain_injection{
    "Object binds to the runtime selected in LoadOptions", [] {
        abix_runtime *a = ::abix_runtime_create();
        abix_runtime *b = ::abix_runtime_create();
        expect(fatal(static_cast<bool>(a != nullptr)));
        expect(fatal(static_cast<bool>(b != nullptr)));

        {
            LoadOptions oa;
            oa.runtime = a;
            Object la;
            expect(fatal(static_cast<bool>(la.load(dll_path("math_dll").c_str(), oa))));
            expect(fatal(static_cast<bool>(la.control()->domain.native_domain() == ::abix_runtime_domain_handle(a))));

            LoadOptions ob;
            ob.runtime = b;
            Object lb;
            expect(fatal(static_cast<bool>(lb.load(dll_path("math_dll").c_str(), ob))));
            expect(fatal(static_cast<bool>(lb.control()->domain.native_domain() == ::abix_runtime_domain_handle(b))));

            Function<int(int, int)> fa(la, "add");
            Function<int(int, int)> fb(lb, "add");
            expect(fatal(static_cast<bool>(fa.valid())));
            expect(fatal(static_cast<bool>(fb.valid())));
            expect(fatal(static_cast<bool>(*fa.call(2, 3) == 5)));
            expect(fatal(static_cast<bool>(*fb.call(4, 5) == 9)));
        }

        ::abix_runtime_destroy(a);
        ::abix_runtime_destroy(b);
    }};
