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

import std.compat;

import skl.abix.dll;
import skl.abix.conf;
import skl.abix.utils;
import skl.abix.error;
import skl.abix.rcu;
import skl.abix.runtime;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;
using mcpplibs::mtest::operator""_test;

using abix::test::cold_name;
using abix::test::dll_path;
using abix::test::hot_name;

using skl::abix::HASH_POOL_MIN_SLOTS;
using skl::abix::HASH_THRESHOLD;

using skl::abix::Status;
using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::dll::ReclaimOutcome;
using skl::abix::rcu::Domain;
using skl::abix::rcu::LockGuard;
using skl::abix::utils::LogLevel;
using skl::abix::utils::LogRecord;

using skl::abix::runtime::next_pow2;
using skl::abix::utils::set_log_level;
using skl::abix::utils::set_log_record_sink;

UTest case_1{"9.hot_reload", tag{"[reload][prompt9]"}, [] {
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("reload_dll_a").c_str()))));

                 auto v = Function<int()>(lib, "get_version");
                 expect(fatal(static_cast<bool>(v.valid())));
                 uint64_t id = v.handle_id();
                 expect(fatal(static_cast<bool>(*v.call() == 1)));

                 expect(fatal(static_cast<bool>(lib.reload(dll_path("reload_dll_b").c_str()))));
                 expect(fatal(static_cast<bool>(lib.is_loaded())));

                 expect(fatal(static_cast<bool>(v.handle_id() == id)));
                 expect(fatal(static_cast<bool>(*v.call() == 2)));
             }};

UTest case_902{"24.zombie_lifecycle", tag{"[zombie][prompt24]"}, [] {
                   Object lib;
                   auto dllpath = dll_path("math_dll");

                   expect(fatal(static_cast<bool>(lib.load(dllpath.c_str()))));
                   expect(fatal(static_cast<bool>(lib.is_loaded())));

                   const auto *t = lib.enter_read();
                   expect(fatal(static_cast<bool>(t != nullptr)));
                   lib.exit_read();

                   Status unloaded = lib.unload();
                   expect(fatal(static_cast<bool>(unloaded)));
                   expect(fatal(static_cast<bool>(!lib.is_loaded())));

                   expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                   expect(fatal(static_cast<bool>(lib.is_loaded())));

                   std::atomic<bool> reader_active{false};
                   std::atomic<bool> reader_done{false};
                   std::thread reader([&]() {
                       const auto *t2 = lib.enter_read();
                       expect(fatal(static_cast<bool>(t2 != nullptr)));
                       reader_active.store(true);
                       std::this_thread::sleep_for(std::chrono::milliseconds(200));
                       lib.exit_read();
                       reader_done.store(true);
                   });

                   while (!reader_active.load()) {
                       std::this_thread::sleep_for(std::chrono::milliseconds(1));
                   }

                   lib.force_unload();
                   expect(fatal(static_cast<bool>(!lib.is_loaded())));
                   reader.join();
                   expect(fatal(static_cast<bool>(reader_done.load())));

                   expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                   expect(fatal(static_cast<bool>(lib.is_loaded())));
                   const auto *t3 = lib.enter_read();
                   expect(fatal(static_cast<bool>(t3 != nullptr)));
                   lib.exit_read();
               }};

UTest case_2566{"26.rcu_unload_paths", tag{"[rcu][prompt26]"}, [] {
                    "26a.normal_unload_no_readers"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                        const auto *t = lib.enter_read();
                        expect(fatal(static_cast<bool>(t != nullptr)));
                        lib.exit_read();
                        expect(fatal(static_cast<bool>(lib.unload())));
                        expect(fatal(static_cast<bool>(!lib.is_loaded())));
                    };

                    "26b.force_unload"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                        lib.force_unload();
                        expect(fatal(static_cast<bool>(!lib.is_loaded())));
                    };

                    "26c.reload_after_unload"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                        expect(fatal(static_cast<bool>(lib.reload(dll_path("math_dll").c_str()))));
                        expect(fatal(static_cast<bool>(lib.is_loaded())));
                        auto add = Function<int(int, int)>(lib, "add");
                        expect(fatal(static_cast<bool>(add.valid())));
                        expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));
                    };
                }};

UTest case_3806{"27.logging_in_dll_operations", tag{"[log][integration][prompt27]"}, [] {
                    static int log_events = 0;
                    auto sink = [](const LogRecord *) { ++log_events; };
                    set_log_level(LogLevel::DEBUG);
                    set_log_record_sink(sink);
                    log_events = 0;

                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(log_events > 0)));
                    int load_events = log_events;

                    {
                        auto add = Function<int(int, int)>(lib, "add");
                        expect(fatal(static_cast<bool>(add.valid())));
                        expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));
                    }

                    expect(fatal(static_cast<bool>(lib.unload())));
                    expect(fatal(static_cast<bool>(log_events > load_events)));

                    set_log_record_sink(nullptr);
                    set_log_level(LogLevel::WARN);
                }};

UTest case_4724{"28.load_call_unload_roundtrip", tag{"[integration][prompt28]"}, [] {
                    static int log_events = 0;
                    auto sink = [](const LogRecord *) { ++log_events; };
                    set_log_level(LogLevel::DEBUG);
                    set_log_record_sink(sink);
                    log_events = 0;

                    Object lib;

                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));

                    {
                        auto add = Function<int(int, int)>(lib, "add");
                        expect(fatal(static_cast<bool>(add.valid())));
                        expect(fatal(static_cast<bool>(*add.call(3, 4) == 7)));
                        expect(fatal(static_cast<bool>(*add.call(10, -2) == 8)));

                        auto mul = Function<double(double, double)>(lib, "multiply");
                        expect(fatal(static_cast<bool>(mul.valid())));
                        expect(fatal(static_cast<bool>(*mul.call(2.5, 4.0) == 10.0)));
                    }

                    expect(fatal(static_cast<bool>(lib.unload())));
                    expect(fatal(static_cast<bool>(!lib.is_loaded())));
                    expect(fatal(static_cast<bool>(log_events > 0)));

                    set_log_record_sink(nullptr);
                    set_log_level(LogLevel::WARN);
                }};

UTest case_5765{"29.force_unload_while_reader_held", tag{"[rcu][prompt29]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));

                    std::atomic<bool> reader_active{false};
                    std::atomic<bool> reader_done{false};
                    std::thread reader([&]() {
                        const auto *t = lib.enter_read();
                        expect(fatal(static_cast<bool>(t != nullptr)));
                        reader_active.store(true);
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        lib.exit_read();
                        reader_done.store(true);
                    });

                    while (!reader_active.load()) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }

                    lib.force_unload();
                    expect(fatal(static_cast<bool>(!lib.is_loaded())));
                    reader.join();
                    expect(fatal(static_cast<bool>(reader_done.load())));

                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));
                    auto add = Function<int(int, int)>(lib, "add");
                    expect(fatal(static_cast<bool>(add.valid())));
                    expect(fatal(static_cast<bool>(*add.call(1, 2) == 3)));
                }};

UTest case_7071{"31.unload_blocks_until_reader_exits", tag{"[rcu][prompt31]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));

                    std::atomic<bool> reader_active{false};
                    std::atomic<bool> unload_done{false};
                    std::atomic<bool> reader_done{false};

                    std::thread reader_thread([&]() {
                        const auto *t = lib.enter_read();
                        expect(fatal(static_cast<bool>(t != nullptr)));
                        reader_active.store(true);
                        // No timeout exists: the grace period is unbounded, so this reader holds
                        // unload() for as long as it stays inside.
                        std::this_thread::sleep_for(std::chrono::milliseconds(50));
                        lib.exit_read();
                        reader_done.store(true);
                    });

                    while (!reader_active.load()) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }

                    std::thread unload_thread([&]() {
                        bool r = lib.unload().ok();
                        unload_done.store(r);
                    });

                    reader_thread.join();
                    expect(fatal(static_cast<bool>(reader_done.load())));
                    unload_thread.join();
                    expect(fatal(static_cast<bool>(unload_done.load())));
                    expect(fatal(static_cast<bool>(!lib.is_loaded())));

                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));
                    auto add = Function<int(int, int)>(lib, "add");
                    expect(fatal(static_cast<bool>(add.valid())));
                    expect(fatal(static_cast<bool>(*add.call(1, 2) == 3)));
                }};

// The cached ("verified snapshot") call path in Function::call() must not
// outlive the image it was validated against. These three cases are the
// regression guard for that optimization.
UTest case_8929{"9b.a cached handle never calls a stale image", tag{"[reload][prompt9b]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("reload_dll_a").c_str()))));

                    auto helper = Function<int(int)>(lib, "helper");
                    expect(fatal(static_cast<bool>(helper.valid())));
                    expect(fatal(static_cast<bool>(*helper.call(5) == 105)));
                    expect(fatal(static_cast<bool>(*helper.call(5) == 105)));   // now served by the cached path

                    // Positive: after the swap the same handle must reach the NEW implementation.
                    expect(fatal(static_cast<bool>(lib.reload(dll_path("reload_dll_b").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));
                    expect(fatal(static_cast<bool>(*helper.call(5) == 205)));
                    expect(fatal(static_cast<bool>(*helper.call(5) == 205)));

                    // Negative: after the module is force-unloaded the handle must refuse
                    // instead of calling into a module that is on its way out. (`unload()`
                    // refuses while a handle is alive, so the forced path is the one that can
                    // strand a handle.)
                    lib.force_unload();
                    expect(fatal(static_cast<bool>(!lib.is_loaded())));
                    int out = 99;
                    expect(static_cast<bool>(helper.try_call(out, 5) == CallError::NOT_LOADED));
                    expect(static_cast<bool>(out == 99));
                }};

UTest case_10342{
    "9c.a handle resolved against one module rejects another module's table", tag{"[reload][prompt9c]"}, [] {
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
        auto add = Function<int(int, int)>(lib, "add");
        expect(fatal(static_cast<bool>(add.valid())));
        expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));

        expect(fatal(static_cast<bool>(lib.reload(dll_path("edge_dll").c_str()))));
        expect(fatal(static_cast<bool>(lib.is_loaded())));

        int refused = 99;
        expect(static_cast<bool>(add.try_call(refused, 2, 3) == CallError::TABLE_CHANGED));
        expect(static_cast<bool>(refused == 99));
    }};

UTest case_11082{
    "9d.concurrent calls through a cached handle", tag{"[reload][threads][prompt9d]"}, [] {
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
        auto add = Function<int(int, int)>(lib, "add");
        expect(fatal(static_cast<bool>(add.valid())));
        expect(fatal(static_cast<bool>(*add.call(1, 1) == 2)));   // establish the snapshot before the threads start

        std::atomic<int> wrong{0};
        std::vector<std::thread> threads;
        threads.reserve(8);
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([&add, &wrong] {
                for (int i = 0; i < 20'000; ++i)
                    if (*add.call(i, 1) != i + 1) ++wrong;
            });
        }
        for (auto &thread : threads)
            thread.join();

        expect(fatal(static_cast<bool>(wrong.load() == 0)));
    }};

// The slot-buffer pool in SKL/ABIX/Runtime/Search.h only retains a buffer for tables
// at or above skl::abix::HASH_POOL_MIN_SLOTS (4096 slots = 2048 entries), and the
// largest test module (hotcache_dll, 1020 entries -> 2048 slots) sits just below
// that. So this case is the lifecycle guard *around* the pool - the module really
// does build a hash index, and its buffer travels through the same reclaim path -
// while the recycling branch itself is covered deterministically in pool_test.
// What is new here, against 9d above, is readers running *during* the reloads:
// resolves and calls happen while images are being swapped and reclaimed.
UTest case_12648{
    "43.reload_an_indexed_module_under_concurrent_calls", tag{"[reload][pool][threads]"}, [] {
        const std::string path = dll_path("hotcache_dll");
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(path.c_str()))));
        expect(fatal(static_cast<bool>(lib.is_loaded())));
        const auto *table = lib.get_table();
        expect(fatal(static_cast<bool>(table != nullptr)));
        expect(fatal(static_cast<bool>(table->count >= HASH_THRESHOLD)));   // this module really does build an index
        const uint32_t slots = next_pow2(table->count * 2);
        expect(
            fatal(static_cast<bool>(slots < HASH_POOL_MIN_SLOTS)));   // ... one the pool deliberately does not retain

        // The helpers in test_common.hpp format into one shared static buffer, which
        // four threads cannot use at once: keep the name storage local and stable for
        // as long as the handle lives (Function stores the pointer, not the text).
        const std::string hot_entry = hot_name(0);
        auto hot = Function<int(int)>(lib, hot_entry.c_str());
        expect(fatal(static_cast<bool>(hot.valid())));
        expect(fatal(static_cast<bool>(*hot.call(5) == 5)));

        std::atomic<int> wrong{0};
        std::atomic<bool> stop{false};
        std::vector<std::thread> readers;
        readers.reserve(4);
        for (int t = 0; t < 4; ++t) {
            readers.emplace_back([&lib, &hot, &wrong, &stop, t] {
                const int n = 100 + t;
                char name[16];
                snprintf(name, sizeof(name), "e_%04d", n);
                while (!stop.load(std::memory_order_relaxed)) {
                    // The cached call path: `hot` names an entry of this module, so
                    // after a same-path swap it must still reach that entry.
                    const auto hot_result = hot.call(9);
                    if (!hot_result || *hot_result != 9) ++wrong;

                    // Resolve a cold name (hash-index path) and call it. A reload can
                    // land between the two, and then the call *must* be refused
                    // rather than reach the new image through a stale index: that
                    // refusal is the contract, so only a wrong payload is a bug.
                    auto cold = Function<int(int)>(lib, name);
                    if (cold.valid()) {
                        const auto got = cold.call(2);
                        if (got && *got != 2 + n) ++wrong;
                    }
                }
            });
        }

        for (int i = 0; i < 50; ++i) {
            if (!lib.reload(path.c_str())) {
                ++wrong;
                break;
            }
        }
        stop.store(true);
        for (auto &thread : readers)
            thread.join();

        expect(fatal(static_cast<bool>(lib.is_loaded())));
        expect(fatal(static_cast<bool>(wrong.load() == 0)));
        expect(fatal(static_cast<bool>(*hot.call(3) == 3)));
        auto cold = Function<int(int)>(lib, cold_name(42));
        expect(fatal(static_cast<bool>(cold.valid())));
        expect(fatal(static_cast<bool>(*cold.call(1) == 43)));
    }};

// --- Reclaim timeout: three failure modes, tested separately -------------------
//
// The three have different root causes and different expected behaviour, so they are
// deliberately not folded into one test: a reader that never leaves (46a), the
// normal paths with and without a bound (46b), and many writers competing for the
// grace period while a reader is stuck (46c).

// (1) A reader that never leaves. `reload()` must still complete - the swap happens
//     before the wait - report the deferral, and keep the old image mapped until a
//     later grace period reclaims it (the "safe" policy: a timeout never unloads).
UTest case_16357{
    "46a.a stuck reader defers reclamation without blocking reload", tag{"[reload][rcu][reclaim]"}, [] {
        const std::string path = dll_path("math_dll");
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(path.c_str()))));
        auto add = Function<int(int, int)>(lib, "add");
        expect(fatal(static_cast<bool>(add.valid())));
        expect(fatal(static_cast<bool>(*add.call(1, 2) == 3)));

        expect(fatal(static_cast<bool>(lib.reclaim_timeout_ms() == 0)));   // unbounded by default
        lib.set_reclaim_timeout_ms(5);
        expect(fatal(static_cast<bool>(lib.reclaim_timeout_ms() == 5)));

        std::atomic<bool> inside{false};
        std::atomic<bool> release{false};
        std::thread reader([&] {
            const auto *t = lib.enter_read();
            expect(fatal(static_cast<bool>(t != nullptr)));
            inside.store(true);
            while (!release.load())
                std::this_thread::yield();
            lib.exit_read();
        });
        while (!inside.load())
            std::this_thread::yield();

        int deferred = 0;
        for (int i = 0; i < 5; ++i) {
            expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
            expect(fatal(static_cast<bool>(lib.is_loaded())));
            if (lib.reclaim_outcome() == ReclaimOutcome::DEFERRED_TIMEOUT) ++deferred;
            expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));   // the handle stays correct through every swap
        }
        expect(fatal(static_cast<bool>(deferred == 5)));

        release.store(true);
        reader.join();

        expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
        expect(fatal(static_cast<bool>(lib.reclaim_outcome() == ReclaimOutcome::RECLAIMED)));
        expect(fatal(static_cast<bool>(*add.call(4, 4) == 8)));
    }};

// (2) The normal paths. A bounded reclaim must reclaim on every operation (so the
//     retired list cannot accumulate); the default path keeps the batched cadence,
//     which defers by design.
UTest case_18158{"46b.bounded reclaims every time, the default batches", tag{"[reload][rcu][reclaim]"}, [] {
                     "46b1.bounded: every reload reclaims"_test = [&] {
                         const std::string path = dll_path("math_dll");
                         Object lib;
                         expect(fatal(static_cast<bool>(lib.load(path.c_str()))));
                         lib.set_reclaim_timeout_ms(50);

                         int reclaimed = 0;
                         for (int i = 0; i < 10; ++i) {
                             expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
                             if (lib.reclaim_outcome() == ReclaimOutcome::RECLAIMED) ++reclaimed;
                         }
                         expect(fatal(static_cast<bool>(reclaimed == 10)));
                     };

                     "46b2.default: the batched schedule defers between releases"_test = [&] {
                         const std::string path = dll_path("math_dll");
                         Object lib;
                         expect(fatal(static_cast<bool>(lib.load(path.c_str()))));
                         expect(fatal(static_cast<bool>(lib.reclaim_timeout_ms() == 0)));

                         int reclaimed = 0;
                         bool saw_deferred = false;
                         for (int i = 0; i < 8; ++i) {
                             expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
                             const auto outcome = lib.reclaim_outcome();
                             // No timeout is configured, so a timeout can never be reported.
                             expect(fatal(static_cast<bool>(outcome != ReclaimOutcome::DEFERRED_TIMEOUT)));
                             if (outcome == ReclaimOutcome::RECLAIMED) ++reclaimed;
                             if (outcome == ReclaimOutcome::DEFERRED_BATCHED) saw_deferred = true;
                         }
                         // 8 consecutive batched synchronizations contain at most one release, so both
                         // the deferral and a release must show up.
                         expect(fatal(static_cast<bool>(reclaimed >= 1)));
                         expect(fatal(static_cast<bool>(saw_deferred)));
                     };
                 }};

// (3) Many writers competing for the grace period while a reader is stuck. One Object
//     per thread, because concurrent reload of the *same* Object is not an API
//     promise; the RCU domain is shared, which is what this stresses.
UTest case_20189{
    "46c.multi-writer bounded reclaims with a stuck reader", tag{"[reload][rcu][reclaim][threads]"}, [] {
        constexpr int kThreads = 4;
        constexpr int kRounds = 5;
        const std::string path = dll_path("math_dll");

        Object lib;
        expect(fatal(static_cast<bool>(lib.load(path.c_str()))));

        std::atomic<bool> inside{false};
        std::atomic<bool> release{false};
        std::thread reader([&] {
            const auto *t = lib.enter_read();
            expect(fatal(static_cast<bool>(t != nullptr)));
            inside.store(true);
            while (!release.load())
                std::this_thread::yield();
            lib.exit_read();
        });
        while (!inside.load())
            std::this_thread::yield();

        std::atomic<int> failures{0};
        std::atomic<int> deferred{0};
        std::vector<std::thread> writers;
        writers.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            writers.emplace_back([&] {
                Object own;
                if (!own.load(path.c_str())) {
                    ++failures;
                    return;
                }
                own.set_reclaim_timeout_ms(2);
                for (int r = 0; r < kRounds; ++r) {
                    if (!own.reload(path.c_str())) ++failures;
                    if (own.reclaim_outcome() == ReclaimOutcome::DEFERRED_TIMEOUT) ++deferred;
                }
            });
        }
        for (auto &writer : writers)
            writer.join();

        expect(fatal(static_cast<bool>(failures.load() == 0)));
        expect(fatal(static_cast<bool>(deferred.load() > 0)));   // the stuck reader makes every bounded wait expire

        release.store(true);
        reader.join();

        // A final bounded operation must still be able to prove a grace period. If the
        // timeout path had wedged the `sync` handshake, this would time out instead of
        // reclaiming.
        Object final_lib;
        expect(fatal(static_cast<bool>(final_lib.load(path.c_str()))));
        final_lib.set_reclaim_timeout_ms(2'000);
        expect(fatal(static_cast<bool>(final_lib.reload(path.c_str()))));
        expect(fatal(static_cast<bool>(final_lib.reclaim_outcome() == ReclaimOutcome::RECLAIMED)));
    }};

// A bound handle validates the name/hash/signature once and then calls the
// cached raw pointer. It must still fail closed when the image it was bound to
// is replaced or unloaded.
UTest case_22531{"9e.a bound handle validates once and invalidates on reload", tag{"[reload][bound][prompt9e]"}, [] {
                     Object lib;
                     expect(fatal(static_cast<bool>(lib.load(dll_path("reload_dll_a").c_str()))));

                     auto helper = Function<int(int)>(lib, "helper");
                     expect(fatal(static_cast<bool>(helper.valid())));

                     auto bound = helper.bind();
                     expect(fatal(static_cast<bool>(bound.valid())));
                     expect(fatal(static_cast<bool>(*bound.call(5) == 105)));
                     expect(fatal(static_cast<bool>(*bound.call(6) == 106)));

                     expect(fatal(static_cast<bool>(lib.reload(dll_path("reload_dll_b").c_str()))));
                     expect(static_cast<bool>(!(bound.valid())));
                     int out = 99;
                     expect(static_cast<bool>(bound.try_call(out, 5) == CallError::TABLE_CHANGED));
                     expect(static_cast<bool>(out == 99));

                     auto rebound = helper.bind();
                     expect(fatal(static_cast<bool>(rebound.valid())));
                     expect(fatal(static_cast<bool>(*rebound.call(5) == 205)));

                     lib.force_unload();
                     expect(static_cast<bool>(!(rebound.valid())));
                     expect(static_cast<bool>(rebound.try_call(out, 5) == CallError::NOT_LOADED));
                     expect(static_cast<bool>(out == 99));
                 }};

UTest case_23431{"9f.a bound handle works with a caller-held RCU guard", tag{"[reload][bound][guard]"}, [] {
                     Object lib;
                     expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                     auto add = Function<int(int, int)>(lib, "add");
                     expect(fatal(static_cast<bool>(add.valid())));
                     auto bound = add.bind();
                     expect(fatal(static_cast<bool>(bound.valid())));

                     auto &domain = skl::abix::rcu::DomainProxy::process();
                     LockGuard guard(domain);
                     expect(fatal(static_cast<bool>(*bound.call(guard, 2, 3) == 5)));
                     expect(fatal(static_cast<bool>(*bound.call(guard, 4, 5) == 9)));
                 }};
