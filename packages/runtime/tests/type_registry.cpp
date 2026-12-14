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

export module skl.abix.test.runtime_tests_type_registry;

import skl.abix.runtime;
import skl.abix.conf;
import skl.abix.utils;
import skl.abix.model;
import skl.abix.metadata;
import std.compat;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

UTest case_2{
    "bootstrap records are promoted into the single-thread registry", tag{""}, [] {
        const skl::abix::model::TypeDesc desc{
            {0X11, 0X22},
            0, 0, 0
        };
        const skl::abix::model::TypeLayout layout{
            sizeof(uint64_t), alignof(uint64_t), 0, 0, {0X33, 0X44}
        };
        const skl::abix::metadata::Bootstrap metadata{&desc, &layout};
        const skl::abix::model::BootRecord record{0X1234, sizeof(desc), alignof(skl::abix::model::TypeDesc), &metadata};
        skl::abix::metadata::TypeRegistry<2> registry;
        const skl::abix::model::BootImage image{&record, 1, skl::abix::BOOTSTRAP_FORMAT_VERSION,
            skl::abix::BOOTSTRAP_LITTLE_ENDIAN, skl::abix::metadata::TypeRegistry<2>::consume_bootstrap, &registry};

        expect(fatal(static_cast<bool>(skl::abix::model::abix_bootstrap(image) == skl::abix::model::BootStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));
        const auto *entry = registry.find_by_id(desc.id);
        expect(fatal(static_cast<bool>(entry != nullptr)));
        expect(fatal(static_cast<bool>(entry->layout == &layout)));
        expect(fatal(static_cast<bool>(entry->bootstrap_hash == 0X1234)));
    }};

UTest case_943{"metadata registry validates descriptors and classifies shared types", tag{""}, [] {
                   const skl::abix::model::TypeDesc desc{
                       {1, 0},
                       0, 0, 0
                   };
                   const skl::abix::model::TypeLayout layout{
                       4, 4, 0, 0, {1, 0}
                   };
                   const skl::abix::model::TypeLayout conflicting{
                       8, 8, 0, 0, {2, 0}
                   };
                   skl::abix::metadata::TypeRegistry<2> registry;

                   expect(fatal(static_cast<bool>(
                       registry.register_type(&desc, &layout) == skl::abix::metadata::RegisterStatus::OK)));
                   // Same TypeID + same LayoutHash: a compatible shared type, deduplicated.
                   expect(fatal(static_cast<bool>(registry.register_type(&desc, &layout)
                                                  == skl::abix::metadata::RegisterStatus::ALREADY_REGISTERED)));
                   // Same TypeID + different LayoutHash: Boundary #1 ABI conflict.
                   expect(fatal(static_cast<bool>(registry.register_type(&desc, &conflicting)
                                                  == skl::abix::metadata::RegisterStatus::LAYOUT_CONFLICT)));
                   expect(fatal(static_cast<bool>(registry.register_type(nullptr, &layout)
                                                  == skl::abix::metadata::RegisterStatus::INVALID_DESCRIPTOR)));
                   expect(fatal(static_cast<bool>(registry.size() == 1)));
               }};

UTest case_1891{
    "registry bootstraps metadata describing its own entry format", tag{""}, [] {
        skl::abix::metadata::TypeRegistry<4> registry;

        expect(fatal(static_cast<bool>(registry.bootstrap_self() == skl::abix::model::BootStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.at(0) != nullptr)));
        expect(fatal(static_cast<bool>(registry.at(1) != nullptr)));
        expect(fatal(static_cast<bool>(registry.at(0)->layout->size == sizeof(skl::abix::metadata::RegistryEntry))));
    }};

UTest case_2302{
    "runtime registry bridges generated descriptors atomically", tag{""}, [] {
        constexpr skl::abix::model::TypeId int_id{0X11, 0X22};
        constexpr skl::abix::model::TypeId foo_id{0X33, 0X44};
        static const skl::abix::metadata::FieldDescriptor fields[] = {
            {int_id, 0, 0},
        };
        static const skl::abix::metadata::TypeDescriptor types[] = {
            {nullptr, int_id, {0X51, 0X61}, 0, 4, 4, 0},
            { fields, foo_id, {0X71, 0X81}, 0, 4, 4, 1},
        };
        // Canonical TypeDesc/TypeLayout — the one ABI truth.
        // Must be consistent with the runtime projection above.
        static const skl::abix::model::TypeDesc canonical_types[] = {
            {int_id, 0, 0, 0},
            {foo_id, 0, 0, 1},
        };
        static const skl::abix::model::TypeLayout canonical_layouts[] = {
            {4, 4, 0, 0, {0X51, 0X61}},
            {4, 4, 0, 1, {0X71, 0X81}},
        };
        static const skl::abix::metadata::ModuleDescriptor module{
            "bridge", "1", types, canonical_types, canonical_layouts, 2, 0, nullptr, nullptr, 0};

        skl::abix::runtime::TypeRegistry<4> registry;
        expect(fatal(static_cast<bool>(registry.register_module(module) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.find_by_id(foo_id) != nullptr)));
        // Verify the canonical TypeLayout is used directly (not reconstructed).
        expect(fatal(static_cast<bool>(registry.find_by_id(foo_id)->layout == &canonical_layouts[1])));
        expect(fatal(static_cast<bool>(
            registry.find_by_id(foo_id)->layout->layout_hash == skl::abix::utils::Hash128{0X71, 0X81})));
        expect(fatal(static_cast<bool>(registry.canonical().find_by_id(foo_id) != nullptr)));
        // Verify the canonical TypeDesc is imported directly.
        expect(fatal(static_cast<bool>(registry.find_by_id(foo_id)->canonical == &canonical_types[1])));

        // Re-registering a module whose type ids and layouts match is a no-op:
        // the shared types are deduplicated rather than rejected.
        expect(fatal(static_cast<bool>(registry.register_module(module) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.validate() == skl::abix::runtime::RegisterStatus::OK)));
    }};

UTest case_4240{
    "runtime registry validates shared type ids across modules", tag{""}, [] {
        constexpr skl::abix::model::TypeId shared_id{0X10, 0X20};

        static const skl::abix::metadata::TypeDescriptor a_types[] = {
            {nullptr, shared_id, {0XA1, 0XA2}, 0, 4, 4, 0},
        };
        static const skl::abix::model::TypeDesc a_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout a_layouts[] = {
            {4, 4, 0, 0, {0XA1, 0XA2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_a{
            "a", "1", a_types, a_canonical, a_layouts, 1, 0, nullptr, nullptr, 0};

        // Module B shares the exact same type identity and layout.
        static const skl::abix::metadata::TypeDescriptor b_types[] = {
            {nullptr, shared_id, {0XA1, 0XA2}, 0, 4, 4, 0},
        };
        static const skl::abix::model::TypeDesc b_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout b_layouts[] = {
            {4, 4, 0, 0, {0XA1, 0XA2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_b{
            "b", "1", b_types, b_canonical, b_layouts, 1, 0, nullptr, nullptr, 0};

        // Module C claims the same TypeID with a different LayoutHash.
        static const skl::abix::metadata::TypeDescriptor c_types[] = {
            {nullptr, shared_id, {0XB1, 0XB2}, 0, 8, 8, 0},
        };
        static const skl::abix::model::TypeDesc c_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout c_layouts[] = {
            {8, 8, 0, 0, {0XB1, 0XB2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_c{
            "c", "1", c_types, c_canonical, c_layouts, 1, 0, nullptr, nullptr, 0};

        skl::abix::runtime::TypeRegistry<4> registry;
        expect(fatal(static_cast<bool>(registry.register_module(module_a) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));

        expect(fatal(static_cast<bool>(registry.check_module(module_b) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.register_module(module_b) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));   // shared type, not a second entry
        expect(fatal(static_cast<bool>(registry.find_by_id(shared_id)->layout == &a_layouts[0])));

        expect(fatal(
            static_cast<bool>(registry.check_module(module_c) == skl::abix::runtime::RegisterStatus::LAYOUT_CONFLICT)));
        expect(fatal(static_cast<bool>(
            registry.register_module(module_c) == skl::abix::runtime::RegisterStatus::LAYOUT_CONFLICT)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));
        expect(fatal(static_cast<bool>(registry.find_by_id(shared_id)->layout == &a_layouts[0])));
        expect(fatal(static_cast<bool>(registry.validate() == skl::abix::runtime::RegisterStatus::OK)));
    }};

UTest case_6638{
    "runtime registry dispatches a TypeID across module versions", tag{""}, [] {
        constexpr skl::abix::model::TypeId shared_id{0X0A, 0X0B};

        // Version 1: a 4-byte type. Version 2: the same TypeID grew to 8 bytes.
        static const skl::abix::metadata::TypeDescriptor v1_types[] = {
            {nullptr, shared_id, {0XC1, 0XC2}, 0, 4, 4, 0},
        };
        static const skl::abix::model::TypeDesc v1_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout v1_layouts[] = {
            {4, 4, 0, 0, {0XC1, 0XC2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_v1{
            "pkg", "1", v1_types, v1_canonical, v1_layouts, 1, 0, nullptr, nullptr, 0};

        static const skl::abix::metadata::TypeDescriptor v2_types[] = {
            {nullptr, shared_id, {0XD1, 0XD2}, 0, 8, 8, 0},
        };
        static const skl::abix::model::TypeDesc v2_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout v2_layouts[] = {
            {8, 8, 0, 0, {0XD1, 0XD2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_v2{
            "pkg", "2", v2_types, v2_canonical, v2_layouts, 1, 0, nullptr, nullptr, 0};

        // A second claim on version 2 with a different layout stays a conflict.
        static const skl::abix::metadata::TypeDescriptor v2b_types[] = {
            {nullptr, shared_id, {0XE1, 0XE2}, 0, 16, 16, 0},
        };
        static const skl::abix::model::TypeDesc v2b_canonical[] = {
            {shared_id, 0, 0, 0}
        };
        static const skl::abix::model::TypeLayout v2b_layouts[] = {
            {16, 16, 0, 0, {0XE1, 0XE2}}
        };
        static const skl::abix::metadata::ModuleDescriptor module_v2b{
            "pkg", "2", v2b_types, v2b_canonical, v2b_layouts, 1, 0, nullptr, nullptr, 0};

        expect(fatal(static_cast<bool>(skl::abix::runtime::TypeRegistry<4>::parse_version("1.0") == 1)));
        expect(fatal(static_cast<bool>(skl::abix::runtime::TypeRegistry<4>::module_version(module_v2) == 2)));

        skl::abix::runtime::TypeRegistry<4> registry;
        expect(fatal(static_cast<bool>(registry.register_module(module_v1) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));
        expect(fatal(static_cast<bool>(registry.find_type(shared_id, 1)->layout == &v1_layouts[0])));
        expect(fatal(static_cast<bool>(registry.find_type(shared_id, 2) == nullptr)));

        // Same TypeID under a newer version coexists instead of conflicting.
        expect(fatal(static_cast<bool>(registry.check_module(module_v2) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.register_module(module_v2) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.find_type(shared_id, 1)->layout == &v1_layouts[0])));
        expect(fatal(static_cast<bool>(registry.find_type(shared_id, 2)->layout == &v2_layouts[0])));
        // Unversioned lookup resolves to the newest version.
        expect(fatal(static_cast<bool>(registry.find_by_id(shared_id) == registry.find_type(shared_id, 2))));

        // Re-registering version 1 is a no-op; version 2 stays intact.
        expect(fatal(static_cast<bool>(registry.register_module(module_v1) == skl::abix::runtime::RegisterStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.find_by_id(shared_id)->layout == &v2_layouts[0])));

        expect(fatal(static_cast<bool>(
            registry.register_module(module_v2b) == skl::abix::runtime::RegisterStatus::LAYOUT_CONFLICT)));
        expect(fatal(static_cast<bool>(registry.size() == 2)));
        expect(fatal(static_cast<bool>(registry.validate() == skl::abix::runtime::RegisterStatus::OK)));
    }};

UTest case_9720{"runtime registry rejects unknown references without partial registration", tag{""}, [] {
                    constexpr skl::abix::model::TypeId foo_id{0X33, 0X44};
                    constexpr skl::abix::model::TypeId missing_id{0X55, 0X66};
                    static const skl::abix::metadata::FieldDescriptor fields[] = {
                        {missing_id, 0, 0},
                    };
                    static const skl::abix::metadata::TypeDescriptor type{
                        fields, foo_id, {0X71, 0X81},
                          0, 4, 4, 1
                    };
                    static const skl::abix::model::TypeDesc canonical_types[] = {
                        {foo_id, 0, 0, 0},
                    };
                    static const skl::abix::model::TypeLayout canonical_layouts[] = {
                        {4, 4, 0, 1, {0X71, 0X81}},
                    };
                    static const skl::abix::metadata::ModuleDescriptor module{
                        "invalid", "1", &type, canonical_types, canonical_layouts, 1, 0, nullptr, nullptr, 0};

                    skl::abix::runtime::TypeRegistry<4> registry;
                    expect(fatal(static_cast<bool>(registry.register_module(module)
                                                   == skl::abix::runtime::RegisterStatus::UNKNOWN_TYPE_REFERENCE)));
                    expect(fatal(static_cast<bool>(registry.size() == 0)));
                }};
