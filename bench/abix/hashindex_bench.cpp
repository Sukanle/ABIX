#include <benchmark/benchmark.h>

#include <stdint.h>

#include <string>
#include <vector>

#include "SKL/ABIX/ABIX.h"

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
            entries[i] = {names[i].c_str(), kSig, 0, 0xDEADBEEF, name_hash(names[i].c_str()), 0};
        }
        table = {count, SKL_ABIX_TABLE_MAGIC, SKL_ABIX_TABLE_FORMAT_VERSION, 0, entries.data()};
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

void run_lookup(benchmark::State &state, bool hit) {
    Fixture fixture(static_cast<uint32_t>(state.range(0)));
    HashIndex index;
    index.build(fixture.table);
    QuerySet queries = make_queries(fixture, hit);

    // Checked outside the timed loop: a hit row must resolve every query and a
    // miss row must reject every one, otherwise the number is meaningless.
    uint32_t resolved = 0;
    for (const Query &q : queries.queries) {
        index_t probe = 0;
        if (skl::abix::runtime::find_hash(fixture.table, index, q.name, q.hash, kSig, 0, probe) == LookupResult::ok)
            ++resolved;
    }
    state.counters["resolved_pct"] = 100.0 * (double)resolved / (double)queries.queries.size();

    index_t found = 0;
    size_t next = 0;
    for (auto _ : state) {
        const Query &q = queries.queries[next];
        if (++next == queries.queries.size()) next = 0;
        LookupResult result = skl::abix::runtime::find_hash(fixture.table, index, q.name, q.hash, kSig, 0, found);
        benchmark::DoNotOptimize(result);
    }
    benchmark::DoNotOptimize(found);
    index.destroy();
}

void BM_HashIndex_LookupHit(benchmark::State &state) { run_lookup(state, /*hit=*/true); }
BENCHMARK(BM_HashIndex_LookupHit)->Arg(64)->Arg(1'024)->Arg(16'384);

void BM_HashIndex_LookupMiss(benchmark::State &state) { run_lookup(state, /*hit=*/false); }
BENCHMARK(BM_HashIndex_LookupMiss)->Arg(64)->Arg(1'024)->Arg(16'384);

// A rebuilt index must not leak its previous buffer; in steady state the pool
// returns the same one for 4K+ entries, so what is left is the mandatory zeroing
// pass plus the probe-insert pass.
void BM_HashIndex_Rebuild(benchmark::State &state) {
    Fixture fixture(static_cast<uint32_t>(state.range(0)));
    HashIndex index;
    index.build(fixture.table);
    for (auto _ : state) {
        index.build(fixture.table);
        benchmark::DoNotOptimize(index.slots);
    }
    index.destroy();
}
BENCHMARK(BM_HashIndex_Rebuild)->Arg(1'024)->Arg(4'096)->Arg(16'384);

}   // namespace
