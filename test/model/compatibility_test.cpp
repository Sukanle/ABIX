#include <catch2/catch_test_macros.hpp>

#include "SKL/ABIX/Model/Compat.h"

namespace {

constexpr skl::abix::model::StructuralLayout layout_of(uint32_t kind, uint32_t size, uint32_t align,
    uint32_t field_count, uint32_t array_count = 0, uint32_t primitive_abi = 0) {
    return {kind, primitive_abi, size, align, array_count, field_count};
}

}   // namespace

TEST_CASE("type, layout and ABI signature hashes are domain separated") {
    constexpr auto type = skl::abix::model::canonical_type_id("Foo");
    constexpr skl::abix::model::LayoutContext context{0, 0, 0, 0};
    // kind 2 == record in AMC's TypeKind.
    constexpr auto layout = layout_of(2, 16, 8, 0);
    constexpr auto first_layout = skl::abix::model::canonical_layout_hash(context, layout);
    constexpr auto second_layout = skl::abix::model::canonical_layout_hash(context, layout);
    constexpr auto signature = skl::abix::model::abi_signature_hash(type, nullptr, 0, 0);

    REQUIRE(!skl::abix::model::same_hash(type, first_layout));
    // CLE v2 is structural: the nominal TypeID is not part of the layout.
    REQUIRE(skl::abix::model::same_hash(first_layout, second_layout));
    REQUIRE(!skl::abix::model::same_hash(type, signature));
    REQUIRE(!skl::abix::model::same_hash(first_layout, signature));
}

TEST_CASE("layout and ABI signature digests react to their own inputs") {
    constexpr auto type = skl::abix::model::canonical_type_id("Foo");
    constexpr skl::abix::model::LayoutContext context{0, 0, 0, 0};
    constexpr auto layout = layout_of(2, 16, 8, 0);
    constexpr auto wider = layout_of(2, 32, 8, 0);
    REQUIRE(!skl::abix::model::same_hash(skl::abix::model::canonical_layout_hash(context, layout),
        skl::abix::model::canonical_layout_hash(context, wider)));

    // Integer vs floating point of the same width/alignment must not collapse.
    constexpr auto integer = layout_of(0, 4, 4, 0, 0, 0x0004010C);
    constexpr auto floating = layout_of(0, 4, 4, 0, 0, 0x0004010E);
    REQUIRE(!skl::abix::model::same_hash(skl::abix::model::canonical_layout_hash(context, integer),
        skl::abix::model::canonical_layout_hash(context, floating)));

    constexpr skl::abix::model::TypeId parameter{0x11, 0x22};
    constexpr auto cdecl_sig = skl::abix::model::abi_signature_hash(type, &parameter, 1, 1);
    constexpr auto stdcall_sig = skl::abix::model::abi_signature_hash(type, &parameter, 1, 2);
    REQUIRE(!skl::abix::model::same_hash(cdecl_sig, stdcall_sig));
}

TEST_CASE("canonical layout encoding is deterministic, structural and target aware") {
    using namespace skl::abix;
    constexpr model::LayoutContext context{1, 1, 1, 1};
    constexpr auto layout = layout_of(2, 8, 4, 2);
    constexpr model::StructuralField fields[] = {
        {{0x33, 0x44}, 0, 0},
        {{0x55, 0x66}, 4, 0},
    };
    constexpr auto baseline = model::canonical_layout_hash(context, layout, fields);
    REQUIRE(model::same_hash(baseline, model::canonical_layout_hash(context, layout, fields)));

    // Field names are not part of StructuralField; visibility is masked out.
    constexpr model::StructuralField other_visibility[] = {
        {{0x33, 0x44}, 0,       0},
        {{0x55, 0x66}, 4, 2u << 8},
    };
    REQUIRE(model::same_hash(baseline, model::canonical_layout_hash(context, layout, other_visibility)));

    uint8_t buffer[128] = {};
    const size_t encoded = model::encode_canonical_layout(context, layout, fields, buffer, sizeof(buffer));
    // magic 8 + version 2 + target 16 + structural header 24 + 2 * 24.
    REQUIRE(encoded == 50 + 2 * 24);
    REQUIRE(model::same_hash(baseline,
        util::canonical_hash(reinterpret_cast<const char *>(buffer), encoded, model::canonical_layout_domain)));

    constexpr model::LayoutContext other_target{2, 1, 1, 1};
    REQUIRE(!model::same_hash(baseline, model::canonical_layout_hash(other_target, layout, fields)));

    constexpr model::StructuralField moved[] = {
        {{0x33, 0x44}, 0, 0},
        {{0x55, 0x66}, 8, 0},
    };
    REQUIRE(!model::same_hash(baseline, model::canonical_layout_hash(context, layout, moved)));
}

TEST_CASE("CLE v2 samples: structural, nested, bitfield, inheritance, union, array and targets") {
    using namespace skl::abix;
    constexpr model::LayoutContext target_a{1, 1, 1, 1};
    constexpr model::LayoutContext target_b{2, 2, 2, 2};
    constexpr uint32_t record_kind = 2;
    constexpr uint32_t array_kind = 4;
    constexpr uint32_t bitfield = 1u << 0;
    constexpr uint32_t base_flag = 1u << 1;
    constexpr uint32_t visibility_private = 2u << 8;

    // Equal layout, different names: CLE v2 does not carry the TypeID.
    constexpr auto empty = layout_of(record_kind, 1, 1, 0);
    constexpr auto empty_hash = model::canonical_layout_hash(target_a, empty);
    REQUIRE(model::same_hash(empty_hash, model::canonical_layout_hash(target_a, empty)));
    REQUIRE(!model::same_hash(empty_hash, model::canonical_layout_hash(target_b, empty)));

    // Nested record: the field carries its own structural layout hash.
    constexpr model::StructuralLayout nested_layout = layout_of(record_kind, 8, 8, 1);
    constexpr model::StructuralField nested_field[] = {
        {{0x30, 0x40}, 0, 0}
    };
    constexpr model::StructuralField other_nested[] = {
        {{0x70, 0x80}, 0, 0}
    };
    constexpr auto nested_hash = model::canonical_layout_hash(target_a, nested_layout, nested_field);
    REQUIRE(model::same_hash(nested_hash, model::canonical_layout_hash(target_a, nested_layout, nested_field)));
    REQUIRE(!model::same_hash(nested_hash, model::canonical_layout_hash(target_a, nested_layout, other_nested)));

    // Bitfields: the packed bit width is layout; visibility is not.
    constexpr auto bit_layout = layout_of(record_kind, 4, 4, 1);
    constexpr model::StructuralField bit4[] = {
        {{0x70, 0x80}, 0, bitfield | (4u << 24)}
    };
    constexpr model::StructuralField bit8[] = {
        {{0x70, 0x80}, 0, bitfield | (8u << 24)}
    };
    constexpr model::StructuralField bit8_private[] = {
        {{0x70, 0x80}, 0, bitfield | (8u << 24) | visibility_private}
    };
    constexpr auto bit4_hash = model::canonical_layout_hash(target_a, bit_layout, bit4);
    constexpr auto bit8_hash = model::canonical_layout_hash(target_a, bit_layout, bit8);
    REQUIRE(!model::same_hash(bit4_hash, bit8_hash));
    REQUIRE(model::same_hash(bit8_hash, model::canonical_layout_hash(target_a, bit_layout, bit8_private)));

    // Inheritance: a base entry is marked and its offset is layout.
    constexpr auto derived = layout_of(record_kind, 16, 8, 1);
    constexpr model::StructuralField base_at_0[] = {
        {{0x50, 0x60}, 0, base_flag}
    };
    constexpr model::StructuralField base_at_8[] = {
        {{0x50, 0x60}, 8, base_flag}
    };
    REQUIRE(!model::same_hash(model::canonical_layout_hash(target_a, derived, base_at_0),
        model::canonical_layout_hash(target_a, derived, base_at_8)));

    // Union: two members sharing offset 0; moving one member is a different layout.
    constexpr auto union_layout = layout_of(record_kind, 8, 8, 2);
    constexpr model::StructuralField union_fields[] = {
        {{0x70, 0x80}, 0, 0},
        {{0x90, 0xA0}, 0, 0}
    };
    constexpr model::StructuralField struct_fields[] = {
        {{0x70, 0x80}, 0, 0},
        {{0x90, 0xA0}, 4, 0}
    };
    REQUIRE(!model::same_hash(model::canonical_layout_hash(target_a, union_layout, union_fields),
        model::canonical_layout_hash(target_a, union_layout, struct_fields)));

    // Array: equal structural descriptor is equal; array length is layout.
    constexpr auto array4 = layout_of(array_kind, 32, 8, 0, 4);
    constexpr auto array3 = layout_of(array_kind, 24, 8, 0, 3);
    REQUIRE(model::same_hash(
        model::canonical_layout_hash(target_a, array4), model::canonical_layout_hash(target_a, array4)));
    REQUIRE(!model::same_hash(
        model::canonical_layout_hash(target_a, array4), model::canonical_layout_hash(target_a, array3)));
}

TEST_CASE("compatibility distinguishes identity, layout and mapped changes") {
    using namespace skl::abix;
    constexpr model::TypeId first{1, 2};
    constexpr model::TypeId second{3, 4};
    constexpr model::TypeLayout same{
        8, 8, 0, 0, {5, 6}
    };
    constexpr model::TypeLayout changed{
        16, 8, 0, 0, {7, 8}
    };

    REQUIRE(model::compare(first, same, first, same) == model::CompatResult::identical);
    REQUIRE(model::compare(first, same, second, same) == model::CompatResult::layout_compatible);
    REQUIRE(model::compare(first, changed, second, same) == model::CompatResult::incompatible);
    REQUIRE(model::compare(first, changed, second, same, true) == model::CompatResult::map_compatible);
}
