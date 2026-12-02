#include <benchmark/benchmark.h>

#include <stdlib.h>

#include <vector>

#include "SKL/ABIX/ABIX.h"
#include "SKL/ABIX/Util/Mem.h"

// The default process-wide allocator, measured against the platform allocator.
//
// A host-installed table cannot be benchmarked from this executable:
// abix_allocator_set() is set-once and process-wide, so installing one here
// would silently change every other family in bench_all. Custom-table numbers
// belong in a standalone probe (the bench_rcu_probe pattern), not in the shared
// benchmark process.
//
// The interesting comparison is not malloc vs ABIX (the default table *is*
// malloc), but how much the extra call, the alignment handling and the
// temporary/persistent split cost on top of it, and how the typed create/destroy
// helpers compare with the raw pair.

static void BM_Malloc_Free(benchmark::State &state) {
    for (auto _ : state) {
        void *p = ::malloc(64);
        benchmark::DoNotOptimize(p);
        ::free(p);
    }
}
BENCHMARK(BM_Malloc_Free);

static void BM_Allocator_AllocFree(benchmark::State &state) {
    for (auto _ : state) {
        void *p = skl::abix::mem::alloc(64);
        benchmark::DoNotOptimize(p);
        skl::abix::mem::dealloc(p);
    }
}
BENCHMARK(BM_Allocator_AllocFree);

static void BM_Allocator_AllocFreeTemporary(benchmark::State &state) {
    for (auto _ : state) {
        void *p = skl::abix::mem::alloc_temporary(64);
        benchmark::DoNotOptimize(p);
        skl::abix::mem::dealloc_temporary(p);
    }
}
BENCHMARK(BM_Allocator_AllocFreeTemporary);

static void BM_Allocator_Aligned64(benchmark::State &state) {
    for (auto _ : state) {
        void *p = skl::abix::mem::alloc_aligned(64, 64);
        benchmark::DoNotOptimize(p);
        skl::abix::mem::dealloc_aligned(p);
    }
}
BENCHMARK(BM_Allocator_Aligned64);

// The typed pair the runtime uses for its own control blocks: allocation plus
// placement new plus the destructor, not just the raw allocator.
struct alignas(16) BenchPayload {
    uint64_t a = 0;
    uint64_t b = 0;
};

static void BM_Mem_CreateDestroy(benchmark::State &state) {
    for (auto _ : state) {
        auto *p = skl::abix::mem::create<BenchPayload>();
        benchmark::DoNotOptimize(p);
        skl::abix::mem::destroy(p);
    }
}
BENCHMARK(BM_Mem_CreateDestroy);

static void BM_Mem_CreateDestroyTemporary(benchmark::State &state) {
    for (auto _ : state) {
        auto *p = skl::abix::mem::create_temporary<BenchPayload>();
        benchmark::DoNotOptimize(p);
        skl::abix::mem::destroy_temporary(p);
    }
}
BENCHMARK(BM_Mem_CreateDestroyTemporary);

// A live set rather than one object at a time: shows how the allocator behaves
// as the working set grows, which is the shape the RCU and index paths create.
static void BM_Allocator_Batch(benchmark::State &state) {
    const size_t count = static_cast<size_t>(state.range(0));
    std::vector<void *> live(count);
    for (auto _ : state) {
        for (void *&p : live)
            p = skl::abix::mem::alloc(64);
        for (void *p : live)
            skl::abix::mem::dealloc(p);
    }
}
BENCHMARK(BM_Allocator_Batch)->Arg(16)->Arg(256);
