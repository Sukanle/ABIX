/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include <catch2/catch_test_macros.hpp>

#include "SKL/ABIX/Interface/Interface.h"
#include "SKL/ABIX/Runtime/ModuleId.h"

namespace {

using skl::abix::poly::abix_manifest_version;
using skl::abix::poly::module_state;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleManifest;
using skl::abix::poly::ModuleState;
using skl::abix::poly::ModuleStatus;

int destroyed = 0;
void destroy_object(void *object) {
    ++destroyed;
    delete static_cast<int *>(object);
}

ModuleManifest empty_manifest() { return {abix_manifest_version, 1, 0, 0, nullptr, 0, 0, nullptr}; }

// A lifecycle control for an object that lives in the current module. The lease
// is logical (no platform pin hooks), but the owned-ref invariant still holds:
// no lease, no adoption.
void activate(ModuleControl &control, const char *name) {
    control.name = name;
    REQUIRE(skl::abix::poly::activate_module(control));
}

}   // namespace

TEST_CASE("owned handles release through the creator's destroy entry") {
    destroyed = 0;
    ModuleControl control;
    activate(control, "local-owner");
    {
        skl::abix::owner::guard owner =
            skl::abix::owner::guard::adopt(skl::abix::owner::make_owned(new int(7), &destroy_object), control);
        REQUIRE(owner.valid());
        REQUIRE(owner.owns());
        REQUIRE(owner.ownership() == skl::abix::owner::mode::owned);
        REQUIRE(*static_cast<int *>(owner.object()) == 7);
        REQUIRE(owner.leased());
        REQUIRE(owner.safe_to_destroy());
    }
    REQUIRE(destroyed == 1);

    // A default handle is invalid; releasing it is a no-op.
    skl::abix::owner::guard empty;
    REQUIRE_FALSE(empty.valid());
    empty.release();
    empty.release();
    REQUIRE(destroyed == 1);
}

TEST_CASE("releasing twice destroys once") {
    destroyed = 0;
    ModuleControl control;
    activate(control, "local-owner-double-release");
    skl::abix::owner::guard owner =
        skl::abix::owner::guard::adopt(skl::abix::owner::make_owned(new int(1), &destroy_object), control);
    owner.release();
    owner.release();
    REQUIRE(destroyed == 1);
    REQUIRE_FALSE(owner.valid());
    REQUIRE(owner.object() == nullptr);
}

TEST_CASE("borrowed handles are never destroyed by the borrower") {
    destroyed = 0;
    int local = 5;
    {
        skl::abix::owner::guard borrowed = skl::abix::owner::guard::borrow(&local);
        REQUIRE(borrowed.valid());
        REQUIRE_FALSE(borrowed.owns());
        REQUIRE(borrowed.ownership() == skl::abix::owner::mode::borrowed);
    }
    REQUIRE(destroyed == 0);
}

TEST_CASE("copied handles own their independent copy") {
    destroyed = 0;
    ModuleControl control;
    activate(control, "local-copy");
    {
        skl::abix::owner::guard copy =
            skl::abix::owner::guard::adopt(skl::abix::owner::make_copied(new int(9), &destroy_object), control);
        REQUIRE(copy.owns());
        REQUIRE(copy.ownership() == skl::abix::owner::mode::copied);
    }
    REQUIRE(destroyed == 1);
}

TEST_CASE("ownership transfers by move, destroying exactly once") {
    destroyed = 0;
    ModuleControl control;
    activate(control, "local-move");
    skl::abix::owner::guard source =
        skl::abix::owner::guard::adopt(skl::abix::owner::make_owned(new int(3), &destroy_object), control);
    skl::abix::owner::guard destination = std::move(source);
    REQUIRE_FALSE(source.valid());
    REQUIRE(destination.valid());
    destination.release();
    REQUIRE(destroyed == 1);
    REQUIRE_FALSE(destination.valid());
}

TEST_CASE("an owning handle cannot be adopted without a live lease") {
    destroyed = 0;
    ModuleControl control;   // still loading: no lease can be acquired
    const skl::abix::owner::handle raw = skl::abix::owner::make_owned(new int(13), &destroy_object);

    const skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(raw, control);
    REQUIRE_FALSE(owner.valid());
    REQUIRE_FALSE(owner.leased());
    REQUIRE(destroyed == 0);   // adoption failed before taking ownership

    // The caller still owns the raw handle. Release it through the creator's
    // entry (the current module is still loaded in this test).
    raw.destroy(raw.object);
    REQUIRE(destroyed == 1);
}

TEST_CASE("an owning handle cannot outlive its module") {
    ModuleCatalog<> registry;
    ModuleControl control;
    control.name = "unloaded-owner-module";
    control.id = skl::abix::poly::next_module_instance_id();
    REQUIRE(registry.register_module(control, empty_manifest()) == ModuleStatus::ok);
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
    REQUIRE(module_state(control) == ModuleState::unloaded);

    destroyed = 0;
    const skl::abix::owner::handle raw = skl::abix::owner::make_owned(new int(17), &destroy_object, control.id);
    const skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(raw, control);
    REQUIRE_FALSE(owner.valid());
    REQUIRE(destroyed == 0);   // no call into the unloaded module

    raw.destroy(raw.object);
    REQUIRE(destroyed == 1);
}

TEST_CASE("an owned object keeps its module loaded until released") {
    ModuleCatalog<> registry;
    ModuleControl control;
    control.name = "owner-module";
    control.id = skl::abix::poly::next_module_instance_id();
    REQUIRE(registry.register_module(control, empty_manifest()) == ModuleStatus::ok);

    skl::abix::owner::guard owner =
        skl::abix::owner::guard::adopt(skl::abix::owner::make_owned(new int(11), &destroy_object, control.id), control);
    REQUIRE(owner.valid());
    REQUIRE(owner.leased());
    // While the object is alive, its creating module cannot unload.
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::busy);
    REQUIRE(module_state(control) == ModuleState::draining);

    destroyed = 0;
    owner.release();
    REQUIRE(destroyed == 1);
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
    REQUIRE(module_state(control) == ModuleState::unloaded);
}
