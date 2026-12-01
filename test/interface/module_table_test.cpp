/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include "test_common.hpp"

#include "SKL/ABIX/Interface/ModuleTable.h"

namespace {

using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleInstanceId;
using skl::abix::poly::ModuleStatus;
using skl::abix::poly::ModuleTable;
using skl::abix::poly::release_lease;
using skl::abix::poly::try_acquire_lease;

ModuleTable *g_table = nullptr;
ModuleInstanceId g_reentry_id = skl::abix::poly::invalid_module_instance;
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

TEST_CASE("module_table.reservation_blocks_unregister_until_dropped", "[module_table][reservation]") {
    ModuleTable table;
    ModuleControl control;
    control.name = "table-reservation";
    REQUIRE(table.register_module(control) == ModuleStatus::ok);

    {
        auto reservation = table.reserve(control.id);
        REQUIRE(reservation);
        CHECK(reservation.control() == &control);
        // An acquire is still in flight: unregister must report busy even
        // though no lease exists yet.
        CHECK(table.unregister_module(control.id) == ModuleStatus::busy);
        CHECK(table.find_module(control.id) == &control);
    }

    CHECK(table.unregister_module(control.id) == ModuleStatus::ok);
    CHECK(table.find_module(control.id) == nullptr);
    CHECK(table.module_count() == 0);
}

TEST_CASE("module_table.reservation_is_move_only_and_releases_once", "[module_table][reservation]") {
    ModuleTable table;
    ModuleControl control;
    control.name = "table-move";
    REQUIRE(table.register_module(control) == ModuleStatus::ok);

    auto reservation = table.reserve(control.id);
    REQUIRE(reservation);
    auto moved = std::move(reservation);
    CHECK_FALSE(reservation);
    CHECK(moved);
    CHECK(table.unregister_module(control.id) == ModuleStatus::busy);
    moved.reset();
    CHECK(table.unregister_module(control.id) == ModuleStatus::ok);
}

TEST_CASE("module_table.reentrant_acquire_from_a_pin_hook_fails_closed", "[module_table][pin][reentrancy]") {
    ModuleTable table;
    ModuleControl control;
    control.name = "table-reentrant";
    control.pin = &host_reentrant_pin;
    control.unpin = &noop_unpin;

    g_table = &table;
    g_reentry_ran = false;
    g_reentry_allowed = true;

    REQUIRE(table.register_module(control) == ModuleStatus::ok);
    g_reentry_id = control.id;

    auto reservation = table.reserve(control.id);
    REQUIRE(reservation);
    CHECK(try_acquire_lease(*reservation.control()));
    CHECK(g_reentry_ran);
    CHECK_FALSE(g_reentry_allowed);

    CHECK(release_lease(*reservation.control()));
    reservation.reset();
    CHECK(table.unregister_module(control.id) == ModuleStatus::ok);
}

TEST_CASE("module_table.unknown_instance_is_not_reservable", "[module_table][reservation]") {
    ModuleTable table;
    auto reservation = table.reserve(skl::abix::poly::invalid_module_instance);
    CHECK_FALSE(reservation);
    CHECK(table.unregister_module(skl::abix::poly::invalid_module_instance) == ModuleStatus::not_registered);
}
