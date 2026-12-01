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
#ifndef SKL_ABIX_UTIL_MEM_H
#define SKL_ABIX_UTIL_MEM_H

#include <stddef.h>
#include <stdint.h>

#include <cstddef>
#include <string.h>

#include <new>
#include <type_traits>
#include <utility>

#include "SKL/ABIX/Util/Allocator.h"
#include "SKL/ABIX/Util/Config.h"

namespace skl::abix::mem {

// All ABIX-internal allocation goes through the process-wide abix_allocator
// table. The default implementation delegates to MICS's aligned malloc/free;
// a host installs its own table with abix_allocator_set() before creating any
// ABIX object.

inline void *alloc_aligned(size_t n, size_t align) noexcept { return ::abix_allocator_alloc(n, align); }

inline void *alloc_temporary_aligned(size_t n, size_t align) noexcept {
    return ::abix_allocator_alloc_temporary(n, align);
}

inline void *alloc(size_t n) noexcept { return alloc_aligned(n, alignof(std::max_align_t)); }

inline void *alloc_temporary(size_t n) noexcept { return alloc_temporary_aligned(n, alignof(std::max_align_t)); }

inline void *zalloc(size_t n) noexcept {
    void *p = alloc(n);
    if (p) memset(p, 0, n);
    return p;
}

inline void *alloc_array(size_t count, size_t elem, size_t align = alignof(std::max_align_t)) noexcept {
    if (elem != 0 && count > SIZE_MAX / elem) return nullptr;
    return alloc_aligned(count * elem, align);
}

inline void *alloc_array_temporary(size_t count, size_t elem, size_t align = alignof(std::max_align_t)) noexcept {
    if (elem != 0 && count > SIZE_MAX / elem) return nullptr;
    return alloc_temporary_aligned(count * elem, align);
}

inline void dealloc_aligned(void *p) noexcept {
    if (p) ::abix_allocator_free(p);
}

inline void dealloc(void *p) noexcept { dealloc_aligned(p); }

inline void dealloc_temporary_aligned(void *p) noexcept {
    if (p) ::abix_allocator_free_temporary(p);
}

inline void dealloc_temporary(void *p) noexcept { dealloc_temporary_aligned(p); }

// Placement construction helpers for the fixed-capacity runtime objects. The
// destructor is paired with the same allocator that produced the storage.
template<typename T, typename... Args>
inline T *create(Args &&...args) noexcept {
    void *p = alloc_aligned(sizeof(T), alignof(T));
    if (!p) return nullptr;
    return ::new (p) T{static_cast<Args &&>(args)...};
}

template<typename T>
inline void destroy(T *p) noexcept {
    if (!p) return;
    p->~T();
    dealloc_aligned(p);
}

template<typename T, typename... Args>
inline T *create_temporary(Args &&...args) noexcept {
    void *p = alloc_temporary_aligned(sizeof(T), alignof(T));
    if (!p) return nullptr;
    return ::new (p) T{static_cast<Args &&>(args)...};
}

template<typename T>
inline void destroy_temporary(T *p) noexcept {
    if (!p) return;
    p->~T();
    dealloc_temporary_aligned(p);
}

}   // namespace skl::abix::mem

#endif   // SKL_ABIX_UTIL_MEM_H
