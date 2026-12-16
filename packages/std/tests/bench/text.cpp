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
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import abix.test.bench;
import skl.abix.utils;
#include "mtest_compat.hpp"

namespace {

// Longer than libstdc++'s 15-byte small-string buffer, so both sides allocate.
constexpr const char *kName = "module::some_long_function_name_for_benchmark";

// OwnedText is the allocator-backed text kept by Function/Object handles;
// std::string is the baseline. The reuse rows are the interesting ones:
// OwnedText::assign releases and reallocates by contract, while std::string
// keeps its capacity, so the gap is what routing handle text through the
// process-wide allocator costs on a rename/rebind loop.

void BM_Text_owned_assign(abix::test::bench::State &state) {
    for (auto _ : state) {
        skl::abix::OwnedText text;
        text.assign(kName);
        abix::test::bench::DoNotOptimize(text.c_str());
    }
}

void BM_Text_std_assign(abix::test::bench::State &state) {
    for (auto _ : state) {
        std::string text(kName);
        abix::test::bench::DoNotOptimize(text.c_str());
    }
}

void BM_Text_owned_assign_reuse(abix::test::bench::State &state) {
    skl::abix::OwnedText text;
    for (auto _ : state) {
        text.assign(kName);
        abix::test::bench::DoNotOptimize(text.c_str());
    }
}

void BM_Text_std_assign_reuse(abix::test::bench::State &state) {
    std::string text;
    for (auto _ : state) {
        text.assign(kName);
        abix::test::bench::DoNotOptimize(text.c_str());
    }
}

}   // namespace

BENCHMARK(BM_Text_owned_assign)->Name("BM_Text/owned_assign");
BENCHMARK(BM_Text_std_assign)->Name("BM_Text/std_assign");
BENCHMARK(BM_Text_owned_assign_reuse)->Name("BM_Text/owned_assign_reuse");
BENCHMARK(BM_Text_std_assign_reuse)->Name("BM_Text/std_assign_reuse");

ABIX_BENCH_SUITE(text)
