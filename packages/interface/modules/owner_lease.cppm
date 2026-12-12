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



// The owner/lease ABI records live in `SKL/ABIX/CABI/OwnerLease.h`. This
// wrapper keeps the C++ conveniences that used to sit next to those records:
// the layout assertions that need `static_assert`/`alignof`. The
// `abix_status` -> `ErrorCode` mapping now lives in `skl.abix.error`.

module;
#include <stddef.h>
#include "SKL/ABIX/CABI/OwnerLease.h"

export module skl.abix.interface:owner.lease;
import std.compat;
import skl.abix.error;
import skl.abix.conf;

export namespace skl::abix {

[[nodiscard]] constexpr bool is_success(abix_status status) noexcept { return status == ABIX_SUCCESS; }

static_assert(ABIX_OWNER_LEASE_ABI_VERSION == version_number(0, 2, 0), "owner/lease ABI v0.2.0 layout");
static_assert(ABIX_OWNER_ABI_VERSION == version_number(0, 1, 0), "owner handle ABI v0.1.0 layout");
static_assert(ABIX_LEASE_API_VERSION == version_number(0, 1, 0), "lease API v0.1.0 layout");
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

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
static_assert(offsetof(abix_owner_handle, destroy) == 16, "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, module_instance) == 24, "abix_owner_handle layout changed");
static_assert(sizeof(abix_owner_handle) == 32, "abix_owner_handle layout changed");
static_assert(alignof(abix_owner_handle) == 8, "abix_owner_handle alignment changed");
static_assert(sizeof(abix_owner_lease) == 40, "abix_owner_lease layout changed");
static_assert(alignof(abix_owner_lease) == 8, "abix_owner_lease alignment changed");
#endif

}   // namespace skl::abix
