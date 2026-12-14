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

export module skl.abix.test.dll_tests_bench_stress;

import std.compat;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import skl.abix.utils;
import skl.abix.rcu;
import skl.abix.dll;
import abix.test.support;
import abix.test.bench;

using abix::test::bench::format_into;

#include "mtest_compat.hpp"
#include "bench_common.hpp"

inline void busy_wait_ns(uint64_t ns) {
    auto start = std::chrono::high_resolution_clock::now();
    while (true) {
        auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::high_resolution_clock::now() - start)
                .count();
        if ((uint64_t)elapsed >= ns) break;
    }
}

struct alignas(64) LatencyStats {
    uint64_t count = 0;
    uint64_t total_ns = 0;
    uint64_t min_ns = UINT64_MAX;
    uint64_t max_ns = 0;
    uint64_t buckets[32] = {};

    void record(uint64_t ns) {
        count++;
        total_ns += ns;
        if (ns < min_ns) min_ns = ns;
        if (ns > max_ns) max_ns = ns;
        int b = 0;
        if (ns > 0) {
            // unsigned long idx;
            // _BitScanReverse64(&idx, ns);
            b = 63 - __builtin_clzll(ns);
        }
        if (b >= 32) b = 31;
        buckets[b]++;
    }

    uint64_t percentile(double p) const {
        if (count == 0) return 0;
        uint64_t target = (uint64_t)((double)count * p);
        if (target >= count) target = count - 1;
        uint64_t cum = 0;
        for (int i = 0; i < 32; ++i) {
            cum += buckets[i];
            if (cum > target) return 1ULL << i;
        }
        return max_ns;
    }

    uint64_t avg_ns() const { return count ? total_ns / count : 0; }
};

static void report_latency(abix::test::bench::State &state, const LatencyStats &s, const char *prefix) {
    char buf[128];
    format_into(buf, "{}_avg", prefix);
    state.counters[buf] = (double)s.avg_ns();
    format_into(buf, "{}_p50", prefix);
    state.counters[buf] = (double)s.percentile(0.50);
    format_into(buf, "{}_p95", prefix);
    state.counters[buf] = (double)s.percentile(0.95);
    format_into(buf, "{}_p99", prefix);
    state.counters[buf] = (double)s.percentile(0.99);
    format_into(buf, "{}_max", prefix);
    state.counters[buf] = (double)s.max_ns;
    format_into(buf, "{}_ops", prefix);
    state.counters[buf] = (double)s.count;
}

static LatencyStats merge_latency(const std::vector<LatencyStats> &parts) {
    LatencyStats total;
    for (const auto &s : parts) {
        total.count += s.count;
        total.total_ns += s.total_ns;
        if (s.min_ns < total.min_ns) total.min_ns = s.min_ns;
        if (s.max_ns > total.max_ns) total.max_ns = s.max_ns;
        for (int b = 0; b < 32; ++b)
            total.buckets[b] += s.buckets[b];
    }
    return total;
}

// Readers that spin in a tight enter/exit loop. This is the worst case for a
// writer: a reader the scheduler preempts between `enter()` and `exit()` keeps
// the grace period open until it is scheduled again. `synchronize()` has no upper
// bound on that wait, so on a loaded host the unbounded writer benchmark below can
// look like a hang. `BM_EBR_WriterScalabilityBounded` measures the same shape with
// a deadline and a timeout counter instead.
static std::vector<std::thread> start_reader_storm(
    skl::abix::rcu::Domain &dom, std::atomic<bool> &running, int readers) {
    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(readers));
    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&dom, &running]() {
            while (running.load(std::memory_order_acquire)) {
                dom.enter();
                dom.exit();
            }
        });
    }
    return workers;
}

static void stop_reader_storm(std::atomic<bool> &running, std::vector<std::thread> &workers) {
    running.store(false, std::memory_order_release);
    for (auto &w : workers)
        w.join();
}

static void BM_EBR_ReaderScalability(abix::test::bench::State &state) {
    auto &dom = skl::abix::rcu::DomainProxy::process();
    uint64_t ops = 0;
    for (auto _ : state) {
        dom.enter();
        dom.exit();
        ++ops;
    }
    state.counters["reader_ops"] = (double)ops;
}
BENCHMARK(BM_EBR_ReaderScalability)
    ->Threads(1)
    ->Threads(2)
    ->Threads(4)
    ->Threads(8)
    ->Threads(16)
    ->Threads(20)
    ->Threads(32);

// Slot management instead of the steady-state read path: every call claims a
// fixed reader slot under the writer lock and gives it back. This is the cost a
// thread pays on its first enter and on exit, and the contention a burst of new
// threads creates; BM_EBR_ReaderScalability covers the cached path after that.
static void BM_EBR_ReaderSlotClaimRelease(abix::test::bench::State &state) {
    auto &dom = skl::abix::rcu::DomainProxy::process();
    for (auto _ : state) {
        auto *slot = dom.acquire_reader();
        abix::test::bench::DoNotOptimize(slot);
        dom.release_reader(slot);
    }
}
BENCHMARK(BM_EBR_ReaderSlotClaimRelease)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

// A thread's whole read-side lifetime: create, first enter (which claims a slot
// under the writer lock), exit, join. Reader slots are fixed and reused, so this
// path must stay flat as the process churns through threads; it also shows how
// much a burst of new readers contends on the claim lock.
static void BM_EBR_ThreadChurn(abix::test::bench::State &state) {
    auto &dom = skl::abix::rcu::DomainProxy::process();
    const int threads = (int)state.range(0);
    for (auto _ : state) {
        std::vector<std::thread> workers;
        workers.reserve(static_cast<size_t>(threads));
        for (int i = 0; i < threads; ++i) {
            workers.emplace_back([&dom]() {
                dom.enter();
                dom.exit();
            });
        }
        for (auto &w : workers)
            w.join();
    }
}
BENCHMARK(BM_EBR_ThreadChurn)->Arg(1)->Arg(4)->Arg(16);

static void BM_EBR_WriterScalability(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    auto workers = start_reader_storm(dom, running, readers);

    for (auto _ : state) {
        dom.synchronize();
    }

    stop_reader_storm(running, workers);
}
BENCHMARK(BM_EBR_WriterScalability)
    ->Args({0, 1})
    ->Args({1, 1})
    ->Args({4, 1})
    ->Args({8, 1})
    ->Args({16, 1})
    ->Args({0, 2})
    ->Args({4, 2})
    ->Args({8, 2})
    ->Args({16, 2})
    ->Args({0, 4})
    ->Args({4, 4})
    ->Args({8, 4})
    ->Args({16, 4});

// Bounded counterpart to BM_EBR_WriterScalability: every iteration asks for one
// real grace period, capped at 1 ms, instead of taking `synchronize()`'s 1-in-8
// batch gate. Two consequences, both intended:
//
//   * the reported iteration time is the advancement latency itself, not an
//     eighth of it;
//   * a preempted reader can no longer stretch the run indefinitely - the wait
//     turns into a counted timeout, so the benchmark always makes progress.
//
// A high `timeout_pct` means the host is oversubscribed (readers competing with
// the writer for CPUs), not that the domain deadlocked.
static void BM_EBR_WriterScalabilityBounded(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    auto workers = start_reader_storm(dom, running, readers);

    uint64_t proven = 0;
    uint64_t timed_out = 0;
    for (auto _ : state) {
        if (dom.synchronize_until(skl::abix::rcu::Deadline::after_ms(1)))
            ++proven;
        else
            ++timed_out;
    }

    stop_reader_storm(running, workers);

    const uint64_t total = proven + timed_out;
    state.counters["grace_proven"] = (double)proven;
    state.counters["grace_timeouts"] = (double)timed_out;
    state.counters["timeout_pct"] = total == 0 ? 0.0 : 100.0 * (double)timed_out / (double)total;
}
BENCHMARK(BM_EBR_WriterScalabilityBounded)->Arg(0)->Arg(1)->Arg(4)->Arg(8)->Arg(16)->Arg(32);

static void BM_EBR_ReadWriteRatio(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    const int writers = (int)state.range(1);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    std::atomic<bool> start{false};
    std::atomic<uint64_t> ready{0};

    std::vector<LatencyStats> r_stats(readers);
    std::vector<LatencyStats> w_stats(writers);
    std::vector<std::thread> workers;

    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&, i]() {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {}
            auto t0 = std::chrono::high_resolution_clock::now();
            while (running.load(std::memory_order_acquire)) {
                auto t1 = std::chrono::high_resolution_clock::now();
                dom.enter();
                dom.exit();
                auto t2 = std::chrono::high_resolution_clock::now();
                r_stats[i].record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
            }
            abix::test::bench::DoNotOptimize(t0);
        });
    }

    for (int i = 0; i < writers; ++i) {
        workers.emplace_back([&, i]() {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {}
            while (running.load(std::memory_order_acquire)) {
                auto t1 = std::chrono::high_resolution_clock::now();
                dom.synchronize();
                auto t2 = std::chrono::high_resolution_clock::now();
                w_stats[i].record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
            }
        });
    }

    while (ready.load(std::memory_order_acquire) < (uint64_t)(readers + writers)) {}
    start.store(true, std::memory_order_release);

    for (auto _ : state) {
        dom.enter();
        dom.exit();
    }

    running.store(false, std::memory_order_release);
    for (auto &w : workers)
        w.join();

    LatencyStats r_total, w_total;
    for (auto &s : r_stats) {
        r_total.count += s.count;
        r_total.total_ns += s.total_ns;
        if (s.min_ns < r_total.min_ns) r_total.min_ns = s.min_ns;
        if (s.max_ns > r_total.max_ns) r_total.max_ns = s.max_ns;
        for (int b = 0; b < 32; ++b)
            r_total.buckets[b] += s.buckets[b];
    }
    for (auto &s : w_stats) {
        w_total.count += s.count;
        w_total.total_ns += s.total_ns;
        if (s.min_ns < w_total.min_ns) w_total.min_ns = s.min_ns;
        if (s.max_ns > w_total.max_ns) w_total.max_ns = s.max_ns;
        for (int b = 0; b < 32; ++b)
            w_total.buckets[b] += s.buckets[b];
    }

    report_latency(state, r_total, "reader");
    report_latency(state, w_total, "writer");
}
BENCHMARK(BM_EBR_ReadWriteRatio)
    ->Args({1, 1})
    ->Args({4, 1})
    ->Args({8, 1})
    ->Args({16, 1})
    ->Args({32, 1})
    ->Args({4, 2})
    ->Args({8, 2})
    ->Args({16, 2})
    ->Args({4, 4})
    ->Args({8, 4})
    ->Args({16, 4});

static void BM_EBR_GracePeriod(abix::test::bench::State &state) {
    const uint64_t reader_ns = (uint64_t)state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    std::atomic<bool> reader_inside{false};
    std::atomic<uint64_t> sync_latency_ns{0};
    std::atomic<uint64_t> sync_count{0};

    std::thread reader([&]() {
        while (running.load(std::memory_order_acquire)) {
            dom.enter();
            reader_inside.store(true, std::memory_order_release);
            busy_wait_ns(reader_ns);
            reader_inside.store(false, std::memory_order_release);
            dom.exit();
        }
    });

    while (!reader_inside.load(std::memory_order_acquire)) {}

    for (auto _ : state) {
        auto t1 = std::chrono::high_resolution_clock::now();
        dom.synchronize();
        auto t2 = std::chrono::high_resolution_clock::now();
        sync_latency_ns.fetch_add(
            (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count(), std::memory_order_relaxed);
        sync_count.fetch_add(1, std::memory_order_relaxed);
    }

    running.store(false, std::memory_order_release);
    reader.join();

    uint64_t count = sync_count.load();
    state.counters["sync_avg_ns"] = count ? (double)sync_latency_ns.load() / (double)count : 0.0;
    state.counters["reader_dur_ns"] = (double)reader_ns;
}
BENCHMARK(BM_EBR_GracePeriod)->Arg(10)->Arg(100)->Arg(1'000)->Arg(10'000)->Arg(100'000)->Arg(1'000'000);

// Guarded-call probe: what a caller-visible batch does to the writer.
//
// A batch of calls under one LockGuard amortises the reader bracket, but it also
// widens the window in which a grace period cannot be proven. This measures both
// sides: the readers record how long each guard is held, and the writer records
// synchronize_eager() latency. Eager skips the 1-in-8 batch gate, so every
// iteration asks for a real grace period. Args: readers, calls per guard, extra
// hold in ns. The hold>0 rows are a deliberate worst case, not a recommended
// pattern.
ABIX_NOINLINE static int guard_call_probe(int a, int b) { return a + b; }

static void BM_ABIX_GuardWriterLatency(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    const int64_t batch = state.range(1);
    const uint64_t hold_ns = (uint64_t)state.range(2);
    auto &dom = skl::abix::rcu::DomainProxy::process();

    std::atomic<bool> running{true};
    std::atomic<bool> start{false};
    std::atomic<uint64_t> ready{0};
    std::vector<LatencyStats> reader_stats(static_cast<size_t>(readers));
    std::vector<std::thread> workers;
    auto fn = &guard_call_probe;

    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&, i]() {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {}
            int64_t sink = 0;
            while (running.load(std::memory_order_acquire)) {
                auto t1 = std::chrono::high_resolution_clock::now();
                {
                    skl::abix::rcu::LockGuard guard(dom);
                    for (int64_t k = 0; k < batch; ++k)
                        sink += fn(1, 2);
                    if (hold_ns != 0) busy_wait_ns(hold_ns);
                }
                auto t2 = std::chrono::high_resolution_clock::now();
                reader_stats[i].record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
            }
            abix::test::bench::DoNotOptimize(sink);
        });
    }

    while (ready.load(std::memory_order_acquire) < (uint64_t)readers) {}
    start.store(true, std::memory_order_release);

    LatencyStats writer_stats;
    for (auto _ : state) {
        auto t1 = std::chrono::high_resolution_clock::now();
        dom.synchronize_eager();
        auto t2 = std::chrono::high_resolution_clock::now();
        writer_stats.record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
    }

    running.store(false, std::memory_order_release);
    for (auto &w : workers)
        w.join();

    report_latency(state, merge_latency(reader_stats), "reader");
    report_latency(state, writer_stats, "writer");
    state.counters["readers"] = (double)readers;
    state.counters["calls_per_guard"] = (double)batch;
    state.counters["hold_ns"] = (double)hold_ns;
}
BENCHMARK(BM_ABIX_GuardWriterLatency)
    ->Args({1, 1, 0})
    ->Args({4, 1, 0})
    ->Args({4, 16, 0})
    ->Args({4, 256, 0})
    ->Args({4, 1, 1'000})
    ->Args({4, 1, 10'000});

static void BM_EBR_ReclaimBatch(abix::test::bench::State &state) {
    const int batch = (int)state.range(0);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    for (auto _ : state) {
        for (int i = 0; i < batch; ++i)
            dom.retire(nullptr, [](void *) noexcept {});
        auto t1 = std::chrono::high_resolution_clock::now();
        dom.synchronize();
        auto t2 = std::chrono::high_resolution_clock::now();
        uint64_t ns = (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count();
        state.counters["ns_per_object"] = (double)ns / (double)batch;
    }
}
BENCHMARK(BM_EBR_ReclaimBatch)->Arg(1)->Arg(10)->Arg(100)->Arg(1'000)->Arg(10'000);

static void BM_EBR_MixedWorkload(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    const int writer_interval = (int)state.range(1);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    std::atomic<bool> start{false};
    std::atomic<uint64_t> ready{0};

    int payload = 42;
    void *ptr = &payload;

    std::vector<LatencyStats> r_stats(readers);
    LatencyStats w_stats;
    std::vector<std::thread> workers;

    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&, i]() {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {}
            while (running.load(std::memory_order_acquire)) {
                auto t1 = std::chrono::high_resolution_clock::now();
                dom.enter();
                void *p = skl::abix::utils::load_acquire(&ptr);
                abix::test::bench::DoNotOptimize(p);
                dom.exit();
                auto t2 = std::chrono::high_resolution_clock::now();
                r_stats[i].record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
            }
        });
    }

    while (ready.load(std::memory_order_acquire) < (uint64_t)readers) {}
    start.store(true, std::memory_order_release);

    uint64_t iter = 0;
    for (auto _ : state) {
        dom.enter();
        dom.exit();
        if (++iter % (uint64_t)writer_interval == 0) {
            auto t1 = std::chrono::high_resolution_clock::now();
            dom.synchronize();
            auto t2 = std::chrono::high_resolution_clock::now();
            w_stats.record((uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count());
        }
    }

    running.store(false, std::memory_order_release);
    for (auto &w : workers)
        w.join();

    LatencyStats r_total;
    for (auto &s : r_stats) {
        r_total.count += s.count;
        r_total.total_ns += s.total_ns;
        if (s.min_ns < r_total.min_ns) r_total.min_ns = s.min_ns;
        if (s.max_ns > r_total.max_ns) r_total.max_ns = s.max_ns;
        for (int b = 0; b < 32; ++b)
            r_total.buckets[b] += s.buckets[b];
    }

    report_latency(state, r_total, "reader");
    report_latency(state, w_stats, "writer");
}
BENCHMARK(BM_EBR_MixedWorkload)
    ->Args({1, 100})
    ->Args({4, 100})
    ->Args({8, 100})
    ->Args({16, 100})
    ->Args({4, 10})
    ->Args({8, 10})
    ->Args({16, 10});

static void BM_EBR_ReadWriteOps(abix::test::bench::State &state) {
    const int readers = (int)state.range(0);
    const int writers = (int)state.range(1);
    auto &dom = skl::abix::rcu::DomainProxy::process();
    std::atomic<bool> running{true};
    std::atomic<uint64_t> reader_ops{0};
    std::atomic<uint64_t> writer_ops{0};
    std::vector<std::thread> workers;

    for (int i = 0; i < readers; ++i) {
        workers.emplace_back([&]() {
            while (running.load(std::memory_order_acquire)) {
                dom.enter();
                dom.exit();
                reader_ops.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    for (int i = 0; i < writers; ++i) {
        workers.emplace_back([&]() {
            while (running.load(std::memory_order_acquire)) {
                dom.synchronize();
                writer_ops.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto _ : state) {
        dom.enter();
        dom.exit();
    }

    running.store(false, std::memory_order_release);
    for (auto &w : workers)
        w.join();
    state.counters["reader_ops"] = (double)reader_ops.load();
    state.counters["writer_ops"] = (double)writer_ops.load();
}
BENCHMARK(BM_EBR_ReadWriteOps)
    ->Args({1, 1})
    ->Args({4, 1})
    ->Args({8, 1})
    ->Args({16, 1})
    ->Args({32, 1})
    ->Args({4, 2})
    ->Args({8, 2})
    ->Args({16, 2})
    ->Args({4, 4})
    ->Args({8, 4})
    ->Args({16, 4});

static void BM_Atomic_Inc_Contention(abix::test::bench::State &state) {
    static uint32_t v = 0;
    for (auto _ : state) {
        skl::abix::utils::inc_relaxed(&v);
    }
}
BENCHMARK(BM_Atomic_Inc_Contention)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

static void BM_Atomic_Load_Contention(abix::test::bench::State &state) {
    static uint32_t v = 42;
    for (auto _ : state) {
        auto r = skl::abix::utils::load_acquire(&v);
        abix::test::bench::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Atomic_Load_Contention)->Threads(1)->Threads(2)->Threads(4)->Threads(8)->Threads(16);

ABIX_BENCH_SUITE(stress)
