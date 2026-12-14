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
#include <atomic>
#include <thread>
#include <vector>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.rcu_tests_enter_race;

import skl.abix.rcu;
import std.compat;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

// RT-02 regression: a reader must not publish an epoch the writer has already
// advanced past. The test-only enter hook makes the window deterministic; the
// second case is the corresponding writer/reader stress test (run it under
// -DSANITIZER=tsan or asan as well).

namespace {

struct AdvanceGate {
    std::atomic<bool> in_hook{false};
    std::atomic<bool> advanced{false};
};

void advance_during_enter(uint64_t /*observed_epoch*/, void *context) {
    auto *gate = static_cast<AdvanceGate *>(context);
    gate->in_hook.store(true, std::memory_order_release);
    while (!gate->advanced.load(std::memory_order_acquire))
        std::this_thread::yield();
}

struct Probe {
    std::atomic<bool> live{true};
};

void reclaim_probe(void *p) noexcept {
    auto *probe = static_cast<Probe *>(p);
    probe->live.store(false, std::memory_order_release);
    delete probe;
}

}   // namespace

UTest case_1019{"RT-02.enter republishes after a writer advances mid-handshake", tag{"[rcu][enter][race]"}, [] {
                    using skl::abix::rcu::Domain;
                    auto &dom = skl::abix::rcu::DomainProxy::process();

                    // Leave any section a previous case may have left this thread in.
                    dom.exit();

                    AdvanceGate gate;
                    dom.set_enter_hook_for_test(&advance_during_enter, &gate);

                    std::thread writer([&dom, &gate] {
                        while (!gate.in_hook.load(std::memory_order_acquire))
                            std::this_thread::yield();
                        // The reader has read the old epoch but has not published it yet. The
                        // writer's grace period can complete here; the reader must notice the
                        // advance and publish the new epoch instead of using the old one.
                        dom.synchronize_eager();
                        gate.advanced.store(true, std::memory_order_release);
                    });

                    dom.enter();
                    const uint64_t published = dom.thread_epoch();
                    const uint64_t current = dom.global_epoch();
                    dom.set_enter_hook_for_test(nullptr, nullptr);
                    dom.exit();
                    writer.join();

                    // Before RT-02 the reader returned with the pre-advance epoch here.
                    expect(static_cast<bool>(published == current));

                    // The sanctioned way to take a protected pointer is inside the guard; this
                    // only checks the API shape (the pointer is unchanged while the guard is
                    // alive).
                    int object = 7;
                    int *slot = &object;
                    skl::abix::rcu::LockGuard guard(dom);
                    expect(static_cast<bool>(guard.load(slot) == &object));
                }};

UTest case_2454{
    "RT-02.readers never observe a reclaimed object across advances", tag{"[rcu][enter][race][stress]"}, [] {
        using skl::abix::rcu::Domain;
        auto &dom = skl::abix::rcu::DomainProxy::process();

        std::atomic<Probe *> slot{new Probe};
        std::atomic<bool> running{true};
        std::atomic<uint64_t> reads{0};
        // Catch2 assertions are not safe to call from several worker threads at
        // once. Record the outcome here and assert on the main thread after join;
        // a real stale-epoch failure still fails the test, but without tripping
        // Catch2's output-redirect assertion first.
        std::atomic<bool> observed_null{false};
        std::atomic<bool> observed_dead{false};
        // Every reader announces its first completed section, so the writer cannot
        // start retiring (and then clear `running`) before the threads have been
        // scheduled. Without this handshake a slow thread start leaves `reads` at
        // zero and turns a scheduler artifact into a false failure.
        std::atomic<int> warmed_up{0};

        std::vector<std::thread> readers;
        for (int i = 0; i < 4; ++i) {
            readers.emplace_back([&] {
                bool announced = false;
                while (running.load(std::memory_order_acquire)) {
                    dom.enter();
                    Probe *observed = slot.load(std::memory_order_acquire);
                    // RCU guarantees that an object visible at the start of this
                    // section is not reclaimed before exit. A stale enter() epoch
                    // can violate that, so ASAN/TSAN flags the delete below. This
                    // is also the exit-ordering check: the last access is before
                    // exit(), so an exit store that became visible too early would
                    // let the writer reclaim the object under this reader.
                    if (observed == nullptr) {
                        observed_null.store(true, std::memory_order_relaxed);
                    } else if (!observed->live.load(std::memory_order_acquire)) {
                        observed_dead.store(true, std::memory_order_relaxed);
                    }
                    reads.fetch_add(1, std::memory_order_relaxed);
                    dom.exit();
                    if (!announced) {
                        announced = true;
                        warmed_up.fetch_add(1, std::memory_order_release);
                    }
                }
            });
        }

        while (warmed_up.load(std::memory_order_acquire) < 4)
            std::this_thread::yield();

        for (int i = 0; i < 400; ++i) {
            Probe *next = new Probe;
            Probe *previous = slot.exchange(next, std::memory_order_acq_rel);
            dom.retire(previous, reclaim_probe);
            dom.synchronize_eager();
        }

        running.store(false, std::memory_order_release);
        for (auto &reader : readers)
            reader.join();

        dom.synchronize_eager();
        delete slot.exchange(nullptr, std::memory_order_acq_rel);
        expect(static_cast<bool>(!(observed_null.load(std::memory_order_relaxed))));
        expect(static_cast<bool>(!(observed_dead.load(std::memory_order_relaxed))));
        expect(static_cast<bool>(reads.load() > 0));
    }};
