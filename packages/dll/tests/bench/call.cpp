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

export module skl.abix.test.dll_tests_bench_call;

import std.compat;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import skl.abix.runtime;
import skl.abix.rcu;
import skl.abix.dll;
import abix.test.support;
import abix.test.bench;

using abix::test::bench::require_plugin;

#include "mtest_compat.hpp"
#include "bench_common.hpp"

static int add_direct(int a, int b) { return a + b; }

static int medium_workload(int a, int b) {
    int r = a + b;
    r = (r * 7) ^ (r << 3);
    r = (r * 13) + (r >> 2);
    r = r ^ (r << 5);
    r = (r * 31) - (r >> 1);
    r = r ^ (r << 7);
    r = (r * 17) + (r >> 3);
    r = r ^ (r << 11);
    r = (r * 23) - (r >> 1);
    r = r ^ (r << 13);
    r = (r * 29) + (r >> 5);
    return r;
}

static void BM_DirectCall(abix::test::bench::State &state) {
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = add_direct(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_DirectCall);

static void BM_FunctionPointerCall(abix::test::bench::State &state) {
    int (*fn)(int, int) = add_direct;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_FunctionPointerCall);

static void BM_StdFunctionCall(abix::test::bench::State &state) {
    std::function<int(int, int)> fn = add_direct;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_StdFunctionCall);

static void BM_MediumFunction_Direct(abix::test::bench::State &state) {
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = medium_workload(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_MediumFunction_Direct);

static void BM_MediumFunction_FnPtr(abix::test::bench::State &state) {
    int (*fn)(int, int) = medium_workload;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_MediumFunction_FnPtr);

ABIX_NOINLINE static int add_direct_ni(int a, int b) { return a + b; }
ABIX_NOINLINE static int medium_workload_ni(int a, int b) {
    int r = a + b;
    r = (r * 7) ^ (r << 3);
    r = (r * 13) + (r >> 2);
    r = r ^ (r << 5);
    r = (r * 31) - (r >> 1);
    r = r ^ (r << 7);
    r = (r * 17) + (r >> 3);
    r = r ^ (r << 11);
    r = (r * 23) - (r >> 1);
    r = r ^ (r << 13);
    r = (r * 29) + (r >> 5);
    return r;
}

static std::function<int(int, int)> g_std_fn_ni = add_direct_ni;

static void BM_DirectCall_NoInline(abix::test::bench::State &state) {
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = add_direct_ni(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_DirectCall_NoInline);

static void BM_FunctionPointerCall_NoInline(abix::test::bench::State &state) {
    int (*fn)(int, int) = add_direct_ni;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_FunctionPointerCall_NoInline);

static void BM_StdFunctionCall_NoInline(abix::test::bench::State &state) {
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = g_std_fn_ni(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_StdFunctionCall_NoInline);

static void BM_MediumFunction_Direct_NoInline(abix::test::bench::State &state) {
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = medium_workload_ni(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_MediumFunction_Direct_NoInline);

static void BM_MediumFunction_FnPtr_NoInline(abix::test::bench::State &state) {
    int (*fn)(int, int) = medium_workload_ni;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_MediumFunction_FnPtr_NoInline);

static skl::abix::dll::Object *g_math_lib = nullptr;
static skl::abix::dll::Object *g_hotcache_lib = nullptr;
static skl::abix::dll::Function<int(int, int)> g_add;
static skl::abix::dll::Function<int(int)> g_e_0000;
static skl::abix::dll::BoundFunction<int(int, int)> g_add_bound;

// Loads the plugins the call benchmarks need. Returns false (after marking the
// benchmark skipped) when a module is unavailable — the resolved Functions
// would otherwise point into a module that was never mapped.
static bool setup_call_bench(abix::test::bench::State &state) {
    if (!g_math_lib) {
        g_math_lib = new skl::abix::dll::Object();
        if (!require_plugin(state, *g_math_lib, "math_dll")) return false;
        g_add = skl::abix::dll::Function<int(int, int)>(*g_math_lib, "add");
        g_add_bound = g_add.bind();
    }
    if (!g_hotcache_lib) {
        g_hotcache_lib = new skl::abix::dll::Object();
        if (!require_plugin(state, *g_hotcache_lib, "hotcache_dll")) return false;
        g_e_0000 = skl::abix::dll::Function<int(int)>(*g_hotcache_lib, "e_0000");
    }
    return true;
}

static void BM_ABIX_Call(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = *g_add.call(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_Call);

// Bound path: bind() performed the name/hash/signature validation once. The
// call still enters the RCU section and checks that the image is current, but
// it never repeats strcmp. Compare directly with BM_ABIX_Call above.
static void BM_ABIX_BoundCall(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    if (!g_add_bound.valid()) {
        state.SkipWithError("bound add adapter is not available");
        return;
    }
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = *g_add_bound.call(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_BoundCall);

static void BM_ABIX_BoundCall_Guarded(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    if (!g_add_bound.valid()) {
        state.SkipWithError("bound add adapter is not available");
        return;
    }
    const auto batch = state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int64_t sink = 0;
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(dom);
        for (int64_t i = 0; i < batch; ++i)
            sink += *g_add_bound.call(guard, 1, 2);
    }
    abix::test::bench::DoNotOptimize(sink);
    state.SetItemsProcessed(state.iterations() * batch);
}
BENCHMARK(BM_ABIX_BoundCall_Guarded)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

// --- Guarded-call probe: amortising the read-side bracket -------------------
//
// A future `Function::call(LockGuard&, ...)` would skip the per-call enter/exit
// and let the caller hold one section across a batch. The API does not exist
// yet, so these benchmarks use the raw adapter and an outer LockGuard to
// measure the floor that such an API can reach: bracket / batch + raw call.
// They are deliberately not a replacement for BM_ABIX_Call, which still does the
// per-call image/entry validation.
static void BM_ABIX_Call_Batch(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    const auto batch = state.range(0);
    auto fn = g_add.raw().fn;
    if (fn == nullptr) {
        state.SkipWithError("add adapter is not available");
        return;
    }
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int a = 1, b = 2;
    int64_t sink = 0;
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(dom);
        for (int64_t i = 0; i < batch; ++i)
            sink += fn(a, b);
    }
    abix::test::bench::DoNotOptimize(sink);
    state.SetItemsProcessed(state.iterations() * batch);
}
BENCHMARK(BM_ABIX_Call_Batch)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

// Same image, four different entries: a batch that alternates adapters instead
// of hitting one hot entry. The pointers are resolved once, outside the loop.
static void BM_ABIX_Call_BatchSameImage(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    const auto batch = state.range(0);
    using IntFn = int (*)(int);
    const IntFn fns[4] = {
        g_e_0000.raw().fn,
        skl::abix::dll::Function<int(int)>(*g_hotcache_lib, "e_0001").raw().fn,
        skl::abix::dll::Function<int(int)>(*g_hotcache_lib, "e_0002").raw().fn,
        skl::abix::dll::Function<int(int)>(*g_hotcache_lib, "e_0003").raw().fn,
    };
    for (const auto fn : fns) {
        if (fn == nullptr) {
            state.SkipWithError("hotcache adapter is not available");
            return;
        }
    }
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int64_t sink = 0;
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(dom);
        for (int64_t i = 0; i < batch; ++i)
            sink += fns[i & 3](1);
    }
    abix::test::bench::DoNotOptimize(sink);
    state.SetItemsProcessed(state.iterations() * batch);
}
BENCHMARK(BM_ABIX_Call_BatchSameImage)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

// Two modules: math_dll's add and hotcache_dll's e_0000. This is the case a
// single-function microbenchmark overstates, because the adapters and the
// module images are different cache lines.
static void BM_ABIX_Call_BatchCrossImage(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    const auto batch = state.range(0);
    using AddFn = int (*)(int, int);
    using ElemFn = int (*)(int);
    const AddFn add = g_add.raw().fn;
    const ElemFn elem = g_e_0000.raw().fn;
    if (add == nullptr || elem == nullptr) {
        state.SkipWithError("cross-image adapters are not available");
        return;
    }
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int64_t sink = 0;
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(dom);
        for (int64_t i = 0; i < batch; ++i)
            sink += (i & 1) ? add(1, 2) : elem(1);
    }
    abix::test::bench::DoNotOptimize(sink);
    state.SetItemsProcessed(state.iterations() * batch);
}
BENCHMARK(BM_ABIX_Call_BatchCrossImage)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

// The real guarded path, including the image/entry validation that the raw
// probes above omit. The guard is hoisted; the batch is the only thing that
// changes between rows.
static void BM_ABIX_Call_Guarded(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    const auto batch = state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int64_t sink = 0;
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(dom);
        for (int64_t i = 0; i < batch; ++i)
            sink += *g_add.call(guard, 1, 2);
    }
    abix::test::bench::DoNotOptimize(sink);
    state.SetItemsProcessed(state.iterations() * batch);
}
BENCHMARK(BM_ABIX_Call_Guarded)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

static void BM_ABIX_TinyFunction(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    int a = 1, b = 2;
    for (auto _ : state) {
        int r = *g_add.call(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_TinyFunction);

static void BM_ABIX_SmallFunction(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    int v = 42;
    for (auto _ : state) {
        int r = *g_e_0000.call(v);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_SmallFunction);

static void BM_ABIX_Call_Raw(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    int a = 1, b = 2;
    auto fn = g_add.raw().fn;
    for (auto _ : state) {
        int r = fn(a, b);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_Call_Raw);

// --- Decomposition of the per-call cost in Function::call() ------------------
//
// `Function::call()` (SKL/ABIX/DLL/Function.h) does, per call: a state load, an
// RCU enter/exit bracket, a bounds check, a hash+sig verification, a strcmp of
// the entry name, then an indirect call. These two benchmarks isolate the parts
// so the ~6 ns delta against BM_ABIX_Call_Raw can be attributed instead of
// guessed:
//   BM_ABIX_HandleRcuBracket — enter() + indirect call + exit() (no validation)
//   BM_Strcmp_ShortName      — one strcmp of a short symbol name
static void BM_ABIX_HandleRcuBracket(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    // Resolve the raw pointer once: raw() itself takes a writer lock, which is
    // not part of what call() does on the fast path.
    auto fn = g_add.raw().fn;
    auto &dom = skl::abix::rcu::DomainProxy::process();
    int a = 1, b = 2;
    for (auto _ : state) {
        dom.enter();
        int r = fn(a, b);
        dom.exit();
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_HandleRcuBracket);

// The name buffer is filled at run time so the comparison cannot be folded.
static char g_strcmp_name[16];

static void BM_Strcmp_ShortName(abix::test::bench::State &state) {
    strcpy(g_strcmp_name, "add");
    const char *entry_name = "add";
    for (auto _ : state) {
        int r = strcmp(entry_name, g_strcmp_name);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Strcmp_ShortName);

// --- Prototype: what a "verified snapshot" call fast path can reach ----------
//
// `Function::call()` re-validates (hash + sig + strcmp) on every call so a
// swapped table is detected immediately. This benchmark models the proposed
// alternative: cache (table, index, raw fn) and decide validity with a single
// acquire load of a generation stamp, falling back to the full check only when
// the stamp moves. It uses public API only, so it measures the achievable floor
// before any production code is touched: the stamp check itself costs about
// 0.1 ns over the bare bracket, so the fast path has real headroom.
//
// The fallback branch is never taken here (the stamp stays 0), which is what a
// steady-state call loop looks like.
static std::atomic<uint32_t> g_table_generation{0};

static void BM_ABIX_Call_Stamped(abix::test::bench::State &state) {
    if (!setup_call_bench(state)) return;
    auto &dom = skl::abix::rcu::DomainProxy::process();
    const auto *table = g_math_lib->get_table();
    const auto index = g_add.index();
    auto fn = g_add.raw().fn;
    int a = 1, b = 2;
    for (auto _ : state) {
        const uint32_t stamp = g_table_generation.load(std::memory_order_acquire);
        // The branch depends on `stamp`, so the load cannot be elided.
        if (stamp != 0 || table == nullptr || index >= table->count)
            continue;   // cold fallback: the full hash/sig/strcmp re-check runs here
        dom.enter();
        int r = fn(a, b);
        dom.exit();
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_ABIX_Call_Stamped);

// Model: isolate the cost of reaching the Domain through
// `skl::abix::rcu::DomainProxy::process()` on every call (as call() does) versus holding a
// reference. Identical loop bodies otherwise, so the delta is exactly what
// caching a Domain* in the handle could save.
static void BM_Domain_EnterExit_Hoisted(abix::test::bench::State &state) {
    auto &dom = skl::abix::rcu::DomainProxy::process();
    for (auto _ : state) {
        dom.enter();
        dom.exit();
    }
}
BENCHMARK(BM_Domain_EnterExit_Hoisted);

static void BM_Domain_EnterExit_Instance(abix::test::bench::State &state) {
    for (auto _ : state) {
        skl::abix::rcu::DomainProxy::process().enter();
        skl::abix::rcu::DomainProxy::process().exit();
    }
}
BENCHMARK(BM_Domain_EnterExit_Instance);

// Model: the portable bracket. `rcu::LockGuard` under ABIX_PORTABLE_DOMAIN
// routes through this table, so the delta against the inline variants above is
// the C ABI indirection plus the library-side enter/exit. The benchmark is
// present in both builds; it always calls the table directly.
static void BM_Domain_EnterExit_Api(abix::test::bench::State &state) {
    const abix_domain_api *api = ::abix_runtime_domain_api();
    abix_domain *handle = ::abix_runtime_domain_handle(::abix_runtime_process());
    if (api == nullptr || handle == nullptr) {
        state.SkipWithError("abix_domain_api unavailable");
        return;
    }
    for (auto _ : state) {
        api->enter(handle);
        api->exit(handle);
    }
}
BENCHMARK(BM_Domain_EnterExit_Api);

// Model: one full guard construction/destruction without a call in between.
// The difference between the two builds is the guard's own bracket cost.
// Reference result on Linux x86-64 (GCC 16.2.1): inline 4.73 ns, C table
// 5.49 ns; with ABIX_PORTABLE_DOMAIN the whole BM_ABIX_Call path moves from
// 5.11 ns to 9.05 ns. That is why the table is opt-in, not the default.
static void BM_LockGuard(abix::test::bench::State &state) {
    auto &domain = skl::abix::rcu::DomainProxy::process();
    for (auto _ : state) {
        skl::abix::rcu::LockGuard guard(domain);
        abix::test::bench::DoNotOptimize(guard.valid());
    }
}
BENCHMARK(BM_LockGuard);

ABIX_BENCH_SUITE(call)
