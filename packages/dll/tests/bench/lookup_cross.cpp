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

export module skl.abix.test.dll_tests_bench_lookup_cross;

import std.compat;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import abix.test.bench;
import skl.abix.conf;
import skl.abix.runtime;
import skl.abix.dll;

using abix::test::bench::format_into;

#include "mtest_compat.hpp"

// ============================================================
// BM_ABIX_LookupCross — crossover benchmark for lookup strategies
//
// Compares 2 lookup strategies across table sizes and access
// patterns to find the optimal strategy per table size.
//
// Strategies:
//   Linear       — full-table linear scan (baseline)
//   HashIndex    — hash table (name_hash → index) + linear verify
//
// Access patterns:
//   uniform      — random index, uniform distribution
//   zipf_1.5     — zipfian (α=1.5), simulates real-world hot spots
//
// Table sizes:
//   16, 32, 64, 128, 256, 512, 1K, 4K, 16K
//
// Expected output:
//   A crossover table showing which strategy is fastest per
//   (table_size, access_pattern) combination.
// ============================================================



// A named namespace keeps internal helpers distinct if this file is ever
// compiled into a unity target again.
namespace bench_abix_lookup_cross {

// ============================================================
// Access pattern generators
// ============================================================

// Uniform random — every entry equally likely
static std::vector<uint32_t> gen_uniform_queries(uint32_t table_size, uint32_t count) {
    std::vector<uint32_t> q(count);
    std::mt19937 rng(42);
    std::uniform_int_distribution<uint32_t> dist(0, table_size - 1);
    for (uint32_t i = 0; i < count; ++i)
        q[i] = dist(rng);
    return q;
}

// Zipfian — hot entries dominate (α = 1.5)
static std::vector<uint32_t> gen_zipf_queries(uint32_t table_size, uint32_t count, double alpha = 1.5) {
    std::vector<uint32_t> q(count);
    std::mt19937 rng(42);

    std::vector<double> weights(table_size);
    double sum = 0.0;
    for (uint32_t i = 0; i < table_size; ++i) {
        weights[i] = 1.0 / std::pow(static_cast<double>(i + 1), alpha);
        sum += weights[i];
    }
    for (uint32_t i = 0; i < table_size; ++i)
        weights[i] /= sum;

    std::discrete_distribution<uint32_t> dist(weights.begin(), weights.end());
    for (uint32_t i = 0; i < count; ++i)
        q[i] = dist(rng);
    return q;
}

// ============================================================
// Test fixture — builds a table of given size
// ============================================================

struct LookupFixture {
    std::vector<skl::abix::runtime::Entry> entries;
    skl::abix::runtime::Table table;
    std::vector<std::string> names;   // owns name strings

    explicit LookupFixture(uint32_t count) {
        entries.reserve(count);
        names.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            char buf[16];
            format_into(buf, "sym_{:04}", i);
            names.emplace_back(buf);
            entries.push_back({names.back().c_str(), skl::abix::dll::FnSigV<int(int)>, 0, 0XDEADBEEF,
                skl::abix::runtime::name_hash(names.back().c_str()), 0});
        }

        table = {count, skl::abix::TABLE_MAGIC, skl::abix::TABLE_FORMAT_VERSION, 0, entries.data()};
    }

    LookupFixture(const LookupFixture &) = delete;
    LookupFixture &operator=(const LookupFixture &) = delete;
};

// ============================================================
// Benchmark functions
// ============================================================

enum class Strategy : uint8_t {
    LINEAR,
    HASHINDEX
};

static const char *strategy_name(Strategy s) {
    switch (s) {
        case Strategy::LINEAR:    return "linear";
        case Strategy::HASHINDEX: return "hash_index";
    }
    return "???";
}

// ============================================================
// Uniform random access
// ============================================================

static void run_uniform_bench(abix::test::bench::State &state, Strategy strategy, uint32_t table_size) {
    LookupFixture fix(table_size);
    skl::abix::runtime::HashIndex hash_idx;
    if (strategy == Strategy::HASHINDEX) hash_idx.build(fix.table);

    auto queries = gen_uniform_queries(table_size, 10'000);
    uint32_t qi = 0;

    const auto sig = skl::abix::dll::FnSigV<int(int)>;

    for (auto _ : state) {
        const char *name = fix.names[queries[qi]].c_str();
        auto nh = skl::abix::runtime::name_hash(name);
        qi = (qi + 1) % static_cast<uint32_t>(queries.size());

        const skl::abix::runtime::Entry *found = nullptr;
        switch (strategy) {
            case Strategy::LINEAR: found = skl::abix::runtime::lookup_linear(fix.table, name, nh, sig); break;
            case Strategy::HASHINDEX:
                found = skl::abix::runtime::lookup_hash(fix.table, hash_idx, name, nh, sig);
                break;
        }
        abix::test::bench::DoNotOptimize(found);
    }

    state.SetItemsProcessed(state.iterations());
}

// ============================================================
// Zipfian access (hot-spot heavy)
// ============================================================

static void run_zipf_bench(abix::test::bench::State &state, Strategy strategy, uint32_t table_size) {
    LookupFixture fix(table_size);
    skl::abix::runtime::HashIndex hash_idx;
    if (strategy == Strategy::HASHINDEX) hash_idx.build(fix.table);

    auto queries = gen_zipf_queries(table_size, 10'000);
    uint32_t qi = 0;

    const auto sig = skl::abix::dll::FnSigV<int(int)>;

    for (auto _ : state) {
        const char *name = fix.names[queries[qi]].c_str();
        auto nh = skl::abix::runtime::name_hash(name);
        qi = (qi + 1) % static_cast<uint32_t>(queries.size());

        const skl::abix::runtime::Entry *found = nullptr;
        switch (strategy) {
            case Strategy::LINEAR: found = skl::abix::runtime::lookup_linear(fix.table, name, nh, sig); break;
            case Strategy::HASHINDEX:
                found = skl::abix::runtime::lookup_hash(fix.table, hash_idx, name, nh, sig);
                break;
        }
        abix::test::bench::DoNotOptimize(found);
    }

    state.SetItemsProcessed(state.iterations());
}

// ============================================================
// Register all combinations
// ============================================================

static constexpr int kTableSizes[] = {16, 32, 64, 128, 256, 512, 1'024, 4'096, 16'384};
static constexpr const char *kSizeLabels[] = {"16", "32", "64", "128", "256", "512", "1K", "4K", "16K"};

class ABIXLookupCrossRegisterer {
public:
    ABIXLookupCrossRegisterer() {
        for (int st = 0; st <= 1; ++st) {
            Strategy s = static_cast<Strategy>(st);
            for (int si = 0; si < 9; ++si) {
                // Uniform
                {
                    std::string name =
                        std::string("BM_ABIX_LookupCross/uniform/") + strategy_name(s) + "/" + kSizeLabels[si];
                    abix::test::bench::RegisterBenchmark(
                        name.c_str(), [s, size = kTableSizes[si]](
                                          abix::test::bench::State &st2) { run_uniform_bench(st2, s, uint32_t(size)); })
                        ->Threads(1)
                        ->Unit(abix::test::bench::kNanosecond);
                }
                // Zipf
                {
                    std::string name =
                        std::string("BM_ABIX_LookupCross/zipf/") + strategy_name(s) + "/" + kSizeLabels[si];
                    abix::test::bench::RegisterBenchmark(
                        name.c_str(), [s, size = kTableSizes[si]](
                                          abix::test::bench::State &st2) { run_zipf_bench(st2, s, uint32_t(size)); })
                        ->Threads(1)
                        ->Unit(abix::test::bench::kNanosecond);
                }
            }
        }
    }
};

static ABIXLookupCrossRegisterer g_registerer;

}   // namespace bench_abix_lookup_cross

ABIX_BENCH_SUITE(lookup_cross)
