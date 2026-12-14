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

export module skl.abix.test.rcu_tests_multidomain;

import std.compat;
import skl.abix.rcu;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::UTest;

UTest multidomain{
    "isolated runtimes have independent domains and module counters", [] {
        abix_runtime *a = ::abix_runtime_create();
        abix_runtime *b = ::abix_runtime_create();
        expect(fatal(static_cast<bool>(a != nullptr)));
        expect(fatal(static_cast<bool>(b != nullptr)));
        expect(fatal(static_cast<bool>(a != b)));

        skl::abix::rcu::DomainProxy da(a);
        skl::abix::rcu::DomainProxy db(b);
        expect(fatal(static_cast<bool>(da.native_domain() != db.native_domain())));
        expect(fatal(static_cast<bool>(da.native_domain() != skl::abix::rcu::DomainProxy::process().native_domain())));

        expect(static_cast<bool>(da.enter()));
        expect(static_cast<bool>(db.enter()));
        da.exit();
        db.exit();

        expect(static_cast<bool>(::abix_runtime_next_module_id(a) == 1));
        expect(static_cast<bool>(::abix_runtime_next_module_id(a) == 2));
        expect(static_cast<bool>(::abix_runtime_next_module_id(b) == 1));
        expect(static_cast<bool>(::abix_runtime_next_module_id(a) == 3));

        ::abix_runtime_destroy(a);
        ::abix_runtime_destroy(b);
    }};
