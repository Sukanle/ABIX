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

// C `abix_status` -> C++ `ErrorCode` mapping. Loader diagnostics keep the C
// status value as the `LOADER_DOMAIN` payload; `dll::CallError` folds onto the
// same identity, so a C consumer and a C++ consumer round-trip the same failure.

module;
#include "SKL/ABIX/CABI/Status.h"

export module skl.abix.error:loader.mapping;
import std.compat;
import :diagnostics;
import :domain;
import :error.code;
import :mapping;

export namespace skl::abix {

[[nodiscard]] constexpr ErrorCode to_error_code(abix_status status) noexcept {
    // The owner/lease values keep their historical identity.
    switch (status) {
        case ABIX_SUCCESS:                    return success();
        case ABIX_ERROR_INVALID:              return ErrorCode{CALL_DOMAIN, 7, 0};     // CallError::invalid
        case ABIX_ERROR_NOT_FOUND:            return ErrorCode{MODULE_DOMAIN, 7, 0};   // ModuleStatus::not_registered
        case ABIX_ERROR_STALE_HANDLE:         return ErrorCode{CALL_DOMAIN, 5, 0};     // CallError::stale_handle
        case ABIX_ERROR_BUSY:                 return ErrorCode{MODULE_DOMAIN, 8, 0};   // ModuleStatus::busy
        case ABIX_ERROR_UNLOADING:            return ErrorCode{CALL_DOMAIN, 9, 0};     // CallError::unloading
        case ABIX_ERROR_LOADER_MISSING:
        case ABIX_ERROR_LOADER_ABI_MISMATCH:
        case ABIX_ERROR_METADATA_UNAVAILABLE:
        case ABIX_ERROR_IMAGE_INVALID:
        case ABIX_ERROR_RESOLVER_MISSING:
        case ABIX_ERROR_INTEGRITY_FAILED:
        case ABIX_ERROR_OUT_OF_MEMORY:        return loader_error_code(status);
        default:                              return ErrorCode{CALL_DOMAIN, static_cast<int32_t>(status), 0};
    }
}

static_assert(is_success(to_error_code(ABIX_SUCCESS)), "abix_status success must map to success");
static_assert(
    to_error_code(ABIX_ERROR_LOADER_MISSING).domain == LOADER_DOMAIN, "abix_status must use the loader domain");
static_assert(to_error_code(ABIX_ERROR_LOADER_MISSING).value == 6, "abix_status values must be preserved");
static_assert(to_error_code(ABIX_ERROR_INTEGRITY_FAILED).value == 11, "abix_status values must be preserved");
static_assert(to_error_code(ABIX_ERROR_OUT_OF_MEMORY).value == 12, "abix_status values must be preserved");
static_assert(to_error_code(dll::CallError::LOADER_MISSING) == to_error_code(ABIX_ERROR_LOADER_MISSING),
    "C and C++ loader diagnostics must share one identity");
static_assert(to_error_code(dll::CallError::INTEGRITY_FAILED) == to_error_code(ABIX_ERROR_INTEGRITY_FAILED),
    "C and C++ loader diagnostics must share one identity");

}   // namespace skl::abix
