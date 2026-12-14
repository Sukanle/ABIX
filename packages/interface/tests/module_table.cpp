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
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.interface_tests_module_table;

import std.compat;

import skl.abix.interface;
import skl.abix.error;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleInstanceId;
using skl::abix::poly::ModuleStatus;
using skl::abix::poly::ModuleTable;
using skl::abix::poly::release_lease;
using skl::abix::poly::try_acquire_lease;

ModuleTable *g_table = nullptr;
ModuleInstanceId g_reentry_id = skl::abix::poly::INVALID_MODULE_INSTANCE;
bool g_reentry_ran = false;
bool g_reentry_allowed = true;

bool host_reentrant_pin(ModuleControl &) {
    g_reentry_ran = true;
    if (auto reservation = g_table->reserve(g_reentry_id)) {
        // A host that does not hold its table lock across the hook lets the
        // lease state machine reject the re-entrant acquire instead of
        // deadlocking on the host lock.
        g_reentry_allowed = try_acquire_lease(*reservation.control());
    } else {
        g_reentry_allowed = false;
    }
    return true;
}

void noop_unpin(ModuleControl &) {}

}   // namespace

UTest case_1049{"module_table.reservation_blocks_unregister_until_dropped", tag{"[module_table][reservation]"}, [] {
                    ModuleTable table;
                    ModuleControl control;
                    control.name = "table-reservation";
                    expect(fatal(static_cast<bool>(table.register_module(control) == ModuleStatus::OK)));

                    {
                        auto reservation = table.reserve(control.id);
                        expect(fatal(static_cast<bool>(reservation)));
                        expect(static_cast<bool>(reservation.control() == &control));
                        // An acquire is still in flight: unregister must report busy even
                        // though no lease exists yet.
                        expect(static_cast<bool>(table.unregister_module(control.id) == ModuleStatus::BUSY));
                        expect(static_cast<bool>(table.find_module(control.id) == &control));
                    }

                    expect(static_cast<bool>(table.unregister_module(control.id) == ModuleStatus::OK));
                    expect(static_cast<bool>(table.find_module(control.id) == nullptr));
                    expect(static_cast<bool>(table.module_count() == 0));
                }};

UTest case_1863{"module_table.reservation_is_move_only_and_releases_once", tag{"[module_table][reservation]"}, [] {
                    ModuleTable table;
                    ModuleControl control;
                    control.name = "table-move";
                    expect(fatal(static_cast<bool>(table.register_module(control) == ModuleStatus::OK)));

                    auto reservation = table.reserve(control.id);
                    expect(fatal(static_cast<bool>(reservation)));
                    auto moved = std::move(reservation);
                    expect(static_cast<bool>(!(reservation)));
                    expect(static_cast<bool>(moved));
                    expect(static_cast<bool>(table.unregister_module(control.id) == ModuleStatus::BUSY));
                    moved.reset();
                    expect(static_cast<bool>(table.unregister_module(control.id) == ModuleStatus::OK));
                }};

UTest case_2439{
    "module_table.reentrant_acquire_from_a_pin_hook_fails_closed", tag{"[module_table][pin][reentrancy]"}, [] {
        ModuleTable table;
        ModuleControl control;
        control.name = "table-reentrant";
        control.pin = &host_reentrant_pin;
        control.unpin = &noop_unpin;

        g_table = &table;
        g_reentry_ran = false;
        g_reentry_allowed = true;

        expect(fatal(static_cast<bool>(table.register_module(control) == ModuleStatus::OK)));
        g_reentry_id = control.id;

        auto reservation = table.reserve(control.id);
        expect(fatal(static_cast<bool>(reservation)));
        expect(static_cast<bool>(try_acquire_lease(*reservation.control())));
        expect(static_cast<bool>(g_reentry_ran));
        expect(static_cast<bool>(!(g_reentry_allowed)));

        expect(static_cast<bool>(release_lease(*reservation.control())));
        reservation.reset();
        expect(static_cast<bool>(table.unregister_module(control.id) == ModuleStatus::OK));
    }};

UTest case_3226{"module_table.unknown_instance_is_not_reservable", tag{"[module_table][reservation]"}, [] {
                    ModuleTable table;
                    auto reservation = table.reserve(skl::abix::poly::INVALID_MODULE_INSTANCE);
                    expect(static_cast<bool>(!(reservation)));
                    expect(static_cast<bool>(table.unregister_module(skl::abix::poly::INVALID_MODULE_INSTANCE)
                                             == ModuleStatus::NOT_REGISTERED));
                }};
