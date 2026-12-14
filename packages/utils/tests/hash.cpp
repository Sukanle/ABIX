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
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.utils_tests_hash;

import std.compat;

import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

UTest case_2{"canonical hash is deterministic, domain separated and endian neutral", tag{""}, [] {
                 constexpr char input[] = "Foo";
                 constexpr auto type = skl::abix::utils::canonical_hash(input, 3, 0X54595045ULL);
                 constexpr auto layout = skl::abix::utils::canonical_hash(input, 3, 0X4C41594F55545F31ULL);
                 constexpr auto again = skl::abix::utils::canonical_hash(input, 3, 0X54595045ULL);

                 static_assert(type.lo == 0X9E4865E33F33EF18ULL);
                 static_assert(type.hi == 0XF5973B85E61B6073ULL);
                 static_assert(type == again);
                 expect(fatal(static_cast<bool>(type != layout)));
             }};

UTest case_561{"structural digests encode integers big-endian", tag{""}, [] {
                   using skl::abix::utils::canonical_hash_begin;
                   using skl::abix::utils::canonical_hash_byte;
                   using skl::abix::utils::canonical_hash_u32_be;
                   using skl::abix::utils::canonical_hash_u64_be;

                   auto state = canonical_hash_begin(0X1234);
                   state = canonical_hash_u32_be(state, 0X01020304U);
                   state = canonical_hash_u64_be(state, 0X0102030405060708ULL);

                   auto bytes = canonical_hash_begin(0X1234);
                   for (uint8_t byte : {1, 2, 3, 4, 1, 2, 3, 4, 5, 6, 7, 8})
                       bytes = canonical_hash_byte(bytes, byte);

                   expect(fatal(static_cast<bool>(state.lo == bytes.lo)));
                   expect(fatal(static_cast<bool>(state.hi == bytes.hi)));
               }};
