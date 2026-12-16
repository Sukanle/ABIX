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
#include "SKL/ABIX/CABI/Allocator.h"

export module skl.abix.bridge:mics;
import std.compat;
import skl.abix.model;
import skl.mics.runtime;
import skl.mics.utils;

namespace detail {

inline void *mics_allocate(size_t size, size_t align, void * /*context*/) noexcept {
    return ::abix_allocator_alloc(size, align);
}

inline void mics_deallocate(void *ptr, void * /*context*/) noexcept { ::abix_allocator_free(ptr); }

inline void *mics_allocate_temporary(size_t size, size_t align, void * /*context*/) noexcept {
    return ::abix_allocator_alloc_temporary(size, align);
}

inline void mics_deallocate_temporary(void *ptr, void * /*context*/) noexcept { ::abix_allocator_free_temporary(ptr); }

}   // namespace detail


export namespace skl::abix::bridge {

// This conversion is intentionally explicit even though both values have the
// same representation. It prevents accidental truncation at the API boundary.
constexpr skl::mics::rt::TypeId to_mics_type_id(model::TypeId id) noexcept { return {id.lo, id.hi}; }

constexpr model::TypeId to_abix_type_id(skl::mics::rt::TypeId id) noexcept { return {id.lo, id.hi}; }

static_assert(sizeof(model::TypeId) == sizeof(skl::mics::rt::TypeId),
    "ABIX and MICS TypeId representations must remain compatible");


// The direction is deliberate: ABIX owns the process-wide allocator ABI, MICS
// consumes it through the small alloc_policy injection point. Do not make
// abix_allocator an alias of alloc_policy; the former has set-once, temporary
// and C ABI semantics that the latter does not.
inline const skl::mics::utils::alloc_policy &mics_allocator_policy() noexcept {
    static const skl::mics::utils::alloc_policy policy{detail::mics_allocate, detail::mics_deallocate, nullptr};
    return policy;
}

// Use this for short-lived MICS scratch tables; it falls back to the persistent
// pair when the host did not install a temporary pair.
inline const skl::mics::utils::alloc_policy &mics_temporary_allocator_policy() noexcept {
    static const skl::mics::utils::alloc_policy policy{
        detail::mics_allocate_temporary, detail::mics_deallocate_temporary, nullptr};
    return policy;
}

}   // namespace skl::abix::bridge
