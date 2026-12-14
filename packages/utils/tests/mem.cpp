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
#include <stdint.h>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.utils_tests_mem;

import std.compat;

import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

struct Tracked {
    static int constructed;
    static int destroyed;

    Tracked() noexcept
        : value(7) {
        ++constructed;
    }
    ~Tracked() { ++destroyed; }

    int value;
};

int Tracked::constructed = 0;
int Tracked::destroyed = 0;

}   // namespace

UTest case_290{"39.mem array helpers replace new[]", tag{"[mem]"}, [] {
                   Tracked::constructed = 0;
                   Tracked::destroyed = 0;

                   Tracked *items = skl::abix::mem::create_array<Tracked>(3);
                   expect(fatal(static_cast<bool>(items != nullptr)));
                   expect(static_cast<bool>(Tracked::constructed == 3));
                   for (int i = 0; i < 3; ++i)
                       expect(static_cast<bool>(items[i].value == 7));

                   skl::abix::mem::destroy_array(items, 3);
                   expect(static_cast<bool>(Tracked::destroyed == 3));

                   expect(static_cast<bool>(skl::abix::mem::create_array<Tracked>(0) == nullptr));
                   skl::abix::mem::destroy_array<Tracked>(nullptr, 0);
               }};

UTest case_814{
    "40.mem array allocation rejects overflow", tag{"[mem]"}, [] {
        expect(static_cast<bool>(skl::abix::mem::alloc_array(std::numeric_limits<size_t>::max(), 2) == nullptr));
        expect(static_cast<bool>(skl::abix::mem::alloc_array(2, std::numeric_limits<size_t>::max()) == nullptr));
    }};
