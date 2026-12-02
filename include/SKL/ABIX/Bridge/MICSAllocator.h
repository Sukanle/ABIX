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
#ifndef SKL_ABIX_BRIDGE_MICS_ALLOCATOR_H
#define SKL_ABIX_BRIDGE_MICS_ALLOCATOR_H

#include "SKL/ABIX/Util/Allocator.h"
#include "SKL/MICS/Util/Allocator.h"

namespace skl::abix::bridge {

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

// The direction is deliberate: ABIX owns the process-wide allocator ABI, MICS
// consumes it through the small alloc_policy injection point. Do not make
// abix_allocator an alias of alloc_policy; the former has set-once, temporary
// and C ABI semantics that the latter does not.
inline const skl::mics::util::alloc_policy &mics_allocator_policy() noexcept {
    static const skl::mics::util::alloc_policy policy{&detail::mics_allocate, &detail::mics_deallocate, nullptr};
    return policy;
}

// Use this for short-lived MICS scratch tables; it falls back to the persistent
// pair when the host did not install a temporary pair.
inline const skl::mics::util::alloc_policy &mics_temporary_allocator_policy() noexcept {
    static const skl::mics::util::alloc_policy policy{
        &detail::mics_allocate_temporary, &detail::mics_deallocate_temporary, nullptr};
    return policy;
}

}   // namespace skl::abix::bridge

#endif   // SKL_ABIX_BRIDGE_MICS_ALLOCATOR_H
