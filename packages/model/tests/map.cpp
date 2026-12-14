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
#include <array>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.model_tests_map;

import std.compat;

import skl.abix.model;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::model::Field;
using skl::abix::model::MapPlan;
using skl::abix::model::Opcode;
using skl::abix::model::Operation;
using skl::abix::model::PlanStatus;
using skl::abix::model::TypeLayout;

UTest case_2{"dynamic map copies and initializes fields with bounds checks", tag{""}, [] {
                 constexpr Field source_fields[] = {
                     {0, {1, 0}, 0, 0, 0, 0}
                 };
                 constexpr Field target_fields[] = {
                     {0, {1, 0}, 4, 0, 0, 0},
                     {0, {2, 0}, 0, 0, 0, 0},
                 };
                 constexpr TypeLayout source_layout{
                     8, 8, 0, 1, {1, 1}
                 };
                 constexpr TypeLayout target_layout{
                     8, 8, 0, 2, {2, 2}
                 };
                 constexpr Operation operations[] = {
                     { Opcode::COPY_FIELD, {}, 0, 0, sizeof(uint32_t)},
                     {Opcode::ADD_DEFAULT, {}, 1, 1, sizeof(uint32_t)},
                 };
                 const MapPlan<2> plan(
                     {
                         {1, 0},
                         {2, 0},
                         0, 0
                 },
                     operations, 2);
                 std::array<uint8_t, 8> source{1, 2, 3, 4, 0, 0, 0, 0};
                 std::array<uint8_t, 8> target{9, 9, 9, 9, 9, 9, 9, 9};

                 expect(fatal(static_cast<bool>(plan.apply(source_layout, target_layout, source_fields, target_fields,
                                                    target.data(), source.data())
                                                == PlanStatus::OK)));
                 expect(fatal(static_cast<bool>(target[4] == 1)));
                 expect(fatal(static_cast<bool>(target[5] == 2)));
                 expect(fatal(static_cast<bool>(target[6] == 3)));
                 expect(fatal(static_cast<bool>(target[7] == 4)));
                 expect(fatal(static_cast<bool>(target[0] == 0)));
                 expect(fatal(static_cast<bool>(target[1] == 0)));
                 expect(fatal(static_cast<bool>(target[2] == 0)));
                 expect(fatal(static_cast<bool>(target[3] == 0)));
             }};

UTest case_1302{"dynamic map requires a converter for type-changing operations", tag{""}, [] {
                    constexpr Field fields[] = {
                        {0, {1, 0}, 0, 0, 0, 0}
                    };
                    constexpr TypeLayout layout{
                        4, 4, 0, 1, {1, 1}
                    };
                    constexpr Operation operation{Opcode::CONVERT_INT, {}, 0, 0, 0};
                    const MapPlan<1> plan(
                        {
                            {1, 0},
                            {2, 0},
                            0, 0
                    },
                        &operation, 1);
                    uint32_t source = 7;
                    uint32_t target = 0;

                    expect(fatal(static_cast<bool>(plan.apply(layout, layout, fields, fields, &target, &source)
                                                   == PlanStatus::INVALID_OPERATION)));
                }};
