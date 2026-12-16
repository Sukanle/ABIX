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
import skl.abix.runtime;
import skl.abix.rcu;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::TABLE_MAGIC;

using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::LoadMode;
using skl::abix::dll::LoadOptions;
using skl::abix::dll::Object;
using skl::abix::rcu::Domain;
using skl::abix::rcu::LockGuard;
using skl::abix::runtime::Table;

LoadOptions raw_options() {
    LoadOptions options;
    options.mode = LoadMode::RAW;
    return options;
}

UTest case_230{"raw.mode loads a table-less module and resolves C symbols", tag{"[dll][raw]"}, [] {
                   Object lib;
                   expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), raw_options()))));
                   expect(static_cast<bool>(lib.is_loaded()));
                   expect(static_cast<bool>(lib.load_mode() == LoadMode::RAW));
                   expect(static_cast<bool>(!(lib.is_degraded())));
                   expect(static_cast<bool>(lib.get_table() == nullptr));

                   // The contract path still requires a table, even though the symbol exists.
                   Function<int(int, int)> contract;
                   expect(static_cast<bool>(contract.try_resolve(lib, "raw_add") == CallError::NOT_LOADED));
                   expect(static_cast<bool>(!(contract.valid())));

                   auto add = lib.resolve_raw<int(int, int)>("raw_add");
                   expect(fatal(static_cast<bool>(add)));
                   expect(fatal(static_cast<bool>(add->valid())));
                   int out = 0;
                   expect(static_cast<bool>(add->call(2, 3).ok()));
                   expect(static_cast<bool>(*add->call(2, 3) == 5));
                   expect(static_cast<bool>(add->try_call(out, 4, 5) == CallError::NONE));
                   expect(static_cast<bool>(out == 9));

                   LockGuard guard(skl::abix::rcu::DomainProxy::process());
                   expect(fatal(static_cast<bool>(guard.valid())));
                   expect(static_cast<bool>(*add->call(guard, 7, 8) == 15));

                   auto missing = lib.resolve_raw<int(int, int)>("does_not_exist");
                   expect(static_cast<bool>(!(missing)));
                   expect(static_cast<bool>(missing.status() == CallError::NOT_FOUND));

                   auto null_name = lib.resolve_raw<int(int, int)>(nullptr);
                   expect(static_cast<bool>(!(null_name)));
                   expect(static_cast<bool>(null_name.status() == CallError::INVALID));
               }};

UTest case_1590{"raw.resolve_raw is available on a contract image", tag{"[dll][raw]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    // Contract fixtures only export the fixed discovery getter (the table
                    // entries themselves are not dynamic symbols). Raw resolution on a contract
                    // image is still allowed; it is just an explicit unsafe entry point.
                    auto getter = lib.resolve_raw<const Table *()>("abi_get_table");
                    expect(fatal(static_cast<bool>(getter)));
                    expect(fatal(static_cast<bool>(getter->valid())));
                    const auto table = getter->call();
                    expect(fatal(static_cast<bool>(table)));
                    expect(static_cast<bool>(*table != nullptr));
                    expect(static_cast<bool>((*table)->magic == TABLE_MAGIC));
                }};

UTest case_2306{"raw.reload inherits the mode and invalidates old handles", tag{"[dll][raw]"}, [] {
                    const std::string path = dll_path("raw_dll");
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(path.c_str(), raw_options()))));

                    auto old = lib.resolve_raw<int(int, int)>("raw_add");
                    expect(fatal(static_cast<bool>(old)));

                    expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
                    expect(static_cast<bool>(lib.load_mode() == LoadMode::RAW));
                    expect(static_cast<bool>(!(lib.is_degraded())));
                    expect(static_cast<bool>(lib.get_table() == nullptr));
                    expect(static_cast<bool>(!(old->valid())));
                    expect(static_cast<bool>(old->call(1, 2).status() == CallError::TABLE_CHANGED));

                    auto fresh = lib.resolve_raw<int(int, int)>("raw_add");
                    expect(fatal(static_cast<bool>(fresh)));
                    expect(static_cast<bool>(*fresh->call(3, 4) == 7));
                }};

UTest case_3069{"raw.handle pins unload until it is released", tag{"[dll][raw][lifetime]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), raw_options()))));

                    auto handle = lib.resolve_raw<int(int, int)>("raw_add");
                    expect(fatal(static_cast<bool>(handle)));
                    expect(static_cast<bool>(lib.unload() == CallError::STALE_HANDLE));
                    expect(static_cast<bool>(lib.is_loaded()));
                    expect(static_cast<bool>(*handle->call(2, 3) == 5));

                    handle = {};
                    expect(fatal(static_cast<bool>(lib.unload())));
                    expect(static_cast<bool>(!(lib.is_loaded())));
                }};

UTest case_3598{"raw.automatic falls back only when the table is absent", tag{"[dll][raw]"}, [] {
                    LoadOptions automatic;
                    automatic.mode = LoadMode::AUTOMATIC;

                    Object fallback;
                    expect(fatal(static_cast<bool>(fallback.load(dll_path("raw_dll").c_str(), automatic))));
                    expect(static_cast<bool>(fallback.load_mode() == LoadMode::RAW));
                    expect(static_cast<bool>(fallback.is_degraded()));
                    expect(static_cast<bool>(fallback.get_table() == nullptr));
                    auto value = fallback.resolve_raw<int(int, int)>("raw_add");
                    expect(fatal(static_cast<bool>(value)));
                    expect(static_cast<bool>(*value->call(1, 2) == 3));

                    Object contract;
                    expect(fatal(static_cast<bool>(contract.load(dll_path("math_dll").c_str(), automatic))));
                    expect(static_cast<bool>(contract.load_mode() == LoadMode::CONTRACT));
                    expect(static_cast<bool>(!(contract.is_degraded())));
                    expect(static_cast<bool>(contract.get_table() != nullptr));

                    // contract mode rejects a module without a table; automatic does not turn a
                    // malformed table into raw, it fails closed.
                    Object strict;
                    expect(static_cast<bool>(!(strict.load(dll_path("raw_dll").c_str()))));
                    expect(static_cast<bool>(!(strict.is_loaded())));

                    Object malformed;
                    expect(static_cast<bool>(!(malformed.load(dll_path("raw_bad_table_dll").c_str(), automatic))));
                    expect(static_cast<bool>(!(malformed.is_loaded())));

                    // raw skips the getter entirely, so the malformed module is still loadable.
                    Object raw;
                    expect(fatal(static_cast<bool>(raw.load(dll_path("raw_bad_table_dll").c_str(), raw_options()))));
                    expect(static_cast<bool>(raw.get_table() == nullptr));
                    auto bad_value = raw.resolve_raw<int()>("raw_bad_value");
                    expect(fatal(static_cast<bool>(bad_value)));
                    expect(static_cast<bool>(*bad_value->call() == 7));
                }};

UTest case_5188{"raw.load options map to the platform loader", tag{"[dll][raw][options]"}, [] {
                    const std::string path = dll_path("raw_dll");
                    LoadOptions options = raw_options();
                    options.lazy = true;
                    options.global = true;
                    options.nodelete = true;

                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(path.c_str(), options))));
                    expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
                    expect(static_cast<bool>(lib.load_mode() == LoadMode::RAW));

                    int (*fn)(int, int) = nullptr;
                    {
                        auto handle = lib.resolve_raw<int(int, int)>("raw_add");
                        expect(fatal(static_cast<bool>(handle)));
                        fn = handle->raw().fn;
                        expect(static_cast<bool>(*handle->call(1, 2) == 3));
                    }
                    expect(fatal(static_cast<bool>(lib.unload())));

#if defined(_WIN32) || defined(RTLD_NODELETE)
                    // nodelete promises the image stays mapped. Calling the escaped pointer is
                    // still the explicit unsafe path, but the code must remain present.
                    expect(static_cast<bool>(fn != nullptr));
                    expect(static_cast<bool>(fn(2, 3) == 5));
#endif
                }};

UTest case_6186{
    "raw.concurrent reads survive a reload", tag{"[dll][raw][concurrency]"}, [] {
        const std::string path = dll_path("raw_dll");
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(path.c_str(), raw_options()))));

        auto handle = lib.resolve_raw<int(int, int)>("raw_add");
        expect(fatal(static_cast<bool>(handle)));

        std::atomic<bool> stop{false};
        std::atomic<int> calls{0};
        std::atomic<int> unexpected{0};
        std::thread reader([&]() {
            while (!stop.load(std::memory_order_acquire)) {
                const auto result = handle->call(1, 2);
                if (result.ok()) {
                    if (*result == 3) calls.fetch_add(1, std::memory_order_relaxed);
                } else if (result.status() != CallError::TABLE_CHANGED && result.status() != CallError::NOT_LOADED) {
                    unexpected.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });

        // Let the reader observe the pre-reload image at least once; otherwise a
        // fast writer can invalidate the handle before the thread is scheduled.
        for (int spin = 0; spin < 100'000 && calls.load(std::memory_order_relaxed) == 0; ++spin)
            std::this_thread::yield();
        expect(fatal(static_cast<bool>(calls.load() > 0)));

        for (int i = 0; i < 5; ++i) {
            expect(fatal(static_cast<bool>(lib.reload(path.c_str()))));
            auto fresh = lib.resolve_raw<int(int, int)>("raw_add");
            expect(fatal(static_cast<bool>(fresh)));
            expect(static_cast<bool>(*fresh->call(2, 2) == 4));
        }

        stop.store(true, std::memory_order_release);
        reader.join();
        expect(static_cast<bool>(calls.load() > 0));
        expect(static_cast<bool>(unexpected.load() == 0));

        // The reader's captured handle still pins the Control, so unload is refused
        // until every copy is gone.
        handle = {};
        expect(fatal(static_cast<bool>(lib.unload())));
    }};
