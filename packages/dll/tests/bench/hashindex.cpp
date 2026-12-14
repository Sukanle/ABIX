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

export module skl.abix.test.dll_tests_bench_hashindex;

import std.compat;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import abix.test.bench;
import skl.abix.conf;
import skl.abix.runtime;
import skl.abix.dll;

#include "mtest_compat.hpp"
namespace {

using skl::abix::runtime::Entry;
using skl::abix::runtime::HashIndex;
using skl::abix::runtime::index_t;
using skl::abix::runtime::LookupResult;
using skl::abix::runtime::name_hash;
using skl::abix::runtime::name_hash_t;
using skl::abix::runtime::Table;

// `HashIndex` is built once per load/reload and then read on every resolve. The
// lookup rows keep one warm index and pre-formatted names, so the number is the
// probe itself and not the name formatting; the rebuild row exercises the
// one-parked-buffer pool, whose window starts at 4096 slots.
//
// The standalone `hashindex_build` probe stays the place for build-strategy
// experiments (`--pattern`, `--reclaim`, pool on/off). This file is the
// regression baseline inside `bench_all`: hit, miss and steady-state rebuild.

constexpr skl::abix::runtime::sig_t kSig = skl::abix::dll::FnSigV<int(int)>;

struct Fixture {
    std::vector<std::string> names;
    std::vector<Entry> entries;
    Table table{};

    explicit Fixture(uint32_t count)
        : names(count)
        , entries(count) {
        for (uint32_t i = 0; i < count; ++i) {
            names[i] = "sym_" + std::to_string(i);
            entries[i] = {names[i].c_str(), kSig, 0, 0XDEADBEEF, name_hash(names[i].c_str()), 0};
        }
        table = {count, skl::abix::TABLE_MAGIC, skl::abix::TABLE_FORMAT_VERSION, 0, entries.data()};
    }
    Fixture(const Fixture &) = delete;
    Fixture &operator=(const Fixture &) = delete;
};

struct Query {
    const char *name;
    name_hash_t hash;
};

// A fixed-size query set, owned by a QuerySet so the `const char*` stored in
// Query stays valid: the strings are sized once, then never reallocated.
struct QuerySet {
    std::vector<std::string> owned;
    std::vector<Query> queries;
};

QuerySet make_queries(const Fixture &fixture, bool hit) {
    constexpr size_t kQueries = 64;
    QuerySet set;
    set.owned.resize(kQueries);
    const size_t step = fixture.names.size() > kQueries ? fixture.names.size() / kQueries : 1;
    for (size_t i = 0; i < kQueries; ++i) {
        set.owned[i] = hit ? fixture.names[i * step] : "missing_" + std::to_string(i);
    }
    set.queries.resize(kQueries);
    for (size_t i = 0; i < kQueries; ++i) {
        const char *name = set.owned[i].c_str();
        set.queries[i] = {name, name_hash(name)};
    }
    return set;
}

void run_lookup(abix::test::bench::State &state, bool hit) {
    Fixture fixture(static_cast<uint32_t>(state.range(0)));
    HashIndex index;
    index.build(fixture.table);
    QuerySet queries = make_queries(fixture, hit);

    // Checked outside the timed loop: a hit row must resolve every query and a
    // miss row must reject every one, otherwise the number is meaningless.
    uint32_t resolved = 0;
    for (const Query &q : queries.queries) {
        index_t probe = 0;
        if (skl::abix::runtime::find_hash(fixture.table, index, q.name, q.hash, kSig, 0, probe) == LookupResult::OK)
            ++resolved;
    }
    state.counters["resolved_pct"] = 100.0 * (double)resolved / (double)queries.queries.size();

    index_t found = 0;
    size_t next = 0;
    for (auto _ : state) {
        const Query &q = queries.queries[next];
        if (++next == queries.queries.size()) next = 0;
        LookupResult result = skl::abix::runtime::find_hash(fixture.table, index, q.name, q.hash, kSig, 0, found);
        abix::test::bench::DoNotOptimize(result);
    }
    abix::test::bench::DoNotOptimize(found);
    index.destroy();
}

void BM_HashIndex_LookupHit(abix::test::bench::State &state) { run_lookup(state, /*hit=*/true); }
BENCHMARK(BM_HashIndex_LookupHit)->Arg(64)->Arg(1'024)->Arg(16'384);

void BM_HashIndex_LookupMiss(abix::test::bench::State &state) { run_lookup(state, /*hit=*/false); }
BENCHMARK(BM_HashIndex_LookupMiss)->Arg(64)->Arg(1'024)->Arg(16'384);

// A rebuilt index must not leak its previous buffer; in steady state the pool
// returns the same one for 4K+ entries, so what is left is the mandatory zeroing
// pass plus the probe-insert pass.
void BM_HashIndex_Rebuild(abix::test::bench::State &state) {
    Fixture fixture(static_cast<uint32_t>(state.range(0)));
    HashIndex index;
    index.build(fixture.table);
    for (auto _ : state) {
        index.build(fixture.table);
        abix::test::bench::DoNotOptimize(index.slots);
    }
    index.destroy();
}
BENCHMARK(BM_HashIndex_Rebuild)->Arg(1'024)->Arg(4'096)->Arg(16'384);

}   // namespace

ABIX_BENCH_SUITE(hashindex)
