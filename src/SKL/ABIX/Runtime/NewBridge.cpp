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

// Opt-in process-wide operator new/delete bridge.
//
// This translation unit is deliberately NOT part of abix-runtime-rcu or any
// other shared library. It is built only for the `abix-new-bridge` STATIC
// target, which a freestanding static/single-CRT application links explicitly.
// See docs/abix/new-bridge.md before enabling it:
//
//   * exactly one allocator interposer may exist in the process;
//   * abix_allocator_set() must run before any static object allocation;
//   * the runtime library must stay loaded for the whole process lifetime;
//   * the host allocator must not call operator new/delete (recursion).
//
// A shared-library deployment must not link this target: replacing operator new
// in a DSO is process-wide on ELF and CRT-local on Windows, so allocation and
// deallocation can cross module heaps.

#include <stddef.h>
#include <stdlib.h>

#include <cstddef>
#include <new>

#include "SKL/ABIX/CABI/Allocator.h"

namespace {

void *bridge_allocate(size_t size, size_t align) noexcept {
    if (size == 0) size = 1;
    return ::abix_allocator_alloc(size, align);
}

[[noreturn]] void bridge_oom() noexcept {
#if defined(__cpp_exceptions)
    throw std::bad_alloc{};
#else
    ::abort();
#endif
}

[[nodiscard]] bool bridge_aligned_ok(std::align_val_t align) noexcept {
    const size_t value = static_cast<size_t>(align);
    return value != 0 && (value & (value - 1)) == 0;
}

}   // namespace

void *operator new(std::size_t size) {
    void *p = bridge_allocate(size, alignof(std::max_align_t));
    if (p == nullptr) bridge_oom();
    return p;
}

void *operator new[](std::size_t size) {
    void *p = bridge_allocate(size, alignof(std::max_align_t));
    if (p == nullptr) bridge_oom();
    return p;
}

void *operator new(std::size_t size, const std::nothrow_t &) noexcept {
    return bridge_allocate(size, alignof(std::max_align_t));
}

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept {
    return bridge_allocate(size, alignof(std::max_align_t));
}

void *operator new(std::size_t size, std::align_val_t align) {
    if (!bridge_aligned_ok(align)) bridge_oom();
    void *p = bridge_allocate(size, static_cast<size_t>(align));
    if (p == nullptr) bridge_oom();
    return p;
}

void *operator new[](std::size_t size, std::align_val_t align) {
    if (!bridge_aligned_ok(align)) bridge_oom();
    void *p = bridge_allocate(size, static_cast<size_t>(align));
    if (p == nullptr) bridge_oom();
    return p;
}

void *operator new(std::size_t size, std::align_val_t align, const std::nothrow_t &) noexcept {
    if (!bridge_aligned_ok(align)) return nullptr;
    return bridge_allocate(size, static_cast<size_t>(align));
}

void *operator new[](std::size_t size, std::align_val_t align, const std::nothrow_t &) noexcept {
    if (!bridge_aligned_ok(align)) return nullptr;
    return bridge_allocate(size, static_cast<size_t>(align));
}

void operator delete(void *ptr) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr) noexcept { ::abix_allocator_free(ptr); }

void operator delete(void *ptr, std::size_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr, std::size_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete(void *ptr, const std::nothrow_t &) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr, const std::nothrow_t &) noexcept { ::abix_allocator_free(ptr); }

void operator delete(void *ptr, std::align_val_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr, std::align_val_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete(void *ptr, std::size_t, std::align_val_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr, std::size_t, std::align_val_t) noexcept { ::abix_allocator_free(ptr); }

void operator delete(void *ptr, std::align_val_t, const std::nothrow_t &) noexcept { ::abix_allocator_free(ptr); }

void operator delete[](void *ptr, std::align_val_t, const std::nothrow_t &) noexcept { ::abix_allocator_free(ptr); }
