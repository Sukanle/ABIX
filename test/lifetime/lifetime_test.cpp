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
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <thread>
#include <utility>

#include "SKL/ABIX/Lifetime/None.h"
#include "SKL/ABIX/Lifetime/Rcu.h"
#include "SKL/ABIX/Lifetime/RefCount.h"
#include "SKL/ABIX/Lifetime/RwLock.h"

namespace {

using skl::abix::lifetime::Outcome;

struct Probe {
    int id = 0;
};

std::atomic<int> g_live{0};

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

TEST_CASE("lifetime::RcuSlot keeps the old object alive for its readers", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::RcuSlot<Probe> slot(reclaim_probe);

    CHECK(slot.acquire().outcome() == Outcome::not_loaded);
    CHECK(slot.publish(make_probe(1)) == Outcome::ok);
    CHECK(g_live.load() == 1);

    {
        auto handle = slot.acquire();
        REQUIRE(handle);
        CHECK(handle->id == 1);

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
        CHECK_FALSE(finished.load());
        CHECK(g_live.load() == 2);

        handle.reset();
        writer.join();
        CHECK(finished.load());
    }

    CHECK(g_live.load() == 1);
    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
    CHECK(slot.unload() == Outcome::not_loaded);
}

TEST_CASE("lifetime::RwLockSlot blocks the writer behind an active reader", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::RwLockSlot<Probe> slot(reclaim_probe);
    CHECK(slot.publish(make_probe(1)) == Outcome::ok);

    {
        auto handle = slot.acquire();
        REQUIRE(handle);
        CHECK(handle->id == 1);

        std::atomic<bool> started{false};
        std::atomic<bool> finished{false};
        std::thread writer([&] {
            started.store(true, std::memory_order_release);
            slot.publish(make_probe(2));
            finished.store(true, std::memory_order_release);
        });
        wait_for(started);
        std::this_thread::sleep_for(std::chrono::milliseconds(25));

        CHECK_FALSE(finished.load());
        CHECK(g_live.load() == 2);

        handle.reset();
        writer.join();
        CHECK(finished.load());
    }

    CHECK(g_live.load() == 1);
    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
}

TEST_CASE("lifetime::RefCountSlot refuses a reload while a call is active", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
    CHECK(slot.publish(make_probe(1)) == Outcome::ok);

    {
        auto handle = slot.acquire();
        REQUIRE(handle);
        CHECK(handle->id == 1);
        CHECK(slot.active_calls() == 1U);

        Probe *rejected = make_probe(2);
        CHECK(slot.publish(rejected) == Outcome::busy);
        reclaim_probe(rejected);
        CHECK(g_live.load() == 1);
        CHECK(slot.unload() == Outcome::busy);

        handle.reset();
        CHECK(slot.active_calls() == 0U);
    }

    CHECK(slot.publish(make_probe(2)) == Outcome::ok);
    CHECK(g_live.load() == 1);
    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
}

TEST_CASE("lifetime::RefCountSlot observes an active call on another thread", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
    CHECK(slot.publish(make_probe(1)) == Outcome::ok);

    std::atomic<bool> held{false};
    std::atomic<bool> release{false};
    std::thread reader([&] {
        auto handle = slot.acquire();
        if (handle) held.store(true, std::memory_order_release);
        wait_for(release);
    });
    wait_for(held);

    Probe *rejected = make_probe(2);
    CHECK(slot.publish(rejected) == Outcome::busy);
    reclaim_probe(rejected);

    release.store(true, std::memory_order_release);
    reader.join();
    CHECK(slot.publish(make_probe(2)) == Outcome::ok);
    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
}

TEST_CASE("lifetime::UnsafeSlot reclaims immediately and is explicitly unsafe", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::UnsafeSlot<Probe> slot(reclaim_probe);
    CHECK(slot.publish(make_probe(1)) == Outcome::ok);

    auto handle = slot.acquire();
    REQUIRE(handle);
    CHECK(handle->id == 1);

    CHECK(slot.publish(make_probe(2)) == Outcome::ok);
    // The old object is gone even though the handle still exists; the handle is
    // dangling by contract. Do not dereference it.
    CHECK(g_live.load() == 1);
    handle.reset();

    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
    CHECK(slot.unload() == Outcome::not_loaded);
}

TEST_CASE("lifetime handles are movable", "[lifetime]") {
    g_live.store(0);
    skl::abix::lifetime::RefCountSlot<Probe> slot(reclaim_probe);
    CHECK(slot.publish(make_probe(7)) == Outcome::ok);

    auto first = slot.acquire();
    REQUIRE(first);
    auto second = std::move(first);
    CHECK_FALSE(first);
    REQUIRE(second);
    CHECK(second->id == 7);
    CHECK(slot.active_calls() == 1U);

    second.reset();
    CHECK(slot.active_calls() == 0U);
    CHECK(slot.unload() == Outcome::ok);
    CHECK(g_live.load() == 0);
}
