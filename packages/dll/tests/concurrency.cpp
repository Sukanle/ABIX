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
import skl.abix.error;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;
using mcpplibs::mtest::operator""_test;

using abix::test::dll_path;

using skl::abix::TABLE_MAGIC;

using skl::abix::Status;
using skl::abix::dll::Function;
using skl::abix::dll::Object;


#if defined(__arm__) || defined(__aarch64__) || defined(_M_ARM) || defined(_M_ARM64)
import skl.abix.utils;
using skl::abix::utils::inc_acq_rel;
using skl::abix::utils::load_acquire;
using skl::abix::utils::load_relaxed;
using skl::abix::utils::store_relaxed;
using skl::abix::utils::store_release;
#endif

UTest case_1{"32.rcu_concurrent_stress", tag{"[rcu][stress][concurrent]"}, [] {
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                 expect(fatal(static_cast<bool>(lib.is_loaded())));

                 static constexpr int N_READERS = 4;
                 static constexpr int ITERATIONS = 5'000;
                 std::atomic<bool> start{false};
                 std::atomic<bool> stop{false};
                 std::atomic<int> read_count{0};
                 std::atomic<int> error_count{0};
                 std::atomic<int> assertion_failures{0};
                 std::thread readers[N_READERS];

                 for (int i = 0; i < N_READERS; ++i) {
                     readers[i] = std::thread([&]() {
                         while (!start.load(std::memory_order_acquire)) {}
                         int local_reads = 0;
                         while (!stop.load(std::memory_order_acquire) && local_reads < ITERATIONS) {
                             const auto *t = lib.enter_read();
                             if (t) {
                                 if (t->magic != TABLE_MAGIC)
                                     assertion_failures.fetch_add(1, std::memory_order_relaxed);
                                 if (t->count <= 0) assertion_failures.fetch_add(1, std::memory_order_relaxed);
                                 ++local_reads;
                             } else {
                                 ++error_count;
                             }
                             lib.exit_read();
                         }
                         read_count.fetch_add(local_reads, std::memory_order_relaxed);
                     });
                 }

                 start.store(true, std::memory_order_release);

                 for (int w = 0; w < 20; ++w) {
                     std::this_thread::sleep_for(std::chrono::milliseconds(5));
                     lib.reload(dll_path("math_dll").c_str());
                 }

                 stop.store(true, std::memory_order_release);
                 for (int i = 0; i < N_READERS; ++i) {
                     readers[i].join();
                 }

                 expect(fatal(static_cast<bool>(assertion_failures.load() == 0)));
                 expect(fatal(static_cast<bool>(read_count.load() > 0)));
                 expect(fatal(static_cast<bool>(error_count.load() == 0)));
             }};

UTest case_1961{"33.writer_concurrent", tag{"[writer][stress][concurrent]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    expect(fatal(static_cast<bool>(lib.is_loaded())));

                    static constexpr int N_WRITERS = 4;
                    static constexpr int ROUNDS = 5;
                    std::atomic<bool> start{false};
                    std::atomic<int> success_count{0};
                    std::thread writers[N_WRITERS];

                    for (int i = 0; i < N_WRITERS; ++i) {
                        writers[i] = std::thread([&]() {
                            while (!start.load(std::memory_order_acquire)) {}
                            for (int r = 0; r < ROUNDS; ++r) {
                                Status ok = lib.reload(dll_path("math_dll").c_str());
                                if (ok) {
                                    success_count.fetch_add(1, std::memory_order_relaxed);
                                }
                            }
                        });
                    }

                    start.store(true, std::memory_order_release);
                    for (int i = 0; i < N_WRITERS; ++i) {
                        writers[i].join();
                    }

                    expect(fatal(static_cast<bool>(lib.is_loaded())));
                    auto add = Function<int(int, int)>(lib, "add");
                    expect(fatal(static_cast<bool>(add.valid())));
                    expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));
                }};

UTest case_3281{"34.arm_weak_memory_stress", tag{"[arm][memory_order][stress]"}, [] {
#if defined(__arm__) || defined(__aarch64__) || defined(_M_ARM) || defined(_M_ARM64)
                    "34a.store_buffer_pattern"_test = [&] {
                        std::atomic<uint32_t> x{0};
                        std::atomic<uint32_t> y{0};
                        std::atomic<int> r1{0}, r2{0};
                        int violations = 0;

                        static constexpr int ITER = 100'000;
                        for (int i = 0; i < ITER; ++i) {
                            x.store(0, std::memory_order_relaxed);
                            y.store(0, std::memory_order_relaxed);
                            r1.store(0, std::memory_order_relaxed);
                            r2.store(0, std::memory_order_relaxed);

                            std::thread t1([&]() {
                                x.store(1, std::memory_order_relaxed);
                                r1.store(y.load(std::memory_order_relaxed), std::memory_order_relaxed);
                            });
                            std::thread t2([&]() {
                                y.store(1, std::memory_order_relaxed);
                                r2.store(x.load(std::memory_order_relaxed), std::memory_order_relaxed);
                            });
                            t1.join();
                            t2.join();

                            if (r1.load(std::memory_order_relaxed) == 0 && r2.load(std::memory_order_relaxed) == 0) {
                                ++violations;
                            }
                        }

                        expect(fatal(static_cast<bool>(violations < ITER)));
                    };

                    "34b.message_passing_acquire_release"_test = [&] {
                        uint32_t data = 0;
                        uint32_t flag = 0;
                        int bad_reads = 0;

                        static constexpr int ITER = 50'000;
                        for (int i = 0; i < ITER; ++i) {
                            data = 0;
                            flag = 0;

                            std::thread t1([&]() {
                                store_relaxed(&data, 42);
                                store_release(&flag, 1);
                            });
                            std::thread t2([&]() {
                                if (load_acquire(&flag) == 1) {
                                    uint32_t d = load_relaxed(&data);
                                    if (d != 42) ++bad_reads;
                                }
                            });
                            t1.join();
                            t2.join();
                        }
                        expect(fatal(static_cast<bool>(bad_reads == 0)));
                    };

                    "34c.pointer_acquire_release_ordering"_test = [&] {
                        uint32_t payload = 0;
                        void *ptr = nullptr;
                        int bad_reads = 0;

                        static constexpr int ITER = 50'000;
                        for (int i = 0; i < ITER; ++i) {
                            payload = 0;
                            ptr = nullptr;

                            std::thread t1([&]() {
                                payload = 99;
                                store_release(&ptr, &payload);
                            });
                            std::thread t2([&]() {
                                void *p = load_acquire(&ptr);
                                if (p) {
                                    uint32_t v = *static_cast<uint32_t *>(p);
                                    if (v != 99) ++bad_reads;
                                }
                            });
                            t1.join();
                            t2.join();
                        }
                        expect(fatal(static_cast<bool>(bad_reads == 0)));
                    };

                    "34d.atomic_inc_acq_rel_ordering"_test = [&] {
                        uint64_t counter = 0;
                        uint32_t data = 0;
                        int bad_reads = 0;

                        static constexpr int ITER = 50'000;
                        for (int i = 0; i < ITER; ++i) {
                            counter = 0;
                            data = 0;

                            std::thread t1([&]() {
                                data = 77;
                                store_release(&data, 77);
                                inc_acq_rel(&counter);
                            });
                            std::thread t2([&]() {
                                uint64_t c = load_acquire(&counter);
                                if (c > 0) {
                                    uint32_t d = load_acquire(&data);
                                    if (d != 77) ++bad_reads;
                                }
                            });
                            t1.join();
                            t2.join();
                        }
                        expect(fatal(static_cast<bool>(bad_reads == 0)));
                    };
#else
// TODO: add warning(Testing platfrom not arm!)
#endif
                }};

UTest case_7700{"35.tsan_race_verification", tag{"[tsan][race][concurrent]"}, [] {
                    "35a.concurrent_enter_exit"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                        static constexpr int N = 4;
                        static constexpr int ITER = 1'000;
                        std::atomic<int> assertion_failures{0};
                        std::thread threads[N];

                        for (int i = 0; i < N; ++i) {
                            threads[i] = std::thread([&]() {
                                for (int j = 0; j < ITER; ++j) {
                                    const auto *t = lib.enter_read();
                                    if (t) {
                                        if (t->magic != TABLE_MAGIC)
                                            assertion_failures.fetch_add(1, std::memory_order_relaxed);
                                    }
                                    lib.exit_read();
                                }
                            });
                        }
                        for (int i = 0; i < N; ++i) {
                            threads[i].join();
                        }
                        expect(fatal(static_cast<bool>(assertion_failures.load() == 0)));
                    };

                    "35b.concurrent_reload_and_read"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                        std::atomic<bool> start{false};
                        std::atomic<bool> stop{false};
                        std::atomic<int> assertion_failures{0};

                        std::thread reader([&]() {
                            while (!start.load(std::memory_order_acquire)) {}
                            while (!stop.load(std::memory_order_acquire)) {
                                const auto *t = lib.enter_read();
                                if (t) {
                                    if (t->magic != TABLE_MAGIC)
                                        assertion_failures.fetch_add(1, std::memory_order_relaxed);
                                }
                                lib.exit_read();
                            }
                        });

                        start.store(true, std::memory_order_release);
                        for (int i = 0; i < 10; ++i) {
                            lib.reload(dll_path("math_dll").c_str());
                            std::this_thread::sleep_for(std::chrono::milliseconds(2));
                        }
                        stop.store(true, std::memory_order_release);
                        reader.join();
                        expect(fatal(static_cast<bool>(assertion_failures.load() == 0)));
                    };

                    "35c.concurrent_unload_and_read"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                        std::atomic<bool> reader_done{false};
                        std::atomic<bool> reader_ok{false};
                        std::thread reader([&]() {
                            const auto *t = lib.enter_read();
                            reader_ok.store(t != nullptr, std::memory_order_relaxed);
                            std::this_thread::sleep_for(std::chrono::milliseconds(50));
                            lib.exit_read();
                            reader_done.store(true, std::memory_order_release);
                        });

                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        Status unloaded = lib.unload();
                        expect(fatal(static_cast<bool>(reader_ok.load())));
                        expect(fatal(static_cast<bool>(unloaded)));
                        reader.join();
                        expect(fatal(static_cast<bool>(reader_done.load(std::memory_order_acquire))));
                    };

                    "35d.concurrent_refcount"_test = [&] {
                        Object lib;
                        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));

                        static constexpr int N = 4;
                        std::thread threads[N];

                        for (int i = 0; i < N; ++i) {
                            threads[i] = std::thread([&]() {
                                for (int j = 0; j < 100; ++j) {
                                    auto handle = lib.control();
                                    (void)handle;
                                }
                            });
                        }
                        for (int i = 0; i < N; ++i) {
                            threads[i].join();
                        }
                        expect(fatal(static_cast<bool>(lib.ref_count() == 0)));
                    };
                }};
