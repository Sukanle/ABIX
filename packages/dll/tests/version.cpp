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

export module skl.abix.test.dll_tests_version;

import std.compat;

import skl.abix.dll;
import skl.abix.conf;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;
using abix::test::PlayerPublic;

using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::dll::UniquePtr;

using skl::abix::version_number;

UTest case_1{"7.version_evolution", tag{"[version][prompt7]"}, [] {
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("version_dll").c_str()))));

                 auto v1 = Function<void(const char *)>(lib, "log", version_number(1, 0, 0));
                 expect(fatal(static_cast<bool>(v1.valid())));
                 expect(static_cast<bool>(v1.call("hello v1").ok()));
                 auto lastmsg = Function<const char *()>(lib, "get_last_msg");
                 auto level1 = Function<int()>(lib, "get_last_level");
                 expect(fatal(static_cast<bool>(strcmp(*lastmsg.call(), "hello v1") == 0)));
                 expect(fatal(static_cast<bool>(*level1.call() == 0)));

                 auto v2 = Function<void(const char *, int)>(lib, "log", version_number(2, 0, 0));
                 expect(fatal(static_cast<bool>(v2.valid())));
                 expect(static_cast<bool>(v2.call("hello v2", 7).ok()));
                 expect(fatal(static_cast<bool>(*level1.call() == 7)));
                 expect(fatal(static_cast<bool>(strcmp(*lastmsg.call(), "hello v2") == 0)));
             }};

UTest case_1240{"18.version_evolution_guard", tag{"[closed][prompt18]"}, [] {
                    Object lib_v1;
                    expect(fatal(static_cast<bool>(lib_v1.load(dll_path("closed_dll").c_str()))));
                    auto type_hash_v1 = Function<uint64_t()>(lib_v1, "player_type_hash");
                    expect(fatal(static_cast<bool>(type_hash_v1.valid())));
                    expect(fatal(static_cast<bool>(*type_hash_v1.call() == 0X1234ABCDULL)));

                    Object lib_v2;
                    if (!lib_v2.load(dll_path("closed_dll_v2").c_str())) {
                        (void)0 /* WARN: "missing closed_dll_v2, skip version evolution test." */;
                        return;
                    }

                    auto type_hash_v2 = Function<uint64_t()>(lib_v2, "player_type_hash");
                    auto offset_health_v2 = Function<int()>(lib_v2, "player_offset_health");
                    expect(fatal(static_cast<bool>(type_hash_v2.valid())));
                    expect(fatal(static_cast<bool>(offset_health_v2.valid())));

                    uint64_t v2_hash = *type_hash_v2.call();
                    expect(fatal(static_cast<bool>(v2_hash == 0X5678EF90ULL)));
                    expect(fatal(static_cast<bool>(v2_hash != 0X1234ABCDULL)));

                    int v2_health_off = *offset_health_v2.call();
                    expect(fatal(static_cast<bool>(v2_health_off == 24)));
                    expect(fatal(static_cast<bool>(v2_health_off != (int)offsetof(PlayerPublic, health))));

                    constexpr uint64_t CONSUMER_EXPECTED_HASH = 0X1234ABCDULL;
                    if (v2_hash != CONSUMER_EXPECTED_HASH) {}

                    auto create_v2 = Function<Player *(uint64_t)>(lib_v2, "create_player");
                    auto destroy_v2 = Function<void(Player *)>(lib_v2, "destroy_player");
                    auto get_health_v2 = Function<int(Player *)>(lib_v2, "player_get_health");
                    auto alive_v2 = Function<int()>(lib_v2, "player_alive");

                    expect(fatal(static_cast<bool>(create_v2.valid())));
                    expect(fatal(static_cast<bool>(*alive_v2.call() == 0)));

                    {
                        UniquePtr<Player> p(*create_v2.call(1), destroy_v2.raw().fn);
                        expect(fatal(static_cast<bool>((bool)p)));
                        int health_by_fn = *get_health_v2.call(p.get());
                        expect(fatal(static_cast<bool>(health_by_fn == 200)));
                    }
                    expect(fatal(static_cast<bool>(*alive_v2.call() == 0)));
                }};
