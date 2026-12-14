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
#include <stddef.h>

export module skl.abix.test.dll_tests_closed;

import std.compat;

import skl.abix.dll;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;
using mcpplibs::mtest::operator""_test;

using abix::test::dll_path;
using abix::test::file_exists;
using abix::test::PlayerPublic;

using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::dll::UniquePtr;

UTest case_1{
    "15.closed_source_type_access", tag{"[closed][prompt15]"}, [] {
        Object lib;
        if (!lib.load(dll_path("closed_dll").c_str())) {
            (void)0 /* WARN: "missing closed_dll, skip closed-source test." */;
            return;
        }

        auto create = Function<Player *(uint64_t)>(lib, "create_player");
        auto destroy = Function<void(Player *)>(lib, "destroy_player");
        auto alive = Function<int()>(lib, "player_alive");
        auto get_health = Function<int(Player *)>(lib, "player_get_health");
        auto set_health = Function<void(Player *, int)>(lib, "player_set_health");
        auto get_x = Function<float(Player *)>(lib, "player_get_x");
        auto get_y = Function<float(Player *)>(lib, "player_get_y");
        auto set_pos = Function<void(Player *, float, float)>(lib, "player_set_position");
        auto get_id = Function<uint64_t(Player *)>(lib, "player_get_id");
        auto type_hash_fn = Function<uint64_t()>(lib, "player_type_hash");
        auto offset_health = Function<int()>(lib, "player_offset_health");
        auto sizeof_fn = Function<int()>(lib, "player_sizeof");

        expect(fatal(static_cast<bool>(create.valid())));
        expect(fatal(static_cast<bool>(destroy.valid())));
        expect(fatal(static_cast<bool>(alive.valid())));
        expect(fatal(static_cast<bool>(get_health.valid())));
        expect(fatal(static_cast<bool>(set_health.valid())));
        expect(fatal(static_cast<bool>(type_hash_fn.valid())));
        expect(fatal(static_cast<bool>(offset_health.valid())));
        expect(fatal(static_cast<bool>(sizeof_fn.valid())));

        constexpr uint64_t EXPECTED_HASH = 0X1234ABCDULL;
        expect(fatal(static_cast<bool>(*type_hash_fn.call() == EXPECTED_HASH)));

        expect(fatal(static_cast<bool>(*offset_health.call() == (int)offsetof(PlayerPublic, health))));

        expect(fatal(static_cast<bool>(*alive.call() == 0)));

        auto pub = [](Player *raw) -> PlayerPublic * { return reinterpret_cast<PlayerPublic *>(raw); };

        "15a.basic_access"_test = [&] {
            (void)0 /* INFO: "15a: basic create, read/write public fields, auto-destroy" */;
            {
                UniquePtr<Player> player(*create.call(42), destroy.raw().fn);
                expect(fatal(static_cast<bool>((bool)player)));
                expect(fatal(static_cast<bool>(*alive.call() == 1)));
                PlayerPublic *pp = pub(player.get());

                expect(fatal(static_cast<bool>(pp->health == 100)));
                pp->health = 200;
                expect(fatal(static_cast<bool>(pp->health == 200)));

                expect(fatal(static_cast<bool>(*get_health.call(player.get()) == 200)));
                expect(static_cast<bool>(set_health.call(player.get(), 300).ok()));
                expect(fatal(static_cast<bool>(*get_health.call(player.get()) == 300)));

                pp->x = 10.0F;
                pp->y = 20.0F;
                expect(fatal(static_cast<bool>(*get_x.call(player.get()) == 10.0F)));
                expect(fatal(static_cast<bool>(*get_y.call(player.get()) == 20.0F)));

                expect(static_cast<bool>(set_pos.call(player.get(), 50.0F, 60.0F).ok()));
                expect(fatal(static_cast<bool>(pp->x == 50.0F)));
                expect(fatal(static_cast<bool>(pp->y == 60.0F)));

                expect(fatal(static_cast<bool>(*get_id.call(player.get()) == 42)));
            }
            expect(fatal(static_cast<bool>(*alive.call() == 0)));
        };

        "15b.direct_field_access"_test = [&] {
            (void)0 /* INFO: "15b: read/write directly through safe facade offsets (bypassing function accessors)" */;
            UniquePtr<Player> player(*create.call(99), destroy.raw().fn);
            expect(fatal(static_cast<bool>((bool)player)));
            auto *pp = pub(player.get());

            pp->health = 999;
            pp->x = 3.14F;
            pp->y = 2.71F;

            expect(fatal(static_cast<bool>(*get_health.call(player.get()) == 999)));
            expect(fatal(static_cast<bool>(*get_x.call(player.get()) == 3.14F)));
            expect(fatal(static_cast<bool>(*get_y.call(player.get()) == 2.71F)));
        };
    }};

UTest case_4177{"16.contract_offset_guard", tag{"[closed][prompt16]"}, [] {
                    static_assert(offsetof(PlayerPublic, health) == 16, "Contract violation: health offset mismatch");
                    static_assert(offsetof(PlayerPublic, x) == 20, "Contract violation: x offset mismatch");
                    static_assert(offsetof(PlayerPublic, y) == 24, "Contract violation: y offset mismatch");

                    Object lib;
                    if (!lib.load(dll_path("closed_dll").c_str())) {
                        (void)0 /* WARN: "missing closed_dll, skip contract offset validation." */;
                        return;
                    }

                    auto offset_health = Function<int()>(lib, "player_offset_health");
                    auto offset_x = Function<int()>(lib, "player_offset_x");
                    auto offset_y = Function<int()>(lib, "player_offset_y");
                    auto sizeof_fn = Function<int()>(lib, "player_sizeof");

                    expect(fatal(static_cast<bool>(offset_health.valid())));
                    expect(fatal(static_cast<bool>(offset_x.valid())));
                    expect(fatal(static_cast<bool>(offset_y.valid())));

                    expect(fatal(static_cast<bool>(*offset_health.call() == (int)offsetof(PlayerPublic, health))));
                    expect(fatal(static_cast<bool>(*offset_x.call() == (int)offsetof(PlayerPublic, x))));
                    expect(fatal(static_cast<bool>(*offset_y.call() == (int)offsetof(PlayerPublic, y))));
                    expect(fatal(static_cast<bool>(*sizeof_fn.call() >= (int)sizeof(PlayerPublic))));
                }};

UTest case_6008{"17.closed_cross_crt", tag{"[closed][prompt17][cross]"}, [] {
                    std::string variant = "./variants/msvc_x64/closed_dll/closed_dll.dll";
                    bool use_msvc = file_exists(variant);
                    Object lib;

                    if (use_msvc) {

                        expect(fatal(static_cast<bool>(lib.load(variant.c_str()))));
                    } else {

                        expect(fatal(static_cast<bool>(lib.load(dll_path("closed_dll").c_str()))));
                    }

                    auto create = Function<Player *(uint64_t)>(lib, "create_player");
                    auto destroy = Function<void(Player *)>(lib, "destroy_player");
                    auto alive = Function<int()>(lib, "player_alive");
                    auto get_health = Function<int(Player *)>(lib, "player_get_health");

                    expect(fatal(static_cast<bool>(create.valid())));
                    expect(fatal(static_cast<bool>(destroy.valid())));
                    expect(fatal(static_cast<bool>(alive.valid())));
                    expect(fatal(static_cast<bool>(*alive.call() == 0)));

                    {
                        UniquePtr<Player> player(*create.call(77), destroy.raw().fn);
                        expect(fatal(static_cast<bool>((bool)player)));
                        expect(fatal(static_cast<bool>(*alive.call() == 1)));
                        expect(fatal(static_cast<bool>(*get_health.call(player.get()) == 100)));

                        auto *pp = reinterpret_cast<PlayerPublic *>(player.get());
                        pp->health = 500;
                        pp->x = 1.5F;
                        pp->y = 2.5F;
                        expect(fatal(static_cast<bool>(*get_health.call(player.get()) == 500)));
                    }
                    expect(fatal(static_cast<bool>(*alive.call() == 0)));

                    if (use_msvc) {

                    } else {
                    }
                }};
