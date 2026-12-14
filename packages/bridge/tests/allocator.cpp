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
#include "SKL/ABIX/Macros.h"
#include <atomic>
#include <cstring>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#  include <malloc.h>
#endif

export module skl.abix.test.bridge_tests_allocator;

import abix.test.support;
import skl.abix.bridge;
import skl.abix.dll;
import skl.abix.interface;
import skl.abix.runtime;
import skl.abix.utils;
import skl.mics.runtime;
import skl.mics.utils;
import std.compat;

using abix::test::dll_path;

// Standalone allocator ABI probe.
//
// Each mode runs in its own process because the allocator is set-once and the
// first ABIX allocation seals the default path. The test deliberately avoids
// Catch2 so no framework or test fixture can allocate through ABIX first.

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::printf("[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

struct Counters {
    std::atomic<size_t> allocations{0};
    std::atomic<size_t> deallocations{0};
    std::atomic<size_t> live{0};
};

void *allocate_aligned(size_t size, size_t align) noexcept {
    if (size == 0) size = 1;
    if (align < sizeof(void *)) align = sizeof(void *);
#if defined(_WIN32)
    return _aligned_malloc(size, align);
#else
    void *p = nullptr;
    if (::posix_memalign(&p, align, size) != 0) return nullptr;
    return p;
#endif
}

void free_aligned(void *p) noexcept {
#if defined(_WIN32)
    if (p) _aligned_free(p);
#else
    if (p) ::free(p);
#endif
}

void *counted_allocate(void *context, size_t size, size_t align) noexcept {
    auto *counters = static_cast<Counters *>(context);
    void *p = allocate_aligned(size, align);
    if (p) {
        counters->allocations.fetch_add(1, std::memory_order_relaxed);
        counters->live.fetch_add(1, std::memory_order_relaxed);
    }
    return p;
}

void counted_deallocate(void *context, void *p) noexcept {
    if (p == nullptr) return;
    auto *counters = static_cast<Counters *>(context);
    free_aligned(p);
    counters->deallocations.fetch_add(1, std::memory_order_relaxed);
    counters->live.fetch_sub(1, std::memory_order_relaxed);
}

abix_allocator make_allocator(Counters *persistent, Counters *temporary = nullptr) noexcept {
    abix_allocator allocator{};
    allocator.abi_version = ABIX_ALLOCATOR_ABI_VERSION;
    allocator.struct_size = sizeof(abix_allocator);
    allocator.context = persistent;
    allocator.allocate = &counted_allocate;
    allocator.deallocate = &counted_deallocate;
    if (temporary != nullptr) {
        allocator.temporary_context = temporary;
        allocator.allocate_temporary = &counted_allocate;
        allocator.deallocate_temporary = &counted_deallocate;
    }
    return allocator;
}

void exercise_persistent(const char *label) {
    Counters persistent;
    Counters temporary;
    abix_allocator allocator = make_allocator(&persistent, std::strcmp(label, "split") == 0 ? &temporary : nullptr);
    CHECK(abix_allocator_set(&allocator) == ABIX_ALLOCATOR_OK);
    CHECK(abix_allocator_get() != nullptr);
    CHECK(abix_allocator_get()->context == &persistent);

    // A Closure is a persistent object: it uses the persistent pair even when a
    // temporary pair is installed.
    {
        skl::abix::runtime::Closure<int(int)> closure = [](int value) { return value + 1; };
        CHECK(closure(41) == 42);
        CHECK(persistent.live.load() == 1);
    }
    CHECK(persistent.live.load() == 0);

    // ModuleControl's private wait state is persistent for the control's life.
    {
        skl::abix::poly::ModuleControl control;
        CHECK(persistent.live.load() == 1);
    }
    CHECK(persistent.live.load() == 0);

    // Owned handle text (Function name, Object path) uses the persistent pair.
    {
        skl::abix::OwnedText text;
        CHECK(text.assign("allocator"));
        CHECK(std::strcmp(text.c_str(), "allocator") == 0);
        CHECK(persistent.live.load() == 1);
    }
    CHECK(persistent.live.load() == 0);

    // Temporary creation: with a temporary pair it must use that pair; without
    // one it must fall back to the persistent pair.
    const size_t persistent_before = persistent.allocations.load();
    const size_t temporary_before = temporary.allocations.load();
    void *p = abix_allocator_alloc_temporary(64, 16);
    CHECK(p != nullptr);
    abix_allocator_free_temporary(p);
    if (std::strcmp(label, "split") == 0) {
        CHECK(temporary.allocations.load() == temporary_before + 1);
        CHECK(temporary.deallocations.load() == 1);
        CHECK(persistent.allocations.load() == persistent_before);
    } else {
        CHECK(persistent.allocations.load() == persistent_before + 1);
    }

    // Set-once: a second install is rejected.
    CHECK(abix_allocator_set(&allocator) == ABIX_ALLOCATOR_ALREADY_SET);
    CHECK(persistent.live.load() == 0);
    CHECK(temporary.live.load() == 0);

    // The loader path: Object Control/Image and Function's owned name are all
    // persistent allocations. The immortal RCU domain is also persistent and is
    // intentionally never released, so live is not expected to return to zero
    // after this block.
    const size_t before_load = persistent.allocations.load();
    {
        skl::abix::dll::Object lib;
        CHECK(lib.load(dll_path("math_dll").c_str()));
        skl::abix::dll::Function<int(int, int)> add(lib, "add");
        CHECK(add.valid());
        CHECK(*add.call(2, 3) == 5);
    }
    CHECK(persistent.allocations.load() > before_load);
    CHECK(persistent.deallocations.load() > 0);
}

void exercise_late_set() {
    // Force the default path before installing anything.
    void *p = abix_allocator_alloc(32, 8);
    CHECK(p != nullptr);
    CHECK(abix_allocator_get() == nullptr);

    Counters persistent;
    abix_allocator allocator = make_allocator(&persistent);
    CHECK(abix_allocator_set(&allocator) == ABIX_ALLOCATOR_TOO_LATE);
    CHECK(abix_allocator_get() == nullptr);
    abix_allocator_free(p);
}

void exercise_invalid() {
    Counters persistent;
    abix_allocator allocator = make_allocator(&persistent);

    abix_allocator broken = allocator;
    broken.allocate = nullptr;
    CHECK(abix_allocator_set(&broken) == ABIX_ALLOCATOR_INVALID);

    broken = allocator;
    broken.struct_size = sizeof(abix_allocator) - 1;
    CHECK(abix_allocator_set(&broken) == ABIX_ALLOCATOR_INVALID);

    broken = allocator;
    broken.allocate_temporary = &counted_allocate;
    CHECK(abix_allocator_set(&broken) == ABIX_ALLOCATOR_INVALID);

    CHECK(abix_allocator_set(&allocator) == ABIX_ALLOCATOR_OK);
    CHECK(abix_allocator_get() != nullptr);
}

void exercise_mics_bridge() {
    Counters persistent;
    Counters temporary;
    abix_allocator allocator = make_allocator(&persistent, &temporary);
    CHECK(abix_allocator_set(&allocator) == ABIX_ALLOCATOR_OK);

    // MICS containers consume ABIX's process-wide allocator through the
    // alloc_policy adapter. The container does not own a second memory domain.
    {
        skl::mics::utils::vector_builder<int> builder(skl::abix::bridge::mics_allocator_policy());
        CHECK(builder.push_back(1));
        CHECK(builder.push_back(2));
        auto values = std::move(builder).build();
        CHECK(values.size() == 2);
        CHECK(persistent.live.load() == 1);
    }
    CHECK(persistent.live.load() == 0);

    // Temporary MICS scratch storage uses the temporary pair, not the
    // persistent one.
    {
        skl::mics::utils::vector_builder<int> builder(skl::abix::bridge::mics_temporary_allocator_policy());
        CHECK(builder.push_back(3));
        auto values = std::move(builder).build();
        CHECK(values.size() == 1);
        CHECK(temporary.live.load() == 1);
        CHECK(persistent.live.load() == 0);
    }
    CHECK(temporary.live.load() == 0);

    // TypeStorage is the explicit owner for borrowed TypeInfo tables; it must
    // route its allocations through the same ABIX policy.
    {
        skl::mics::rt::TypeStorage storage =
            skl::mics::rt::TypeStorage::from_policy(skl::abix::bridge::mics_allocator_policy());
        int values[] = {1, 2, 3};
        auto view = storage.own(skl::mics::utils::as_span(values));
        CHECK(view.size() == 3);
        CHECK(persistent.live.load() == 1);
    }
    CHECK(persistent.live.load() == 0);
}

void exercise_default() {
    CHECK(abix_allocator_get() == nullptr);
    void *p = abix_allocator_alloc(64, 8);
    CHECK(p != nullptr);
    abix_allocator_free(p);

    p = abix_allocator_alloc_temporary(64, 16);
    CHECK(p != nullptr);
    abix_allocator_free_temporary(p);
}

}   // namespace

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "default";
    if (std::strcmp(mode, "default") == 0) {
        exercise_default();
    } else if (std::strcmp(mode, "persistent") == 0) {
        exercise_persistent("persistent");
    } else if (std::strcmp(mode, "split") == 0) {
        exercise_persistent("split");
    } else if (std::strcmp(mode, "late") == 0) {
        exercise_late_set();
    } else if (std::strcmp(mode, "invalid") == 0) {
        exercise_invalid();
    } else if (std::strcmp(mode, "mics") == 0) {
        exercise_mics_bridge();
    } else {
        std::printf("unknown mode: %s\n", mode);
        return 2;
    }

    if (failures != 0) {
        std::printf("%s: %d failure(s)\n", mode, failures);
        return 1;
    }
    std::printf("%s: ok\n", mode);
    return 0;
}
