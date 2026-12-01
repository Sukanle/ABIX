#include <benchmark/benchmark.h>

#include <memory>

#include "SKL/ABIX/ABIX.h"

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

void BM_RefCount_abix_ref(benchmark::State &state) {
    static Payload payload;
    static skl::abix::dll::RefPtr<Payload> base(&payload, nullptr);
    for (auto _ : state) {
        skl::abix::dll::RefPtr<Payload> copy(base);
        benchmark::DoNotOptimize(copy.get());
    }
}

void BM_RefCount_abix_shared(benchmark::State &state) {
    static Payload payload;
    static skl::abix::dll::SharedPtr<Payload> base(&payload, nullptr);
    for (auto _ : state) {
        skl::abix::dll::SharedPtr<Payload> copy(base);
        benchmark::DoNotOptimize(copy.get());
    }
}

void BM_RefCount_std_shared(benchmark::State &state) {
    static std::shared_ptr<Payload> base = std::make_shared<Payload>();
    for (auto _ : state) {
        std::shared_ptr<Payload> copy(base);
        benchmark::DoNotOptimize(copy.get());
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
