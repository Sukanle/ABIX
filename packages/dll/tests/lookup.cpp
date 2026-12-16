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
using abix::test::ns;

using skl::abix::dll::FnSig;
using skl::abix::dll::Object;
using skl::abix::runtime::Entry;
using skl::abix::runtime::NameHash;
using skl::abix::runtime::Sig;

using skl::abix::runtime::lookup_linear;
using skl::abix::runtime::name_hash;

UTest case_1{
    "8.lookup_policy_benchmark", tag{"[perf][prompt8]"}, [] {
        Object lib;
        if (!lib.load(dll_path("hotcache_dll").c_str())) {
            (void)0 /* WARN: "missing hotcache_dll, skip performance test" */;
            return;
        }
        const auto *t = lib.get_table();
        expect(fatal(static_cast<bool>(t->count == 1'000U + 20U)));

        constexpr int CALLS = 1'000'000;

        auto bench = [&](const std::function<const Entry *(const char *, NameHash, Sig)> &look,
                         const std::function<const char *(int)> &name_for) {
            double t0 = ns();
            volatile uintptr_t sink = 0;
            auto sg = FnSig<int(int)>::value;
            for (int i = 0; i < CALLS; ++i) {
                const char *nm = name_for(i);
                auto e = look(nm, name_hash(nm), sg);
                if (e) sink ^= reinterpret_cast<uintptr_t>(e->fnptr);
            }
            (void)sink;
            return ns() - t0;
        };

        auto linear_look = [&](const char *nm, NameHash hh, Sig sg2) { return lookup_linear(*t, nm, hh, sg2); };

        "8a.linear_hot_warm"_test = [&] {
            auto name_20 = [](int i) -> const char * { return hot_name(i % 20); };
            double linear_t = bench(linear_look, name_20);

            expect(fatal(static_cast<bool>(linear_t > 0)));
        };

        "8b.real_distribution"_test = [&] {
            auto name_80_20 = [](int i) -> const char * {
                if (i % 100 < 80) return hot_name(i % 20);
                return cold_name(i % 1'000);
            };

            double linear_t = bench(linear_look, name_80_20);

            expect(fatal(static_cast<bool>(linear_t > 0)));
        };
    }};
