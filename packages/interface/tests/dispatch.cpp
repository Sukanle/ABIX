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

export module skl.abix.test.interface_tests_dispatch;

import std.compat;

import skl.abix.interface;
import skl.abix.error;
import skl.abix.model;

import skl.mics.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::Status;
using skl::abix::model::TypeId;
using skl::abix::poly::interface_entry;
using skl::abix::poly::InterfaceCatalog;
using skl::abix::poly::InterfaceId;
using skl::abix::poly::InterfaceImplementation;
using skl::abix::poly::InterfaceMethod;
using skl::abix::poly::InterfaceMethodHash;
using skl::abix::poly::InterfaceRef;
using skl::abix::poly::InterfaceSlotTable;
using skl::abix::poly::InterfaceStatus;
using skl::abix::poly::method_signature;
using skl::abix::poly::OwningInterfaceCatalog;
using skl::abix::poly::UniqueInterfaceProxy;

using skl::abix::model::canonical_type_id;
using skl::abix::poly::make_shared_slot_table;

using skl::mics::utils::array;

using skl::mics::utils::make_iota;

// Provider types. They carry no vtable and are never modified: the adapters
// below are the only bridge, so the consumer never reads the object layout.
struct Vec2 {
    int x;
    int y;
};
struct Counter {
    int n;
};

using AxisFn = int (*)(const void *, int);
using ScaleFn = void (*)(void *, int);
using ValueFn = int (*)(const void *);

int vec2_axis(const void *self, int axis) {
    const auto *v = static_cast<const Vec2 *>(self);
    return axis == 0 ? v->x : v->y;
}
void vec2_scale(void *self, int factor) {
    auto *v = static_cast<Vec2 *>(self);
    v->x *= factor;
    v->y *= factor;
}
int counter_value(const void *self) { return static_cast<const Counter *>(self)->n; }

UTest case_1198{
    "interface dispatch resolves once and then calls natively", tag{""}, [] {
        constexpr TypeId vec_id{0X11, 0X12};
        constexpr InterfaceId ivec{0X31, 0X32};

        const InterfaceMethod vec_methods[] = {
            {{0XA1, 0X0},  interface_entry(&vec2_axis), 0, 0},
            {{0XA2, 0X0}, interface_entry(&vec2_scale), 1, 0},
        };

        InterfaceCatalog<4> registry;
        expect(fatal(static_cast<bool>(registry.add({ivec, vec_id, vec_methods, 2, 1, 0}) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(registry.size() == 1)));

        Vec2 v{2, 3};
        InterfaceRef<4> ref;
        expect(fatal(static_cast<bool>(ref.resolve(registry, &v, vec_id, ivec, 1) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(ref.valid())));
        expect(fatal(static_cast<bool>(ref.interface_id() == ivec)));
        expect(fatal(static_cast<bool>(ref.version() == 1)));
        expect(fatal(static_cast<bool>(ref.method_count() == 2)));
        // resolve() is the only lookup.
        expect(fatal(static_cast<bool>(registry.lookup_count() == 1)));

        const auto axis = ref.method<AxisFn>(0);
        const auto scale = ref.method<ScaleFn>(1);
        expect(fatal(static_cast<bool>(axis != nullptr)));
        expect(fatal(static_cast<bool>(scale != nullptr)));
        expect(static_cast<bool>(axis(ref.object(), 0) == 2));
        expect(static_cast<bool>(axis(ref.object(), 1) == 3));
        scale(ref.object(), 10);
        expect(static_cast<bool>(axis(ref.object(), 0) == 20));
        expect(static_cast<bool>(axis(ref.object(), 1) == 30));
        // Every call served from the cached binding: no further registry lookups.
        expect(fatal(static_cast<bool>(registry.lookup_count() == 1)));

        // Another object of the same type runs the same cached adapter.
        Vec2 w{7, 8};
        expect(static_cast<bool>(axis(&w, 0) == 7));
    }};

UTest case_2608{
    "interface versions are selected exactly and default to newest", tag{""}, [] {
        constexpr TypeId counter_id{0X21, 0X22};
        constexpr InterfaceId icount{0X41, 0X42};

        const InterfaceMethod v1_methods[] = {
            {{0XB1, 0X0}, interface_entry(&counter_value), 0, 0},
        };
        const InterfaceMethod v2_methods[] = {
            {{0XB1, 0X0}, interface_entry(&counter_value), 0, 0},
        };

        InterfaceCatalog<4> registry;
        expect(
            fatal(static_cast<bool>(registry.add({icount, counter_id, v1_methods, 1, 1, 0}) == InterfaceStatus::OK)));
        expect(
            fatal(static_cast<bool>(registry.add({icount, counter_id, v2_methods, 1, 2, 0}) == InterfaceStatus::OK)));

        expect(fatal(static_cast<bool>(registry.find(counter_id, icount, 1)->version == 1)));
        expect(fatal(static_cast<bool>(registry.find(counter_id, icount, 2)->version == 2)));
        // Version 0 means "any version" and selects the newest.
        expect(fatal(static_cast<bool>(registry.find(counter_id, icount, 0)->version == 2)));

        uint32_t newest = 0;
        expect(fatal(static_cast<bool>(registry.available(counter_id, icount, newest))));
        expect(fatal(static_cast<bool>(newest == 2)));

        Counter c{5};
        InterfaceRef<2> ref;
        expect(fatal(static_cast<bool>(ref.resolve(registry, &c, counter_id, icount, 1) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(ref.version() == 1)));
        // A missing version is a version mismatch, not an unknown interface.
        expect(fatal(
            static_cast<bool>(ref.resolve(registry, &c, counter_id, icount, 9) == InterfaceStatus::VERSION_MISMATCH)));
        expect(fatal(static_cast<bool>(ref.resolve(registry, &c, counter_id, icount, 0) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(ref.version() == 2)));

        const auto value = ref.method<ValueFn>(0);
        expect(fatal(static_cast<bool>(value != nullptr)));
        expect(static_cast<bool>(value(ref.object()) == 5));
    }};

UTest case_4167{
    "interface registry rejects malformed and conflicting tables", tag{""}, [] {
        constexpr TypeId vec_id{0X11, 0X12};
        constexpr TypeId counter_id{0X21, 0X22};
        constexpr InterfaceId ivec{0X31, 0X32};

        const InterfaceMethod vec_methods[] = {
            {{0XA1, 0X0}, interface_entry(&vec2_axis), 0, 0},
        };
        InterfaceCatalog<2> registry;

        // Zero interface id, or a method count with no table, is invalid.
        expect(fatal(
            static_cast<bool>(registry.add({{}, vec_id, vec_methods, 1, 1, 0}) == InterfaceStatus::INVALID_TABLE)));
        expect(
            fatal(static_cast<bool>(registry.add({ivec, vec_id, nullptr, 1, 1, 0}) == InterfaceStatus::INVALID_TABLE)));
        expect(fatal(static_cast<bool>(registry.add({ivec, vec_id, vec_methods, 1, 1, 0}) == InterfaceStatus::OK)));
        // A repeated (concrete, interface, version) is a conflict.
        expect(fatal(static_cast<bool>(
            registry.add({ivec, vec_id, vec_methods, 1, 1, 0}) == InterfaceStatus::DUPLICATE_IMPLEMENTATION)));
        expect(fatal(static_cast<bool>(registry.add({ivec, counter_id, vec_methods, 1, 1, 0}) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(registry.add({
                                           ivec, TypeId{0X99, 0X99},
                                            vec_methods, 1, 1, 0
        })
                                       == InterfaceStatus::CAPACITY_EXCEEDED)));

        Vec2 v{1, 2};
        InterfaceRef<2> ref;
        expect(fatal(static_cast<bool>(
            ref.resolve(registry, &v, vec_id, InterfaceId{0XDE, 0XAD}) == InterfaceStatus::INTERFACE_NOT_FOUND)));
        expect(fatal(static_cast<bool>(
            ref.resolve(registry, &v, TypeId{0XDE, 0XAD}, ivec) == InterfaceStatus::INTERFACE_NOT_FOUND)));
        expect(
            fatal(static_cast<bool>(ref.resolve(registry, nullptr, vec_id, ivec) == InterfaceStatus::INVALID_TABLE)));

        // A slot above the handle's capacity is refused at binding time.
        const InterfaceMethod wide[] = {
            {{0XC1, 0X0}, interface_entry(&vec2_axis), 5, 0},
        };
        InterfaceCatalog<2> wide_registry;
        expect(fatal(static_cast<bool>(wide_registry.add({ivec, vec_id, wide, 1, 1, 0}) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(
            ref.resolve(wide_registry, &v, vec_id, ivec, 1) == InterfaceStatus::METHOD_CAPACITY_EXCEEDED)));
    }};

UTest case_6064{"unbound interface slots are reported rather than guessed", tag{""}, [] {
                    constexpr TypeId vec_id{0X11, 0X12};
                    constexpr InterfaceId ivec{0X31, 0X32};

                    const InterfaceMethod sparse[] = {
                        {{0XD1, 0X0},  interface_entry(&vec2_axis), 0, 0},
                        {{0XD3, 0X0}, interface_entry(&vec2_scale), 2, 0},
                    };
                    InterfaceCatalog<2> registry;
                    expect(
                        fatal(static_cast<bool>(registry.add({ivec, vec_id, sparse, 2, 1, 0}) == InterfaceStatus::OK)));

                    Vec2 v{1, 2};
                    InterfaceRef<4> ref;
                    expect(fatal(static_cast<bool>(ref.resolve(registry, &v, vec_id, ivec, 1) == InterfaceStatus::OK)));
                    expect(fatal(static_cast<bool>(ref.method_count() == 3)));
                    expect(fatal(static_cast<bool>(ref.bound(0))));
                    expect(fatal(static_cast<bool>(!(ref.bound(1)))));
                    expect(fatal(static_cast<bool>(ref.bound(2))));
                    expect(fatal(static_cast<bool>(ref.method<AxisFn>(1) == nullptr)));
                }};

UTest case_6802{
    "a resolved method binding verifies its recorded signature", tag{""}, [] {
        constexpr TypeId vec_id{0X11, 0X12};
        constexpr InterfaceId ivec{0X31, 0X32};
        constexpr InterfaceMethodHash axis_sig{0XAA, 0XBB};

        const InterfaceMethod methods[] = {
            {    axis_sig,  interface_entry(&vec2_axis), 0, 0},
            {{0XCC, 0XDD}, interface_entry(&vec2_scale), 2, 0}, // slot 1 is unbound
        };
        InterfaceCatalog<4> registry;
        expect(fatal(static_cast<bool>(registry.add({ivec, vec_id, methods, 2, 1, 0}) == InterfaceStatus::OK)));

        Vec2 v{1, 2};
        InterfaceRef<4> ref;
        expect(fatal(static_cast<bool>(ref.resolve(registry, &v, vec_id, ivec, 1) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(ref.signature(0) == axis_sig)));
        // A matching signature, or no expectation at all, is ok.
        expect(fatal(static_cast<bool>(ref.verify(0, axis_sig) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(ref.verify(0, InterfaceMethodHash{0X0, 0X0}) == InterfaceStatus::OK)));
        // A different signature is refused, not silently called.
        expect(fatal(
            static_cast<bool>(ref.verify(0, InterfaceMethodHash{0XDE, 0XAD}) == InterfaceStatus::SIGNATURE_MISMATCH)));
        // An unbound slot is reported as such.
        expect(fatal(static_cast<bool>(ref.verify(1, axis_sig) == InterfaceStatus::METHOD_NOT_FOUND)));

        AxisFn axis = nullptr;
        expect(fatal(static_cast<bool>(ref.method(axis, 0, axis_sig) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(axis(ref.object(), 0) == 1)));
        AxisFn unbound = reinterpret_cast<AxisFn>(&vec2_axis);
        expect(fatal(static_cast<bool>(ref.method(unbound, 1, axis_sig) == InterfaceStatus::METHOD_NOT_FOUND)));
        expect(fatal(static_cast<bool>(unbound == nullptr)));
    }};

namespace {
// A provider adapter whose first parameter is the object handle.
int counter_area(const void *self) { return static_cast<const Counter *>(self)->n; }
}   // namespace

// Manual registration has no macro: write the Traits and proxy by hand.
struct TestShapeTraits {
    static constexpr InterfaceId id{0X71, 0X00};
    static constexpr uint32_t version = 1;
    static constexpr array<InterfaceMethodHash, 1> signatures = {{{0X1111, 0X2222}}};
    struct alignas(8) Slots {
        uint32_t area;
    };
    alignas(8) static constexpr Slots slots = make_iota<Slots, signatures.size(), 0>();
};
class TestShape : public UniqueInterfaceProxy<TestShapeTraits> {
    using Base = UniqueInterfaceProxy<TestShapeTraits>;

public:
    using Base::Base;
    int area() const noexcept { return this->template call<int (*)(const void *)>(TestShapeTraits::slots.area); }
    Status area(int &out) const noexcept {
        return this->template call_checked<int (*)(const void *)>(out, TestShapeTraits::slots.area);
    }
};

// The proxy path keeps only the object handle, the highest bound slot and the
// adapter entries; provider signatures and identity metadata are not retained.
static_assert(
    sizeof(TestShape) < sizeof(InterfaceRef<1>), "UniqueInterfaceProxy must stay smaller than a full InterfaceRef");

UTest case_9656{"an interface proxy binds, verifies and calls through cached entries", tag{""}, [] {
                    constexpr TypeId counter_id{0X21, 0X22};
                    const InterfaceMethod methods[] = {
                        {{0X1111, 0X2222}, interface_entry(&counter_area), 0, 0}
                    };
                    InterfaceCatalog<4> registry;
                    expect(fatal(static_cast<bool>(
                        registry.add({TestShapeTraits::id, counter_id, methods, 1, 1, 0}) == InterfaceStatus::OK)));

                    Counter c{7};
                    TestShape shape(registry, &c, counter_id);
                    expect(fatal(static_cast<bool>(shape.valid())));
                    expect(fatal(static_cast<bool>(shape.area() == 7)));
                    int out = 0;
                    expect(fatal(static_cast<bool>(shape.area(out) == InterfaceStatus::OK)));
                    expect(fatal(static_cast<bool>(out == 7)));

                    // A bound method whose recorded signature differs from the contract's expected
                    // signature makes the proxy invalid instead of calling it unsafely.
                    const InterfaceMethod wrong[] = {
                        {{0XDEAD, 0XBEEF}, interface_entry(&counter_area), 0, 0}
                    };
                    InterfaceCatalog<4> registry2;
                    expect(fatal(static_cast<bool>(
                        registry2.add({TestShapeTraits::id, counter_id, wrong, 1, 1, 0}) == InterfaceStatus::OK)));
                    TestShape bad(registry2, &c, counter_id);
                    expect(fatal(static_cast<bool>(bad.status() == InterfaceStatus::SIGNATURE_MISMATCH)));
                    expect(fatal(static_cast<bool>(!(bad.valid()))));

                    // Failure to bind is explicit and observable.
                    TestShape missing;
                    expect(fatal(static_cast<bool>(
                        missing.bind(registry, &c, TypeId{0XDE, 0XAD}) == InterfaceStatus::INTERFACE_NOT_FOUND)));
                    expect(fatal(static_cast<bool>(!(missing.valid()))));
                }};

namespace {

constexpr auto member_i32 = canonical_type_id("prim:i32");

struct MemberBox {
    int32_t width;
    int32_t height;

    int32_t area() const noexcept { return width * height; }
    int32_t resize(int32_t w, int32_t h) noexcept {
        width = w;
        height = h;
        return width * height;
    }
};

constexpr TypeId member_box_id{0X31, 0X32};

}   // namespace

#define MEMBER_SHAPE_METHODS(X)      \
    X(area, int32_t, member_i32, {}) \
    X(resize, int32_t, member_i32, {member_i32, member_i32})

SKL_ABIX_INTERFACE_DECLARE_BOTH(MemberShape, MEMBER_SHAPE_METHODS, 1);

namespace {

#define MEMBER_SHAPE_ENTRY_LIST(X)               \
    X(MemberShapeTraits, area, &MemberBox::area) \
    X(MemberShapeTraits, resize, &MemberBox::resize)

SKL_ABIX_INTERFACE_MEMBER_TABLE(MemberShape, MEMBER_SHAPE_ENTRY_LIST);

}   // namespace

UTest case_11893{
    "member table and implementation sugar build registry records", tag{""}, [] {
        InterfaceCatalog<4> registry;
        expect(fatal(static_cast<bool>(
            registry.add(SKL_ABIX_INTERFACE_IMPLEMENTATION(MemberShape, member_box_id, 0)) == InterfaceStatus::OK)));

        MemberBox box{3, 4};
        MemberShape shape(registry, &box, member_box_id);
        expect(fatal(static_cast<bool>(shape.valid())));
        expect(fatal(static_cast<bool>(shape.area() == 12)));
        expect(fatal(static_cast<bool>(shape.resize(8, 6) == 48)));
    }};

UTest case_12302{"member functions can be registered directly through the member-entry macro", tag{""}, [] {
                     const InterfaceMethod methods[] = {
                         SKL_ABIX_INTERFACE_MEMBER_ENTRY(MemberShapeTraits, area, &MemberBox::area),
                         SKL_ABIX_INTERFACE_MEMBER_ENTRY(MemberShapeTraits, resize, &MemberBox::resize),
                     };

                     InterfaceCatalog<4> registry;
                     expect(fatal(static_cast<bool>(
                         registry.add({MemberShapeTraits::id, member_box_id, methods, 2, MemberShapeTraits::version, 0})
                         == InterfaceStatus::OK)));

                     MemberBox box{3, 4};
                     MemberShape shape(registry, &box, member_box_id);
                     expect(fatal(static_cast<bool>(shape.valid())));
                     expect(fatal(static_cast<bool>(shape.area() == 12)));

                     const int32_t width = 8;
                     const int32_t height = 6;
                     expect(fatal(static_cast<bool>(shape.resize(width, height) == 48)));
                     expect(fatal(static_cast<bool>(box.width == width)));
                     expect(fatal(static_cast<bool>(box.height == height)));
                 }};

UTest case_13111{
    "shared slot tables drive many proxies with one entry table", tag{""}, [] {
        const InterfaceMethod methods[] = {
            SKL_ABIX_INTERFACE_MEMBER_ENTRY(MemberShapeTraits, area, &MemberBox::area),
            SKL_ABIX_INTERFACE_MEMBER_ENTRY(MemberShapeTraits, resize, &MemberBox::resize),
        };

        InterfaceCatalog<4> registry;
        expect(fatal(static_cast<bool>(
            registry.add({MemberShapeTraits::id, member_box_id, methods, 2, MemberShapeTraits::version, 0})
            == InterfaceStatus::OK)));

        InterfaceSlotTable<MemberShapeTraits::signatures.size()> table;
        expect(fatal(static_cast<bool>(
            make_shared_slot_table<MemberShapeTraits>(table, registry, member_box_id) == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(table.valid())));
        expect(fatal(static_cast<bool>(table.method_count() == 2)));

        MemberBox first{3, 4};
        MemberBox second{5, 6};
        SharedMemberShape a(table, &first);
        SharedMemberShape b(table, &second);

        expect(fatal(static_cast<bool>(a.valid())));
        expect(fatal(static_cast<bool>(b.valid())));
        expect(fatal(static_cast<bool>(a.area() == 12)));
        expect(fatal(static_cast<bool>(b.area() == 30)));
        expect(fatal(static_cast<bool>(a.verify(MemberShapeTraits::slots.area) == InterfaceStatus::OK)));

        const int32_t width = 8;
        const int32_t height = 6;
        expect(fatal(static_cast<bool>(a.resize(width, height) == 48)));
        expect(fatal(static_cast<bool>(first.width == width)));
        expect(fatal(static_cast<bool>(second.width == 5)));   // b still dispatches to its own object

        static_assert(sizeof(SharedMemberShape) < sizeof(MemberShape), "shared proxy is the compact option");
    }};

#define STORAGE_SHAPE_METHODS(X) X(area, int32_t, member_i32, {})

SKL_ABIX_INTERFACE_DECLARE(UNIQUE, InlineStorageShape, STORAGE_SHAPE_METHODS, 1);
SKL_ABIX_INTERFACE_DECLARE(SHARED, AltStorage, STORAGE_SHAPE_METHODS, 1);
SKL_ABIX_INTERFACE_DECLARE_BOTH(BothStorage, STORAGE_SHAPE_METHODS, 1);

UTest case_14818{
    "storage-first declaration macro selects the requested proxy layout", tag{""}, [] {
        const InterfaceMethod methods[] = {
            SKL_ABIX_INTERFACE_MEMBER_ENTRY(InlineStorageShapeTraits, area, &MemberBox::area),
        };

        InterfaceCatalog<8> registry;
        expect(fatal(static_cast<bool>(registry.add({InlineStorageShapeTraits::id, member_box_id, methods, 1,
                                           InlineStorageShapeTraits::version, 0})
                                       == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(
            registry.add({AltStorageTraits::id, member_box_id, methods, 1, AltStorageTraits::version, 0})
            == InterfaceStatus::OK)));
        expect(fatal(static_cast<bool>(
            registry.add({BothStorageTraits::id, member_box_id, methods, 1, BothStorageTraits::version, 0})
            == InterfaceStatus::OK)));

        MemberBox box{3, 4};

        InlineStorageShape unique(registry, &box, member_box_id);
        expect(fatal(static_cast<bool>(unique.valid())));
        expect(fatal(static_cast<bool>(unique.area() == 12)));

        InterfaceSlotTable<AltStorageTraits::signatures.size()> alt_table;
        expect(fatal(static_cast<bool>(
            make_shared_slot_table<AltStorageTraits>(alt_table, registry, member_box_id) == InterfaceStatus::OK)));
        SharedAltStorage shared(alt_table, &box);
        expect(fatal(static_cast<bool>(shared.valid())));
        expect(fatal(static_cast<bool>(shared.area() == 12)));

        InterfaceSlotTable<BothStorageTraits::signatures.size()> both_table;
        expect(fatal(static_cast<bool>(
            make_shared_slot_table<BothStorageTraits>(both_table, registry, member_box_id) == InterfaceStatus::OK)));
        SharedBothStorage both_shared(both_table, &box);
        expect(fatal(static_cast<bool>(both_shared.valid())));
        expect(fatal(static_cast<bool>(both_shared.area() == 12)));

        static_assert(sizeof(InlineStorageShape) > sizeof(SharedAltStorage), "unique stores inline slot entries");
        static_assert(sizeof(BothStorage) > sizeof(SharedBothStorage), "both generates distinct proxy layouts");
    }};

#define STATIC_SHAPE_METHODS(X)       \
    X(value, int32_t, member_i32, {}) \
    X(plain, int32_t, member_i32, {})

SKL_ABIX_INTERFACE_DECLARE(UNIQUE, StaticShape, STATIC_SHAPE_METHODS, 1);

namespace {

struct StaticProvider {
    static int32_t value() noexcept { return 7; }
    static int32_t plain() { return 8; }
};

constexpr TypeId static_provider_id{0X41, 0X42};

}   // namespace

UTest case_16998{"static member functions can be adapted to an interface entry", tag{""}, [] {
                     const InterfaceMethod methods[] = {
                         SKL_ABIX_INTERFACE_MEMBER_ENTRY(StaticShapeTraits, value, &StaticProvider::value),
                         SKL_ABIX_INTERFACE_MEMBER_ENTRY(StaticShapeTraits, plain, &StaticProvider::plain),
                     };

                     InterfaceCatalog<4> registry;
                     expect(fatal(static_cast<bool>(registry.add({StaticShapeTraits::id, static_provider_id, methods, 2,
                                                        StaticShapeTraits::version, 0})
                                                    == InterfaceStatus::OK)));

                     int object = 0;   // static members ignore the handle, but binding still needs an object
                     StaticShape shape(registry, &object, static_provider_id);
                     expect(fatal(static_cast<bool>(shape.valid())));
                     expect(fatal(static_cast<bool>(shape.value() == 7)));
                     expect(fatal(static_cast<bool>(shape.plain() == 8)));
                 }};

UTest case_17741{"method_signature accepts pointer, StaticArray and variadic parameter lists", tag{""}, [] {
                     constexpr auto i32 = canonical_type_id("prim:i32");
                     constexpr auto v = canonical_type_id("prim:void");
                     constexpr TypeId params[] = {i32, i32};

                     constexpr auto by_pointer = method_signature("resize", v, params, 2);
                     constexpr auto by_array = method_signature("resize", v, array{i32, i32});
                     constexpr auto by_variadic = method_signature("resize", v, i32, i32);

                     static_assert(by_pointer == by_array);
                     static_assert(by_pointer == by_variadic);
                     static_assert(method_signature("clear", v) == method_signature("clear", v, nullptr, 0));
                 }};

UTest case_18567{"version helper macros pack and extract a semantic version", tag{""}, [] {
                     constexpr unsigned int version = SKL_ABIX_VERSION_NUMBER(1, 2, 3);
                     static_assert(version == 10'200'003U);
                     const uint32_t major = (version / 10'000'000U) % 100U;
                     const uint32_t minor = (version / 100'000U) % 100U;
                     const uint32_t patch = version % 100'000U;
                     expect(fatal(static_cast<bool>(major == 1)));
                     expect(fatal(static_cast<bool>(minor == 2)));
                     expect(fatal(static_cast<bool>(patch == 3)));

                     constexpr unsigned int largest = SKL_ABIX_VERSION_NUMBER(99, 99, 99'999);
                     const uint32_t largest_major = (largest / 10'000'000U) % 100U;
                     const uint32_t largest_minor = (largest / 100'000U) % 100U;
                     const uint32_t largest_patch = largest % 100'000U;
                     expect(fatal(static_cast<bool>(largest_major == 99)));
                     expect(fatal(static_cast<bool>(largest_minor == 99)));
                     expect(fatal(static_cast<bool>(largest_patch == 99'999)));
                 }};

UTest case_19254{"API-04.InterfaceCatalog can own a copied method table", tag{""}, [] {
                     InterfaceMethod methods[] = {
                         {InterfaceMethodHash{1, 2}, 100, 0, 0},
                         {InterfaceMethodHash{3, 4}, 200, 1, 0},
                     };
                     const InterfaceId id{0X1111, 0X2222};
                     const TypeId concrete{0X3333, 0X4444};
                     InterfaceImplementation impl{id, concrete, methods, 2, 1, 0};

                     OwningInterfaceCatalog<4, 8> registry;
                     expect(fatal(static_cast<bool>(registry.add_owned(impl, methods) == InterfaceStatus::OK)));

                     // Mutating the caller's table must not change what the registry resolves.
                     methods[0].entry = 0;
                     methods[1].entry = 0;
                     const auto *entry = registry.find(concrete, id, 1);
                     expect(fatal(static_cast<bool>(entry != nullptr)));
                     expect(fatal(static_cast<bool>(entry->methods != methods)));
                     expect(static_cast<bool>(entry->methods[0].entry == 100));
                     expect(static_cast<bool>(entry->methods[1].entry == 200));

                     // The owning form derives from the borrowing catalog, so it feeds the
                     // ordinary Ref/Proxy path without a copy or a special overload.
                     InterfaceRef<4> ref;
                     int object = 0;
                     expect(static_cast<bool>(ref.resolve(registry, &object, concrete, id, 1) == InterfaceStatus::OK));
                 }};
