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

// --- u32 load baseline ---
static uint32_t g_raw_load_u32 = 42;
static std::atomic<uint32_t> g_std_load_u32{42};
static uint32_t g_abix_load_u32 = 42;

static void BM_Raw_Load_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        uint32_t r = g_raw_load_u32;
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Raw_Load_U32);

static void BM_StdAtomic_Load_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        uint32_t r = g_std_load_u32.load(std::memory_order_acquire);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_StdAtomic_Load_U32);

static void BM_ABIX_Atomic_Load_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        uint32_t r = skl::abix::utils::load_acquire(&g_abix_load_u32);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_Atomic_Load_U32);

// --- u32 store baseline ---
static uint32_t g_raw_store_u32 = 0;
static std::atomic<uint32_t> g_std_store_u32{0};
static uint32_t g_abix_store_u32 = 0;

static void BM_Raw_Store_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        g_raw_store_u32 = 42;
        abix::test::bench::DoNotOptimize(g_raw_store_u32);
    }
}
BENCHMARK(BM_Raw_Store_U32);

static void BM_StdAtomic_Store_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        g_std_store_u32.store(42, std::memory_order_release);
        abix::test::bench::DoNotOptimize(g_std_store_u32);
    }
}
BENCHMARK(BM_StdAtomic_Store_U32);

static void BM_ABIX_Atomic_Store_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        skl::abix::utils::store_release(&g_abix_store_u32, 42U);
        abix::test::bench::DoNotOptimize(g_abix_store_u32);
    }
}
BENCHMARK(BM_ABIX_Atomic_Store_U32);

// --- u32 inc baseline ---
static uint32_t g_raw_inc_u32 = 0;
static std::atomic<uint32_t> g_std_inc_u32{0};
static uint32_t g_abix_inc_u32 = 0;

static void BM_Raw_Inc_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        ++g_raw_inc_u32;
        abix::test::bench::DoNotOptimize(g_raw_inc_u32);
    }
    g_raw_inc_u32 = 0;
}
BENCHMARK(BM_Raw_Inc_U32);

static void BM_StdAtomic_Inc_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        uint32_t r = g_std_inc_u32.fetch_add(1, std::memory_order_relaxed);
        abix::test::bench::DoNotOptimize(r);
    }
    g_std_inc_u32.store(0, std::memory_order_relaxed);
}
BENCHMARK(BM_StdAtomic_Inc_U32);

static void BM_ABIX_Atomic_Inc_U32(abix::test::bench::State &state) {
    for (auto _ : state) {
        uint32_t r = skl::abix::utils::inc_relaxed(&g_abix_inc_u32);
        abix::test::bench::DoNotOptimize(r);
    }
    skl::abix::utils::store_relaxed(&g_abix_inc_u32, 0U);
}
BENCHMARK(BM_ABIX_Atomic_Inc_U32);

// --- u32 load (various memory orders) ---
static void BM_Atomic_Load_U32_Acquire(abix::test::bench::State &state) {
    uint32_t v = 42;
    for (auto _ : state) {
        uint32_t r = skl::abix::utils::load_acquire(&v);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_Load_U32_Acquire);

static void BM_Atomic_Load_U32_Relaxed(abix::test::bench::State &state) {
    uint32_t v = 42;
    for (auto _ : state) {
        uint32_t r = skl::abix::utils::load_relaxed(&v);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_Load_U32_Relaxed);

// --- u32 store (various memory orders) ---
static void BM_Atomic_Store_U32_Release(abix::test::bench::State &state) {
    uint32_t v = 0;
    for (auto _ : state) {
        skl::abix::utils::store_release(&v, 42U);
        abix::test::bench::DoNotOptimize(v);
    }
}
BENCHMARK(BM_Atomic_Store_U32_Release);

static void BM_Atomic_Store_U32_Relaxed(abix::test::bench::State &state) {
    uint32_t v = 0;
    for (auto _ : state) {
        skl::abix::utils::store_relaxed(&v, 42U);
        abix::test::bench::DoNotOptimize(v);
    }
}
BENCHMARK(BM_Atomic_Store_U32_Relaxed);

// --- u32 RMW ---
static void BM_Atomic_Inc_U32(abix::test::bench::State &state) {
    uint32_t v = 0;
    for (auto _ : state) {
        auto r = skl::abix::utils::inc_relaxed(&v);
        abix::test::bench::DoNotOptimize(r);
    }
    skl::abix::utils::store_relaxed(&v, 0U);
}
BENCHMARK(BM_Atomic_Inc_U32);

static void BM_Atomic_Dec_U32(abix::test::bench::State &state) {
    uint32_t v = 100'000'000;
    for (auto _ : state) {
        auto r = skl::abix::utils::dec_relaxed(&v);
        abix::test::bench::DoNotOptimize(r);
    }
    skl::abix::utils::store_relaxed(&v, 100'000'000U);
}
BENCHMARK(BM_Atomic_Dec_U32);

static void BM_Atomic_CAS_U32(abix::test::bench::State &state) {
    uint32_t v = 0;
    for (auto _ : state) {
        auto ok = skl::abix::utils::cas_relaxed(&v, 0U, 1U);
        abix::test::bench::DoNotOptimize(ok);
        skl::abix::utils::store_relaxed(&v, 0U);
    }
}
BENCHMARK(BM_Atomic_CAS_U32);

// --- u64 load/store ---
static void BM_Atomic_Load_U64_Acquire(abix::test::bench::State &state) {
    uint64_t v = 42;
    for (auto _ : state) {
        auto r = skl::abix::utils::load_acquire(&v);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_Load_U64_Acquire);

static void BM_Atomic_Store_U64_Release(abix::test::bench::State &state) {
    uint64_t v = 0;
    for (auto _ : state) {
        skl::abix::utils::store_release(&v, 42ULL);
        abix::test::bench::DoNotOptimize(v);
    }
}
BENCHMARK(BM_Atomic_Store_U64_Release);

static void BM_Atomic_Inc_AcqRel_U64(abix::test::bench::State &state) {
    uint64_t v = 0;
    for (auto _ : state) {
        auto r = skl::abix::utils::inc_acq_rel(&v);
        abix::test::bench::DoNotOptimize(r);
    }
    skl::abix::utils::store_release(&v, 0ULL);
}
BENCHMARK(BM_Atomic_Inc_AcqRel_U64);

// --- pointer load/store ---
static void BM_Atomic_Load_Pointer_Acquire(abix::test::bench::State &state) {
    int payload = 42;
    void *p = &payload;
    for (auto _ : state) {
        void *r = skl::abix::utils::load_acquire(&p);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_Load_Pointer_Acquire);

static void BM_Atomic_Store_Pointer_Release(abix::test::bench::State &state) {
    int payload = 42;
    void *p = nullptr;
    for (auto _ : state) {
        skl::abix::utils::store_release(&p, &payload);
        abix::test::bench::DoNotOptimize(p);
        p = nullptr;
    }
}
BENCHMARK(BM_Atomic_Store_Pointer_Release);

static void BM_Atomic_IncShared(abix::test::bench::State &state) {
    static uint64_t g_shared_counter = 0;
    for (auto _ : state) {
        auto r = skl::abix::utils::inc_acq_rel(&g_shared_counter);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_IncShared)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

static void BM_Atomic_PerThread_Inc(abix::test::bench::State &state) {
    static uint32_t g_slots[64] = {};
    int tid = state.thread_index() % 64;
    for (auto _ : state) {
        auto r = skl::abix::utils::inc_relaxed(&g_slots[tid]);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_PerThread_Inc)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

struct alignas(128) PaddedCounter {
    uint32_t value;
};

static void BM_FalseSharing_Adjacent(abix::test::bench::State &state) {
    static uint32_t g_adjacent[64] = {};
    int tid = state.thread_index() % 64;
    for (auto _ : state) {
        skl::abix::utils::inc_relaxed(&g_adjacent[tid]);
    }
}
BENCHMARK(BM_FalseSharing_Adjacent)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

static void BM_FalseSharing_Padded(abix::test::bench::State &state) {
    static PaddedCounter g_padded[64] = {};
    int tid = state.thread_index() % 64;
    for (auto _ : state) {
        skl::abix::utils::inc_relaxed(&g_padded[tid].value);
    }
}
BENCHMARK(BM_FalseSharing_Padded)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

ABIX_BENCH_SUITE(atomic)
