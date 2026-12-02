#include <benchmark/benchmark.h>

#include <string>

#include "SKL/ABIX/ABIX.h"

namespace {

// Longer than libstdc++'s 15-byte small-string buffer, so both sides allocate.
constexpr const char *kName = "module::some_long_function_name_for_benchmark";

// OwnedText is the allocator-backed text kept by Function/Object handles;
// std::string is the baseline. The reuse rows are the interesting ones:
// OwnedText::assign releases and reallocates by contract, while std::string
// keeps its capacity, so the gap is what routing handle text through the
// process-wide allocator costs on a rename/rebind loop.

void BM_Text_owned_assign(benchmark::State &state) {
    for (auto _ : state) {
        skl::abix::OwnedText text;
        text.assign(kName);
        benchmark::DoNotOptimize(text.c_str());
    }
}

void BM_Text_std_assign(benchmark::State &state) {
    for (auto _ : state) {
        std::string text(kName);
        benchmark::DoNotOptimize(text.c_str());
    }
}

void BM_Text_owned_assign_reuse(benchmark::State &state) {
    skl::abix::OwnedText text;
    for (auto _ : state) {
        text.assign(kName);
        benchmark::DoNotOptimize(text.c_str());
    }
}

void BM_Text_std_assign_reuse(benchmark::State &state) {
    std::string text;
    for (auto _ : state) {
        text.assign(kName);
        benchmark::DoNotOptimize(text.c_str());
    }
}

}   // namespace

BENCHMARK(BM_Text_owned_assign)->Name("BM_Text/owned_assign");
BENCHMARK(BM_Text_std_assign)->Name("BM_Text/std_assign");
BENCHMARK(BM_Text_owned_assign_reuse)->Name("BM_Text/owned_assign_reuse");
BENCHMARK(BM_Text_std_assign_reuse)->Name("BM_Text/std_assign_reuse");
