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

export module skl.abix.test.interface_tests_owner_abi;

import std.compat;

import skl.abix.interface;
import skl.abix.conf;
import skl.abix.error;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

using skl::abix::MANIFEST_VERSION;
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

ModuleManifest empty_manifest() { return {skl::abix::MANIFEST_VERSION, 1, 0, 0, nullptr, 0, 0, nullptr}; }

// A lifecycle control for an object that lives in the current module. The lease
// is logical (no platform pin hooks), but the owned-ref invariant still holds:
// no lease, no adoption.
void activate(ModuleControl &control, const char *name) {
    control.name = name;
    expect(fatal(static_cast<bool>(skl::abix::poly::activate_module(control))));
}

}   // namespace

UTest case_965{"owned handles release through the creator's destroy entry", tag{""}, [] {
                   destroyed = 0;
                   ModuleControl control;
                   activate(control, "local-owner");
                   {
                       skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(
                           skl::abix::owner::make_owned(new int(7), &destroy_object), control);
                       expect(fatal(static_cast<bool>(owner.valid())));
                       expect(fatal(static_cast<bool>(owner.owns())));
                       expect(fatal(static_cast<bool>(owner.ownership() == skl::abix::owner::Mode::OWNED)));
                       expect(fatal(static_cast<bool>(*static_cast<int *>(owner.object()) == 7)));
                       expect(fatal(static_cast<bool>(owner.leased())));
                       expect(fatal(static_cast<bool>(owner.safe_to_destroy())));
                   }
                   expect(fatal(static_cast<bool>(destroyed == 1)));

                   // A default handle is invalid; releasing it is a no-op.
                   skl::abix::owner::guard empty;
                   expect(fatal(static_cast<bool>(!(empty.valid()))));
                   empty.release();
                   empty.release();
                   expect(fatal(static_cast<bool>(destroyed == 1)));
               }};

UTest case_1786{"releasing twice destroys once", tag{""}, [] {
                    destroyed = 0;
                    ModuleControl control;
                    activate(control, "local-owner-double-release");
                    skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(
                        skl::abix::owner::make_owned(new int(1), &destroy_object), control);
                    owner.release();
                    owner.release();
                    expect(fatal(static_cast<bool>(destroyed == 1)));
                    expect(fatal(static_cast<bool>(!(owner.valid()))));
                    expect(fatal(static_cast<bool>(owner.object() == nullptr)));
                }};

UTest case_2222{"borrowed handles are never destroyed by the borrower", tag{""}, [] {
                    destroyed = 0;
                    int local = 5;
                    {
                        skl::abix::owner::guard borrowed = skl::abix::owner::guard::borrow(&local);
                        expect(fatal(static_cast<bool>(borrowed.valid())));
                        expect(fatal(static_cast<bool>(!(borrowed.owns()))));
                        expect(fatal(static_cast<bool>(borrowed.ownership() == skl::abix::owner::Mode::BORROWED)));
                    }
                    expect(fatal(static_cast<bool>(destroyed == 0)));
                }};

UTest case_2606{"copied handles own their independent copy", tag{""}, [] {
                    destroyed = 0;
                    ModuleControl control;
                    activate(control, "local-copy");
                    {
                        skl::abix::owner::guard copy = skl::abix::owner::guard::adopt(
                            skl::abix::owner::make_copied(new int(9), &destroy_object), control);
                        expect(fatal(static_cast<bool>(copy.owns())));
                        expect(fatal(static_cast<bool>(copy.ownership() == skl::abix::owner::Mode::COPIED)));
                    }
                    expect(fatal(static_cast<bool>(destroyed == 1)));
                }};

UTest case_3041{"ownership transfers by move, destroying exactly once", tag{""}, [] {
                    destroyed = 0;
                    ModuleControl control;
                    activate(control, "local-move");
                    skl::abix::owner::guard source = skl::abix::owner::guard::adopt(
                        skl::abix::owner::make_owned(new int(3), &destroy_object), control);
                    skl::abix::owner::guard destination = std::move(source);
                    expect(fatal(static_cast<bool>(!(source.valid()))));
                    expect(fatal(static_cast<bool>(destination.valid())));
                    destination.release();
                    expect(fatal(static_cast<bool>(destroyed == 1)));
                    expect(fatal(static_cast<bool>(!(destination.valid()))));
                }};

UTest case_3566{"an owning handle cannot be adopted without a live lease", tag{""}, [] {
                    destroyed = 0;
                    ModuleControl control;   // still loading: no lease can be acquired
                    const skl::abix::owner::Handle raw = skl::abix::owner::make_owned(new int(13), &destroy_object);

                    const skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(raw, control);
                    expect(fatal(static_cast<bool>(!(owner.valid()))));
                    expect(fatal(static_cast<bool>(!(owner.leased()))));
                    expect(fatal(static_cast<bool>(destroyed == 0)));   // adoption failed before taking ownership

                    // The caller still owns the raw handle. Release it through the creator's
                    // entry (the current module is still loaded in this test).
                    raw.destroy(raw.object);
                    expect(fatal(static_cast<bool>(destroyed == 1)));
                }};

UTest case_4265{
    "an owning handle cannot outlive its module", tag{""}, [] {
        ModuleCatalog<> registry;
        ModuleControl control;
        control.name = "unloaded-owner-module";
        control.id = skl::abix::poly::next_module_instance_id();
        expect(fatal(static_cast<bool>(registry.register_module(control, empty_manifest()) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(module_state(control) == ModuleState::UNLOADED)));

        destroyed = 0;
        const skl::abix::owner::Handle raw = skl::abix::owner::make_owned(new int(17), &destroy_object, control.id);
        const skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(raw, control);
        expect(fatal(static_cast<bool>(!(owner.valid()))));
        expect(fatal(static_cast<bool>(destroyed == 0)));   // no call into the unloaded module

        raw.destroy(raw.object);
        expect(fatal(static_cast<bool>(destroyed == 1)));
    }};

UTest case_5089{
    "an owned object keeps its module loaded until released", tag{""}, [] {
        ModuleCatalog<> registry;
        ModuleControl control;
        control.name = "owner-module";
        control.id = skl::abix::poly::next_module_instance_id();
        expect(fatal(static_cast<bool>(registry.register_module(control, empty_manifest()) == ModuleStatus::OK)));

        skl::abix::owner::guard owner = skl::abix::owner::guard::adopt(
            skl::abix::owner::make_owned(new int(11), &destroy_object, control.id), control);
        expect(fatal(static_cast<bool>(owner.valid())));
        expect(fatal(static_cast<bool>(owner.leased())));
        // While the object is alive, its creating module cannot unload.
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::BUSY)));
        expect(fatal(static_cast<bool>(module_state(control) == ModuleState::DRAINING)));

        destroyed = 0;
        owner.release();
        expect(fatal(static_cast<bool>(destroyed == 1)));
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(module_state(control) == ModuleState::UNLOADED)));
    }};
