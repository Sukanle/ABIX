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

export module skl.abix.error:domain;
import std.compat;

export namespace skl::abix {

// Error domains use the same 64-bit layout as EPCD, but ABIX keeps its own
// definition: the runtime must not include or link EPCD.
//
//   63..60  owner kind (1 = SKL ecosystem)
//   59..48  module id
//   47..0   local domain id
//
// A released DomainId is permanent. Allocating a new one never reuses the
// identity of a removed domain.
using DomainId = uint64_t;

inline constexpr DomainId INVALID_DOMAIN = 0;

inline constexpr DomainId DOMAIN_OWNER_MASK = 0XF000000000000000ULL;
inline constexpr DomainId DOMAIN_MODULE_MASK = 0X0FFF000000000000ULL;
inline constexpr DomainId DOMAIN_LOCAL_MASK = 0X0000FFFFFFFFFFFFULL;

inline constexpr unsigned DOMAIN_OWNER_SHIFT = 60;
inline constexpr unsigned DOMAIN_MODULE_SHIFT = 48;

inline constexpr DomainId DOMAIN_MODULE_MAX = 0X0FFF;
inline constexpr DomainId OWNER_SKL = 1;
inline constexpr DomainId SKL_DOMAIN_MASK = OWNER_SKL << DOMAIN_OWNER_SHIFT;

// Build a domain id inside the SKL mask. Only the mask layout is shared with
// EPCD; the module id and local id are allocated by the owning module.
[[nodiscard]] constexpr DomainId make_skl_domain(uint16_t module_id, uint64_t local_id) noexcept {
    return SKL_DOMAIN_MASK
         | ((static_cast<DomainId>(module_id) & DOMAIN_MODULE_MAX) << DOMAIN_MODULE_SHIFT)
         | (local_id & DOMAIN_LOCAL_MASK);
}

[[nodiscard]] constexpr bool is_valid_domain(DomainId id) noexcept { return id != INVALID_DOMAIN; }

[[nodiscard]] constexpr DomainId domain_owner(DomainId id) noexcept {
    return (id & DOMAIN_OWNER_MASK) >> DOMAIN_OWNER_SHIFT;
}

[[nodiscard]] constexpr DomainId domain_module(DomainId id) noexcept {
    return (id & DOMAIN_MODULE_MASK) >> DOMAIN_MODULE_SHIFT;
}

[[nodiscard]] constexpr DomainId domain_local(DomainId id) noexcept { return id & DOMAIN_LOCAL_MASK; }

[[nodiscard]] constexpr bool is_skl_domain(DomainId id) noexcept {
    return is_valid_domain(id) && domain_owner(id) == OWNER_SKL;
}

// ABIX module allocation. WCAS already owns module 0x001; the SKL allocation
// table is documented in memory/error-abi.md and must not be changed once a
// value has been released.
inline constexpr uint16_t ABIX_MODULE_ID = 0X002;

inline constexpr DomainId CALL_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 1);
inline constexpr DomainId INTERFACE_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 2);
inline constexpr DomainId MODULE_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 3);
inline constexpr DomainId MANIFEST_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 4);
inline constexpr DomainId LIFECYCLE_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 5);
inline constexpr DomainId LOADER_DOMAIN = make_skl_domain(ABIX_MODULE_ID, 6);

static_assert(CALL_DOMAIN == 0X1002000000000001ULL, "ABIX call domain id changed");
static_assert(INTERFACE_DOMAIN == 0X1002000000000002ULL, "ABIX interface domain id changed");
static_assert(MODULE_DOMAIN == 0X1002000000000003ULL, "ABIX module domain id changed");
static_assert(MANIFEST_DOMAIN == 0X1002000000000004ULL, "ABIX manifest domain id changed");
static_assert(LIFECYCLE_DOMAIN == 0X1002000000000005ULL, "ABIX lifecycle domain id changed");
static_assert(domain_module(CALL_DOMAIN) == ABIX_MODULE_ID, "ABIX module id is encoded in every ABIX domain");
static_assert(domain_local(LIFECYCLE_DOMAIN) == 5, "ABIX local domain ids are contiguous");
static_assert(domain_local(LOADER_DOMAIN) == 6, "ABIX local domain ids are contiguous");
static_assert(is_skl_domain(CALL_DOMAIN), "ABIX domains live inside the SKL owner mask");

}   // namespace skl::abix
