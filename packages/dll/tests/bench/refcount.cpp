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
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Allocator.h"

export module skl.abix.test.dll_tests_bench_refcount;

import std.compat;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import abix.test.bench;
import skl.abix.dll;

#include "mtest_compat.hpp"
namespace {

struct Payload {
    uint64_t value = 42;
};

// Copy + destroy of one strong reference: an increment and a decrement of the
// control block. The control block is deliberately process-static so the number
// is the refcount path, not the allocation that creates the object.
//
// RefPtr keeps a plain uint32_t refcount (single-thread ownership by design), so
// only SharedPtr is run with Threads(). Its atomic strong count is the path that
// degrades when several threads keep the same object alive, and std::shared_ptr
// gives the baseline for that shape.

void BM_RefCount_abix_ref(abix::test::bench::State &state) {
    static Payload payload;
    static skl::abix::dll::RefPtr<Payload> base(&payload, nullptr);
    for (auto _ : state) {
        skl::abix::dll::RefPtr<Payload> copy(base);
        abix::test::bench::DoNotOptimize(copy.get());
    }
}

void BM_RefCount_abix_shared(abix::test::bench::State &state) {
    static Payload payload;
    static skl::abix::dll::SharedPtr<Payload> base(&payload, nullptr);
    for (auto _ : state) {
        skl::abix::dll::SharedPtr<Payload> copy(base);
        abix::test::bench::DoNotOptimize(copy.get());
    }
}

void BM_RefCount_std_shared(abix::test::bench::State &state) {
    static std::shared_ptr<Payload> base = std::make_shared<Payload>();
    for (auto _ : state) {
        std::shared_ptr<Payload> copy(base);
        abix::test::bench::DoNotOptimize(copy.get());
    }
}

}   // namespace

BENCHMARK(BM_RefCount_abix_ref)->Name("BM_RefCount/abix_ref");
BENCHMARK(BM_RefCount_abix_shared)
    ->Name("BM_RefCount/abix_shared")
    ->Threads(1)
    ->Threads(2)
    ->Threads(4)
    ->Threads(8)
    ->Threads(16);
BENCHMARK(BM_RefCount_std_shared)
    ->Name("BM_RefCount/std_shared")
    ->Threads(1)
    ->Threads(2)
    ->Threads(4)
    ->Threads(8)
    ->Threads(16);

ABIX_BENCH_SUITE(refcount)
