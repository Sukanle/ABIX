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

export module skl.abix.test.runtime_tests_identity;

import std.compat;

import skl.abix.rcu;
import skl.abix.runtime;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::UTest;

UTest runtime_identity{
    "the C ABI and the C++ projection name the same process-wide objects", [] {
        abix_runtime *runtime = abix_runtime_process();
        expect(runtime != nullptr);

        expect(reinterpret_cast<void *>(abix_runtime_slot_pool(runtime))
               == static_cast<void *>(&skl::abix::runtime::SlotPool::instance()));

        expect(abix_runtime_domain_handle(runtime) == skl::abix::rcu::DomainProxy::process().native_domain());

        expect(abix_runtime_slot_pool(runtime) == abix_runtime_slot_pool(abix_runtime_process()));
        expect(abix_runtime_domain_handle(runtime) == abix_runtime_domain_handle(abix_runtime_process()));
    }};
