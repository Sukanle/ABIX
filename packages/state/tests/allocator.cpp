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

#include "SKL/ABIX/CABI/Allocator.h"

export module skl.abix.test.state_tests_allocator;

import std.compat;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::UTest;

namespace {

size_t g_allocations = 0;

void *test_allocate(void *, size_t size, size_t) {
    ++g_allocations;
    return std::malloc(size);
}

void test_deallocate(void *, void *ptr) { std::free(ptr); }

}   // namespace

UTest allocator_is_process_wide{"the allocator is installed once and is the only definition site", [] {
                                    expect(abix_allocator_get() == nullptr);

                                    const abix_allocator table{
                                        ABIX_ALLOCATOR_ABI_VERSION,
                                        sizeof(abix_allocator),
                                        nullptr,
                                        test_allocate,
                                        test_deallocate,
                                        nullptr,
                                        nullptr,
                                        nullptr,
                                    };

                                    expect(abix_allocator_set(&table) == ABIX_ALLOCATOR_OK);
                                    const abix_allocator *installed = abix_allocator_get();
                                    expect(installed != nullptr);
                                    expect(installed->allocate == test_allocate);

                                    void *p = abix_allocator_alloc(16, alignof(void *));
                                    expect(p != nullptr);
                                    expect(g_allocations == 1);

                                    abix_allocator_free(p);
                                    expect(abix_allocator_set(&table) == ABIX_ALLOCATOR_ALREADY_SET);
                                }};
