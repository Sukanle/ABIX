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
#include <stdint.h>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.utils_tests_atomic;

import std.compat;

import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::utils::cas_relaxed;
using skl::abix::utils::compare_exchange;
using skl::abix::utils::dec_acq_rel;
using skl::abix::utils::dec_relaxed;
using skl::abix::utils::dec_seq_cst;
using skl::abix::utils::exchange_acq_rel;
using skl::abix::utils::inc_acq_rel;
using skl::abix::utils::inc_relaxed;
using skl::abix::utils::is_always_lock_free;
using skl::abix::utils::is_atomic_cas_v;
using skl::abix::utils::is_atomic_integer_v;
using skl::abix::utils::is_atomic_scalar_v;
using skl::abix::utils::load_acquire;
using skl::abix::utils::load_relaxed;
using skl::abix::utils::store_relaxed;
using skl::abix::utils::store_release;

// Type constraints: integral (excluding bool) and object pointers for
// load/store/exchange; integers (excluding bool) for read-modify-write; the
// scalar set for compare-exchange. Floating point is excluded everywhere.
static_assert(is_atomic_scalar_v<uint32_t>, "uint32 is a scalar");
static_assert(is_atomic_scalar_v<uint64_t>, "uint64 is a scalar");
static_assert(is_atomic_scalar_v<int *>, "pointer is a scalar");
static_assert(!is_atomic_scalar_v<float>, "float is not a scalar");
static_assert(!is_atomic_scalar_v<double>, "double is not a scalar");
static_assert(!is_atomic_scalar_v<bool>, "bool is not a scalar");
static_assert(is_atomic_integer_v<uint32_t>, "uint32 supports RMW");
static_assert(!is_atomic_integer_v<int *>, "pointers do not support RMW");
static_assert(!is_atomic_integer_v<bool>, "bool does not support RMW");
static_assert(is_atomic_cas_v<uint64_t>, "uint64 supports CAS");
static_assert(is_atomic_cas_v<int *>, "pointers support CAS");
static_assert(!is_atomic_cas_v<double>, "double does not support CAS");

// The common ABIX widths must be lock-free.
static_assert(is_always_lock_free<uint32_t>, "uint32 must be lock-free");
static_assert(is_always_lock_free<uint64_t>, "uint64 must be lock-free");
static_assert(is_always_lock_free<void *>, "pointers must be lock-free");

UTest case_1934{"36.atomic load/store", tag{"[atomic]"}, [] {
                    uint64_t value = 0;
                    store_release(&value, uint64_t{0X1122334455667788ULL});
                    expect(fatal(static_cast<bool>(load_acquire(&value) == 0X1122334455667788ULL)));
                    store_relaxed(&value, uint64_t{1});
                    expect(fatal(static_cast<bool>(load_relaxed(&value) == 1ULL)));

                    int target = 5;
                    int *slot = nullptr;
                    store_release(&slot, &target);
                    expect(fatal(static_cast<bool>(load_acquire(&slot) == &target)));
                }};

UTest case_2338{"37.atomic read-modify-write returns the new value", tag{"[atomic]"}, [] {
                    uint32_t counter = 0;
                    expect(fatal(static_cast<bool>(inc_relaxed(&counter) == 1U)));
                    expect(fatal(static_cast<bool>(inc_acq_rel(&counter) == 2U)));
                    expect(fatal(static_cast<bool>(dec_relaxed(&counter) == 1U)));
                    expect(fatal(static_cast<bool>(dec_acq_rel(&counter) == 0U)));
                    expect(fatal(static_cast<bool>(dec_seq_cst(&counter) == std::numeric_limits<uint32_t>::max())));

                    uint32_t slot = 7;
                    expect(fatal(static_cast<bool>(exchange_acq_rel(&slot, uint32_t{9}) == 7U)));
                    expect(fatal(static_cast<bool>(slot == 9U)));

                    int target = 1;
                    int *ptr = nullptr;
                    expect(fatal(static_cast<bool>(exchange_acq_rel(&ptr, &target) == nullptr)));
                    expect(fatal(static_cast<bool>(ptr == &target)));
                }};

UTest case_2899{"38.atomic compare-exchange updates expected on failure", tag{"[atomic]"}, [] {
                    uint32_t value = 5;
                    uint32_t expected = 0;   // stale
                    expect(fatal(static_cast<bool>(!(compare_exchange(&value, expected, uint32_t{9})))));
                    expect(fatal(static_cast<bool>(expected == 5U)));   // observed value written back for a retry
                    expect(fatal(static_cast<bool>(value == 5U)));

                    expect(fatal(static_cast<bool>(compare_exchange(&value, expected, uint32_t{9}))));
                    expect(fatal(static_cast<bool>(value == 9U)));

                    expect(fatal(static_cast<bool>(!(cas_relaxed(&value, uint32_t{1}, uint32_t{2})))));
                    expect(fatal(static_cast<bool>(cas_relaxed(&value, uint32_t{9}, uint32_t{2}))));
                    expect(fatal(static_cast<bool>(value == 2U)));
                }};
