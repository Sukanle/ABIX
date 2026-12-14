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
#include <cstddef>

export module skl.abix.test.bridge_tests_mics;

import std.compat;

import skl.abix.bridge;
import skl.abix.dll;
import skl.mics.comptime;
import skl.mics.runtime;
import skl.mics.utils;

import abix.test.support;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::bridge::any_cast_val;
using skl::abix::bridge::dll_func_call_any;
using skl::abix::bridge::FindBySig;
using skl::abix::bridge::FnEntryTag;
using skl::abix::bridge::HasUniqueSigs;
using skl::abix::bridge::make_offset_field;
using skl::abix::bridge::make_pod_type_info;
using skl::abix::dll::FnSigV;
using skl::abix::dll::Function;
using skl::abix::dll::Object;

using skl::mics::ct::type_list;
using skl::mics::rt::BaseInfo;
using skl::mics::rt::FieldAccessor;
using skl::mics::rt::FnInfo;
using skl::mics::rt::INVALID_TYPE_ID;
using skl::mics::rt::Kind;
using skl::mics::rt::Registry;
using skl::mics::rt::type_id_of;
using skl::mics::rt::TypeId;
using skl::mics::rt::TypeInfo;
using skl::mics::rt::TypeStorage;
using skl::mics::utils::alloc_policy;
using skl::mics::utils::as_span;
using skl::mics::utils::cstr32;
using skl::mics::utils::default_alloc_policy;
using skl::mics::utils::vector_builder;

struct TestVec3 {
    float x;
    float y;
    float z;
};

template<>
struct skl::mics::utils::type_tag<TestVec3> {
    static constexpr bool defined = true;
    static constexpr skl::mics::utils::hash64_t value = skl::mics::utils::cstr64("TestVec3");
};

UTest integration{"mics integration", tag{"[refl][mics]"}, [] {
                      using table_type = type_list<FnEntryTag<FnSigV<int(int, int)>, cstr32("add")>,
                          FnEntryTag<FnSigV<double(double, double)>, cstr32("multiply")>,
                          FnEntryTag<FnSigV<int()>, cstr32("calc_state_alive")>>;

                      static_assert(HasUniqueSigs<table_type>::value);
                      static_assert(FindBySig<table_type, FnSigV<int(int, int)>>::index == 0);
                      static_assert(FindBySig<table_type, FnSigV<double(double, double)>>::index == 1);
                      static_assert(FindBySig<table_type, FnSigV<int()>>::index == 2);
                      static_assert(FindBySig<table_type, FnSigV<float(float)>>::index == -1);

                      Object lib;
                      expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                      Function<int(int, int)> add(lib, "add");
                      expect(fatal(static_cast<bool>(add.valid())));
                      expect(static_cast<bool>(any_cast_val<int>(dll_func_call_any(add, 3, 7)) == 10));

                      const TypeId state = type_id_of<CalcState>();
                      const TypeId config = type_id_of<CalcConfig>();
                      const TypeId counter = type_id_of<SharedCounter>();
                      expect(static_cast<bool>(state != config));
                      expect(static_cast<bool>(config != counter));
                      expect(static_cast<bool>(state != counter));

                      const auto info = make_pod_type_info<TestVec3>("TestVec3");
                      expect(static_cast<bool>(std::string_view(info.name) == "TestVec3"));
                      expect(static_cast<bool>(info.kind == Kind::Struct));
                      expect(static_cast<bool>(info.size == sizeof(TestVec3)));

                      auto field_x = make_offset_field<TestVec3, float, offsetof(TestVec3, x)>("x");
                      expect(static_cast<bool>(std::string_view(field_x.info.name) == "x"));
                      expect(static_cast<bool>(field_x.info.offset == offsetof(TestVec3, x)));

                      TestVec3 value{1.0F, 2.0F, 3.0F};
                      expect(static_cast<bool>(*static_cast<float *>(field_x.getter(&value)) == 1.0F));
                      float replacement = 10.0F;
                      field_x.setter(&value, &replacement);
                      expect(static_cast<bool>(value.x == 10.0F));
                  }};

UTest type_id{"runtime TypeId uses the full 128-bit identity", tag{"[refl][mics]"}, [] {
                  static_assert(sizeof(TypeId) == 16);
                  const TypeId state = type_id_of<CalcState>();
                  const TypeId config = type_id_of<CalcConfig>();
                  expect(static_cast<bool>(state != INVALID_TYPE_ID));
                  expect(static_cast<bool>(config != INVALID_TYPE_ID));
                  expect(static_cast<bool>(state != config));
                  expect(static_cast<bool>(state.lo != 0));
                  expect(static_cast<bool>(state.hi != 0));
              }};

UTest descriptor{"TypeInfo is a borrowed, trivially copyable descriptor", tag{"[refl][mics]"}, [] {
                     static_assert(std::is_trivially_copyable_v<TypeInfo>);
                     static_assert(std::is_trivially_copyable_v<skl::mics::rt::EnumInfo>);
                     static_assert(std::is_trivially_copyable_v<FnInfo>);

                     constexpr TypeInfo empty{};
                     static_assert(empty.name == nullptr);
                     static_assert(empty.fields.size() == 0);

                     constexpr TypeInfo custom{
                         "Custom", TypeId{1, 2},
                          Kind::Struct, 8, {},
                          {},
                          {},
                          nullptr
                     };
                     static_assert(custom.type_id.lo == 1 && custom.type_id.hi == 2);
                     static_assert(custom.size == 8);
                     expect(static_cast<bool>(custom.find_field("missing") == nullptr));
                 }};

UTest spans{"as_span adapts contiguous ownership", tag{"[refl][mics]"}, [] {
                int values[3] = {1, 2, 3};
                const auto view = as_span(values);
                expect(static_cast<bool>(view.size() == 3));
                expect(static_cast<bool>(view.data()[1] == 2));

                std::vector<BaseInfo> bases{
                    {TypeId{1, 2}, "Base", 0}
                };
                const auto base_view = as_span(bases);
                expect(static_cast<bool>(base_view.size() == 1));
                expect(static_cast<bool>(std::string_view(base_view[0].name) == "Base"));

                vector_builder<int> builder;
                builder.push_back(7);
                builder.push_back(8);
                auto owned = std::move(builder).build();
                const auto mics_view = as_span(owned);
                expect(static_cast<bool>(mics_view.size() == 2));
                expect(static_cast<bool>(mics_view[0] == 7));
            }};

UTest storage{"TypeStorage owns the arrays a TypeInfo borrows", tag{"[refl][mics]"}, [] {
                  std::vector<BaseInfo> bases{
                      {TypeId{1, 2}, "Base", 0}
                  };
                  std::vector<FieldAccessor> fields(2);
                  std::vector<FnInfo> methods(1);

                  TypeStorage storage;
                  const auto base_view = storage.own(as_span(bases));
                  const auto field_view = storage.own(as_span(fields));
                  const auto method_view = storage.own(as_span(methods));
                  expect(fatal(static_cast<bool>(storage.valid())));
                  expect(static_cast<bool>(base_view.size() == 1));
                  expect(static_cast<bool>(field_view.size() == 2));
                  expect(static_cast<bool>(method_view.size() == 1));

                  storage.view() = TypeInfo{
                      "Owned", TypeId{3, 4},
                       Kind::Struct, 16, base_view, field_view, method_view, nullptr
                  };
                  storage.freeze();

                  const auto view = storage.view();
                  expect(static_cast<bool>(std::string_view(view.name) == "Owned"));
                  expect(static_cast<bool>(view.fields.size() == 2));
                  expect(static_cast<bool>(view.has_base(TypeId{1, 2})));
              }};

UTest vector_policy{
    "vector routes allocation through an injected policy", tag{"[refl][mics]"}, [] {
        struct CountingPolicy {
            int allocations = 0;
            int frees = 0;

            static void *allocate(size_t size, size_t align, void *context) noexcept {
                auto *state = static_cast<CountingPolicy *>(context);
                ++state->allocations;
                return default_alloc_policy().allocate(size, align, nullptr);
            }

            static void deallocate(void *ptr, void *context) noexcept {
                auto *state = static_cast<CountingPolicy *>(context);
                ++state->frees;
                default_alloc_policy().deallocate(ptr, nullptr);
            }
        };

        CountingPolicy state;
        const alloc_policy policy{&CountingPolicy::allocate, &CountingPolicy::deallocate, &state};
        {
            vector_builder<int> builder(policy);
            expect(fatal(static_cast<bool>(builder.push_back(1))));
            expect(fatal(static_cast<bool>(builder.push_back(2))));
            auto values = std::move(builder).build();
            expect(static_cast<bool>(values.size() == 2));
            expect(static_cast<bool>(state.allocations >= 1));
        }
        expect(static_cast<bool>(state.frees == state.allocations));

        struct alignas(64) Cacheline {
            int value;
        };

        vector_builder<Cacheline> aligned_builder;
        aligned_builder.push_back(Cacheline{42});
        auto aligned = std::move(aligned_builder).build();
        expect(static_cast<bool>(aligned.size() == 1));
        expect(static_cast<bool>(reinterpret_cast<std::uintptr_t>(aligned.data()) % alignof(Cacheline) == 0));
    }};

UTest registry{"Registry unregisters a borrowed runtime descriptor", tag{"[refl][mics]"}, [] {
                   auto &reg = Registry::instance();
                   const TypeId id{0X1234, 0X5678};
                   expect(static_cast<bool>(reg.find_by_id(id) == nullptr));

                   TypeInfo info{"Temporary", id, Kind::Struct, 0, {}, {}, {}, nullptr};
                   reg.register_type(info);
                   expect(static_cast<bool>(reg.find_by_id(id) != nullptr));
                   expect(static_cast<bool>(reg.unregister(id)));
                   expect(static_cast<bool>(reg.find_by_id(id) == nullptr));
                   expect(static_cast<bool>(!reg.unregister(id)));
               }};
