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

export module skl.abix.test.model_tests_compatibility;

import std.compat;

import skl.abix.model;
import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::model::CompatResult;
using skl::abix::model::LayoutContext;
using skl::abix::model::StructuralField;
using skl::abix::model::StructuralLayout;
using skl::abix::model::TypeId;
using skl::abix::model::TypeLayout;

using skl::abix::model::abi_signature_hash;
using skl::abix::model::canonical_layout_domain;
using skl::abix::model::canonical_layout_hash;
using skl::abix::model::canonical_type_id;
using skl::abix::model::compare;
using skl::abix::model::encode_canonical_layout;
using skl::abix::model::same_hash;

namespace {

constexpr StructuralLayout layout_of(uint32_t kind, uint32_t size, uint32_t align, uint32_t field_count,
    uint32_t array_count = 0, uint32_t primitive_abi = 0) {
    return {kind, primitive_abi, size, align, array_count, field_count};
}

}   // namespace

UTest case_292{"type, layout and ABI signature hashes are domain separated", tag{""}, [] {
                   constexpr auto type = canonical_type_id("Foo");
                   constexpr LayoutContext context{0, 0, 0, 0};
                   // kind 2 == record in AMC's TypeKind.
                   constexpr auto layout = layout_of(2, 16, 8, 0);
                   constexpr auto first_layout = canonical_layout_hash(context, layout);
                   constexpr auto second_layout = canonical_layout_hash(context, layout);
                   constexpr auto signature = abi_signature_hash(type, nullptr, 0, 0);

                   expect(fatal(static_cast<bool>(!same_hash(type, first_layout))));
                   // CLE v2 is structural: the nominal TypeID is not part of the layout.
                   expect(fatal(static_cast<bool>(same_hash(first_layout, second_layout))));
                   expect(fatal(static_cast<bool>(!same_hash(type, signature))));
                   expect(fatal(static_cast<bool>(!same_hash(first_layout, signature))));
               }};

UTest case_1214{"layout and ABI signature digests react to their own inputs", tag{""}, [] {
                    constexpr auto type = canonical_type_id("Foo");
                    constexpr LayoutContext context{0, 0, 0, 0};
                    constexpr auto layout = layout_of(2, 16, 8, 0);
                    constexpr auto wider = layout_of(2, 32, 8, 0);
                    expect(fatal(static_cast<bool>(
                        !same_hash(canonical_layout_hash(context, layout), canonical_layout_hash(context, wider)))));

                    // Integer vs floating point of the same width/alignment must not collapse.
                    constexpr auto integer = layout_of(0, 4, 4, 0, 0, 0X0004010C);
                    constexpr auto floating = layout_of(0, 4, 4, 0, 0, 0X0004010E);
                    expect(fatal(static_cast<bool>(!same_hash(
                        canonical_layout_hash(context, integer), canonical_layout_hash(context, floating)))));

                    constexpr TypeId parameter{0X11, 0X22};
                    constexpr auto cdecl_sig = abi_signature_hash(type, &parameter, 1, 1);
                    constexpr auto stdcall_sig = abi_signature_hash(type, &parameter, 1, 2);
                    expect(fatal(static_cast<bool>(!same_hash(cdecl_sig, stdcall_sig))));
                }};

UTest case_2401{
    "canonical layout encoding is deterministic, structural and target aware", tag{""}, [] {
        constexpr LayoutContext context{1, 1, 1, 1};
        constexpr auto layout = layout_of(2, 8, 4, 2);
        constexpr StructuralField fields[] = {
            {{0X33, 0X44}, 0, 0},
            {{0X55, 0X66}, 4, 0},
        };
        constexpr auto baseline = canonical_layout_hash(context, layout, fields);
        expect(fatal(static_cast<bool>(same_hash(baseline, canonical_layout_hash(context, layout, fields)))));

        // Field names are not part of StructuralField; visibility is masked out.
        constexpr StructuralField other_visibility[] = {
            {{0X33, 0X44}, 0,       0},
            {{0X55, 0X66}, 4, 2U << 8},
        };
        expect(fatal(static_cast<bool>(same_hash(baseline, canonical_layout_hash(context, layout, other_visibility)))));

        uint8_t buffer[128] = {};
        const size_t encoded = encode_canonical_layout(context, layout, fields, buffer, sizeof(buffer));
        // magic 8 + version 2 + target 16 + structural header 24 + 2 * 24.
        expect(fatal(static_cast<bool>(encoded == 50 + 2 * 24)));
        expect(fatal(static_cast<bool>(
            same_hash(baseline, skl::abix::utils::canonical_hash(
                                    reinterpret_cast<const char *>(buffer), encoded, canonical_layout_domain)))));

        constexpr LayoutContext other_target{2, 1, 1, 1};
        expect(fatal(static_cast<bool>(!same_hash(baseline, canonical_layout_hash(other_target, layout, fields)))));

        constexpr StructuralField moved[] = {
            {{0X33, 0X44}, 0, 0},
            {{0X55, 0X66}, 8, 0},
        };
        expect(fatal(static_cast<bool>(!same_hash(baseline, canonical_layout_hash(context, layout, moved)))));
    }};

UTest case_4028{
    "CLE v2 samples: structural, nested, bitfield, inheritance, union, array and targets", tag{""}, [] {
        constexpr LayoutContext target_a{1, 1, 1, 1};
        constexpr LayoutContext target_b{2, 2, 2, 2};
        constexpr uint32_t record_kind = 2;
        constexpr uint32_t array_kind = 4;
        constexpr uint32_t bitfield = 1U << 0;
        constexpr uint32_t base_flag = 1U << 1;
        constexpr uint32_t visibility_private = 2U << 8;

        // Equal layout, different names: CLE v2 does not carry the TypeID.
        constexpr auto empty = layout_of(record_kind, 1, 1, 0);
        constexpr auto empty_hash = canonical_layout_hash(target_a, empty);
        expect(fatal(static_cast<bool>(same_hash(empty_hash, canonical_layout_hash(target_a, empty)))));
        expect(fatal(static_cast<bool>(!same_hash(empty_hash, canonical_layout_hash(target_b, empty)))));

        // Nested record: the field carries its own structural layout hash.
        constexpr StructuralLayout nested_layout = layout_of(record_kind, 8, 8, 1);
        constexpr StructuralField nested_field[] = {
            {{0X30, 0X40}, 0, 0}
        };
        constexpr StructuralField other_nested[] = {
            {{0X70, 0X80}, 0, 0}
        };
        constexpr auto nested_hash = canonical_layout_hash(target_a, nested_layout, nested_field);
        expect(fatal(
            static_cast<bool>(same_hash(nested_hash, canonical_layout_hash(target_a, nested_layout, nested_field)))));
        expect(fatal(
            static_cast<bool>(!same_hash(nested_hash, canonical_layout_hash(target_a, nested_layout, other_nested)))));

        // Bitfields: the packed bit width is layout; visibility is not.
        constexpr auto bit_layout = layout_of(record_kind, 4, 4, 1);
        constexpr StructuralField bit4[] = {
            {{0X70, 0X80}, 0, bitfield | (4U << 24)}
        };
        constexpr StructuralField bit8[] = {
            {{0X70, 0X80}, 0, bitfield | (8U << 24)}
        };
        constexpr StructuralField bit8_private[] = {
            {{0X70, 0X80}, 0, bitfield | (8U << 24) | visibility_private}
        };
        constexpr auto bit4_hash = canonical_layout_hash(target_a, bit_layout, bit4);
        constexpr auto bit8_hash = canonical_layout_hash(target_a, bit_layout, bit8);
        expect(fatal(static_cast<bool>(!same_hash(bit4_hash, bit8_hash))));
        expect(
            fatal(static_cast<bool>(same_hash(bit8_hash, canonical_layout_hash(target_a, bit_layout, bit8_private)))));

        // Inheritance: a base entry is marked and its offset is layout.
        constexpr auto derived = layout_of(record_kind, 16, 8, 1);
        constexpr StructuralField base_at_0[] = {
            {{0X50, 0X60}, 0, base_flag}
        };
        constexpr StructuralField base_at_8[] = {
            {{0X50, 0X60}, 8, base_flag}
        };
        expect(fatal(static_cast<bool>(!same_hash(canonical_layout_hash(target_a, derived, base_at_0),
            canonical_layout_hash(target_a, derived, base_at_8)))));

        // Union: two members sharing offset 0; moving one member is a different layout.
        constexpr auto union_layout = layout_of(record_kind, 8, 8, 2);
        constexpr StructuralField union_fields[] = {
            {{0X70, 0X80}, 0, 0},
            {{0X90, 0XA0}, 0, 0}
        };
        constexpr StructuralField struct_fields[] = {
            {{0X70, 0X80}, 0, 0},
            {{0X90, 0XA0}, 4, 0}
        };
        expect(fatal(static_cast<bool>(!same_hash(canonical_layout_hash(target_a, union_layout, union_fields),
            canonical_layout_hash(target_a, union_layout, struct_fields)))));

        // Array: equal structural descriptor is equal; array length is layout.
        constexpr auto array4 = layout_of(array_kind, 32, 8, 0, 4);
        constexpr auto array3 = layout_of(array_kind, 24, 8, 0, 3);
        expect(fatal(static_cast<bool>(
            same_hash(canonical_layout_hash(target_a, array4), canonical_layout_hash(target_a, array4)))));
        expect(fatal(static_cast<bool>(
            !same_hash(canonical_layout_hash(target_a, array4), canonical_layout_hash(target_a, array3)))));
    }};

UTest case_7916{
    "compatibility distinguishes identity, layout and mapped changes", tag{""}, [] {
        constexpr TypeId first{1, 2};
        constexpr TypeId second{3, 4};
        constexpr TypeLayout same{
            8, 8, 0, 0, {5, 6}
        };
        constexpr TypeLayout changed{
            16, 8, 0, 0, {7, 8}
        };

        expect(fatal(static_cast<bool>(compare(first, same, first, same) == CompatResult::IDENTICAL)));
        expect(fatal(static_cast<bool>(compare(first, same, second, same) == CompatResult::LAYOUT_COMPATIBLE)));
        expect(fatal(static_cast<bool>(compare(first, changed, second, same) == CompatResult::INCOMPATIBLE)));
        expect(fatal(static_cast<bool>(compare(first, changed, second, same, true) == CompatResult::MAP_COMPATIBLE)));
    }};
