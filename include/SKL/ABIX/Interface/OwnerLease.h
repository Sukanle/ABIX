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
#ifndef SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H
#define SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/CABI/OwnerLease.h"

// The owner/lease ABI records live in `SKL/ABIX/CABI/OwnerLease.h`. This
// wrapper keeps the C++ conveniences that used to sit next to those records:
// the `abix_status` -> `ErrorCode` mapping and the layout assertions that need
// `static_assert`/`alignof`. A C consumer includes the CABI header directly.

#ifdef __cplusplus
#  include "SKL/ABIX/Error/ErrorCode.h"

namespace skl::abix {

[[nodiscard]] constexpr ErrorCode to_error_code(abix_status status) noexcept {
    switch (status) {
        case ABIX_SUCCESS:            return success();
        case ABIX_ERROR_INVALID:      return ErrorCode{call_domain, 7, 0};     // CallError::invalid
        case ABIX_ERROR_NOT_FOUND:    return ErrorCode{module_domain, 7, 0};   // ModuleStatus::not_registered
        case ABIX_ERROR_STALE_HANDLE: return ErrorCode{call_domain, 5, 0};     // CallError::stale_handle
        case ABIX_ERROR_BUSY:         return ErrorCode{module_domain, 8, 0};   // ModuleStatus::busy
        case ABIX_ERROR_UNLOADING:    return ErrorCode{call_domain, 9, 0};     // CallError::unloading
    }
    return ErrorCode{call_domain, static_cast<int32_t>(status), 0};
}

[[nodiscard]] constexpr bool is_success(abix_status status) noexcept { return status == ABIX_SUCCESS; }

static_assert(ABIX_OWNER_LEASE_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 2, 0), "owner/lease ABI v0.2.0 layout");
static_assert(ABIX_OWNER_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "owner handle ABI v0.1.0 layout");
static_assert(ABIX_LEASE_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "lease API v0.1.0 layout");
static_assert(ABIX_SUCCESS == 0, "abix_status values are a stable C ABI");
static_assert(ABIX_ERROR_UNLOADING == 5, "abix_status values are a stable C ABI");
static_assert(is_success(to_error_code(ABIX_SUCCESS)), "ABIX_SUCCESS maps to canonical success");
static_assert(!is_success(to_error_code(ABIX_ERROR_BUSY)), "ABIX_ERROR_BUSY maps to failure");

static_assert(offsetof(abix_owner_handle, object) == 0, "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, mode) == sizeof(void *), "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4, "abix_owner_handle layout changed");
static_assert(alignof(abix_owner_handle) >= alignof(void *), "abix_owner_handle alignment changed");
static_assert(sizeof(abix_owner_handle) >= sizeof(void *) + 8 + sizeof(void *), "abix_owner_handle size changed");
static_assert(offsetof(abix_owner_lease, owner) == 0, "abix_owner_lease layout changed");
static_assert(offsetof(abix_owner_lease, lease) == sizeof(abix_owner_handle), "abix_owner_lease layout changed");

#  if UINTPTR_MAX == UINT64_MAX
static_assert(offsetof(abix_owner_handle, destroy) == 16, "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, module_instance) == 24, "abix_owner_handle layout changed");
static_assert(sizeof(abix_owner_handle) == 32, "abix_owner_handle layout changed");
static_assert(alignof(abix_owner_handle) == 8, "abix_owner_handle alignment changed");
static_assert(sizeof(abix_owner_lease) == 40, "abix_owner_lease layout changed");
static_assert(alignof(abix_owner_lease) == 8, "abix_owner_lease alignment changed");
#  endif

}   // namespace skl::abix
#endif

#endif   // SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H
