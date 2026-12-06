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
#ifndef SKL_ABIX_LOADER_ALLOCATOR_H
#define SKL_ABIX_LOADER_ALLOCATOR_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

namespace skl::abix::loader {

// Allocation policy for the loader layer.
//
// `ABIX::loader` deliberately does not use `libabix-runtime`'s process-wide
// allocator: a host that only wants dlopen/dlsym must not be forced to link the
// runtime. The default pair below calls malloc/free. A host that already owns a
// memory domain can inject its own pair; the same `AllocatorOps` value is used
// for every allocation `loader::Module` makes (currently the diagnostic path
// copy and the Windows UTF-16 conversion buffer), and the module frees with the
// matching `free`.
//
// `alloc` must return storage aligned to `align`; `align` is a power of two and
// at least `sizeof(void *)`. Both callbacks must be noexcept.
struct AllocatorOps {
    void *(*alloc)(size_t size, size_t align, void *ctx) noexcept = nullptr;
    void (*free)(void *p, void *ctx) noexcept = nullptr;
    void *ctx = nullptr;
};

namespace detail {

inline size_t normalize_align(size_t align) noexcept {
    constexpr size_t minimum = sizeof(void *);
    if (align < minimum) align = minimum;
    if ((align & (align - 1)) == 0) return align;
    size_t normalized = minimum;
    while (normalized < align && normalized <= (SIZE_MAX >> 1))
        normalized <<= 1;
    return normalized;
}

// Default aligned allocation: over-allocate a small header so `free` does not
// need to know either the size or the alignment. This stays header-only and
// works with plain malloc/free on every hosted platform.
//
// A freestanding profile has no `malloc` declaration. The loader still compiles
// there (the umbrella includes dll::Object), but the default allocator is empty:
// callers must inject `AllocatorOps` or use `contract` / `lifetime` only.
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__
inline void *default_alloc(size_t size, size_t align, void *) noexcept {
    if (size == 0) return nullptr;
    align = normalize_align(align);
    if (size > SIZE_MAX - align - sizeof(void *)) return nullptr;
    void *raw = ::malloc(size + align + sizeof(void *));
    if (raw == nullptr) return nullptr;
    const uintptr_t base = reinterpret_cast<uintptr_t>(raw) + sizeof(void *);
    const uintptr_t aligned = (base + align - 1) & ~static_cast<uintptr_t>(align - 1);
    auto *slot = reinterpret_cast<void **>(aligned - sizeof(void *));
    *slot = raw;
    return reinterpret_cast<void *>(aligned);
}

inline void default_free(void *p, void *) noexcept {
    if (p == nullptr) return;
    auto *slot = reinterpret_cast<void **>(reinterpret_cast<uintptr_t>(p) - sizeof(void *));
    ::free(*slot);
}
#endif

}   // namespace detail

inline AllocatorOps default_allocator() noexcept {
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__
    return AllocatorOps{detail::default_alloc, detail::default_free, nullptr};
#else
    return AllocatorOps{};
#endif
}

inline bool valid_allocator(const AllocatorOps &allocator) noexcept {
    return allocator.alloc != nullptr && allocator.free != nullptr;
}

}   // namespace skl::abix::loader

#endif   // SKL_ABIX_LOADER_ALLOCATOR_H
