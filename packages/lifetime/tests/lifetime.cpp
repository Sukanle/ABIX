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
#include <chrono>
#include <thread>
#include <utility>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.lifetime_tests_lifetime;

import skl.abix.lifetime;
import std.compat;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

using skl::abix::lifetime::Outcome;

struct Probe {
    int id = 0;
};

::std::atomic<int> g_live{0};

Probe *make_probe(int id) {
    ++g_live;
    return new Probe{id};
}

void reclaim_probe(void *object) noexcept {
    --g_live;
    delete static_cast<Probe *>(object);
}

void wait_for(const std::atomic<bool> &flag) {
    while (!flag.load(std::memory_order_acquire))
        std::this_thread::yield();
}

}   // namespace

UTest case_1062{"lifetime::RcuSlot keeps the old object alive for its readers", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::RcuSlot<Probe> slot(reclaim_probe);

                    expect(static_cast<bool>(slot.acquire().outcome() == Outcome::NOT_LOADED));
                    expect(static_cast<bool>(slot.publish(make_probe(1)) == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 1));

                    {
                        auto handle = slot.acquire();
                        expect(fatal(static_cast<bool>(handle)));
                        expect(static_cast<bool>(handle->id == 1));

                        std::atomic<bool> started{false};
                        std::atomic<bool> finished{false};
                        std::thread writer([&] {
                            started.store(true, std::memory_order_release);
                            slot.publish(make_probe(2));
                            finished.store(true, std::memory_order_release);
                        });
                        wait_for(started);
                        std::this_thread::sleep_for(std::chrono::milliseconds(25));

                        // The writer may swap, but the grace period cannot complete while this
                        // thread still holds a reader section.
                        expect(static_cast<bool>(!(finished.load())));
                        expect(static_cast<bool>(g_live.load() == 2));

                        handle.reset();
                        writer.join();
                        expect(static_cast<bool>(finished.load()));
                    }

                    expect(static_cast<bool>(g_live.load() == 1));
                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                    expect(static_cast<bool>(slot.unload() == Outcome::NOT_LOADED));
                }};

UTest case_2315{"lifetime::RwLockSlot blocks the writer behind an active reader", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::RwLockSlot<Probe> slot(reclaim_probe);
                    expect(static_cast<bool>(slot.publish(make_probe(1)) == Outcome::OK));

                    {
                        auto handle = slot.acquire();
                        expect(fatal(static_cast<bool>(handle)));
                        expect(static_cast<bool>(handle->id == 1));

                        std::atomic<bool> started{false};
                        std::atomic<bool> finished{false};
                        std::thread writer([&] {
                            started.store(true, std::memory_order_release);
                            slot.publish(make_probe(2));
                            finished.store(true, std::memory_order_release);
                        });
                        wait_for(started);
                        std::this_thread::sleep_for(std::chrono::milliseconds(25));

                        expect(static_cast<bool>(!(finished.load())));
                        expect(static_cast<bool>(g_live.load() == 2));

                        handle.reset();
                        writer.join();
                        expect(static_cast<bool>(finished.load()));
                    }

                    expect(static_cast<bool>(g_live.load() == 1));
                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                }};

UTest case_3304{"lifetime::RefCountSlot refuses a reload while a call is active", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
                    expect(static_cast<bool>(slot.publish(make_probe(1)) == Outcome::OK));

                    {
                        auto handle = slot.acquire();
                        expect(fatal(static_cast<bool>(handle)));
                        expect(static_cast<bool>(handle->id == 1));
                        expect(static_cast<bool>(slot.active_calls() == 1U));

                        Probe *rejected = make_probe(2);
                        expect(static_cast<bool>(slot.publish(rejected) == Outcome::BUSY));
                        reclaim_probe(rejected);
                        expect(static_cast<bool>(g_live.load() == 1));
                        expect(static_cast<bool>(slot.unload() == Outcome::BUSY));

                        handle.reset();
                        expect(static_cast<bool>(slot.active_calls() == 0U));
                    }

                    expect(static_cast<bool>(slot.publish(make_probe(2)) == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 1));
                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                }};

UTest case_4130{"lifetime::RefCountSlot observes an active call on another thread", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
                    expect(static_cast<bool>(slot.publish(make_probe(1)) == Outcome::OK));

                    std::atomic<bool> held{false};
                    std::atomic<bool> release{false};
                    std::thread reader([&] {
                        auto handle = slot.acquire();
                        if (handle) held.store(true, std::memory_order_release);
                        wait_for(release);
                    });
                    wait_for(held);

                    Probe *rejected = make_probe(2);
                    expect(static_cast<bool>(slot.publish(rejected) == Outcome::BUSY));
                    reclaim_probe(rejected);

                    release.store(true, std::memory_order_release);
                    reader.join();
                    expect(static_cast<bool>(slot.publish(make_probe(2)) == Outcome::OK));
                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                }};

UTest case_4948{"lifetime::UnsafeSlot reclaims immediately and is explicitly unsafe", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::UnsafeSlot<Probe> slot(reclaim_probe);
                    expect(static_cast<bool>(slot.publish(make_probe(1)) == Outcome::OK));

                    auto handle = slot.acquire();
                    expect(fatal(static_cast<bool>(handle)));
                    expect(static_cast<bool>(handle->id == 1));

                    expect(static_cast<bool>(slot.publish(make_probe(2)) == Outcome::OK));
                    // The old object is gone even though the handle still exists; the handle is
                    // dangling by contract. Do not dereference it.
                    expect(static_cast<bool>(g_live.load() == 1));
                    handle.reset();

                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                    expect(static_cast<bool>(slot.unload() == Outcome::NOT_LOADED));
                }};

UTest case_5633{"lifetime handles are movable", tag{"[lifetime]"}, [] {
                    g_live.store(0);
                    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
                    expect(static_cast<bool>(slot.publish(make_probe(7)) == Outcome::OK));

                    auto first = slot.acquire();
                    expect(fatal(static_cast<bool>(first)));
                    auto second = std::move(first);
                    expect(static_cast<bool>(!(first)));
                    expect(fatal(static_cast<bool>(second)));
                    expect(static_cast<bool>(second->id == 7));
                    expect(static_cast<bool>(slot.active_calls() == 1U));

                    second.reset();
                    expect(static_cast<bool>(slot.active_calls() == 0U));
                    expect(static_cast<bool>(slot.unload() == Outcome::OK));
                    expect(static_cast<bool>(g_live.load() == 0));
                }};
