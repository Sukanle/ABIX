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
#include "SKL/ABIX/CABI/Status.h"

export module skl.abix.error:mapping;
import std.compat;
import :diagnostics;
import :error.code;
import :domain;

export namespace skl::abix {

// Preserve the low 32 bits of an enum value in the signed `value` field without
// relying on an implementation-defined unsigned-to-signed conversion. Unknown
// values therefore keep their numeric identity instead of being folded into a
// sentinel.
[[nodiscard]] constexpr int32_t as_error_value(uint32_t value) noexcept {
    return value <= 0X7FFFFFFFU ? static_cast<int32_t>(value) : -static_cast<int32_t>(0XFFFFFFFFU - value) - 1;
}


// Loader diagnostics have one identity across the C ABI and the C++ façade:
// the C `abix_status` value is the `LOADER_DOMAIN` payload, and the C++
// `CallError` loader values fold onto that same payload. A C consumer and a
// C++ consumer must observe the same `ErrorCode` for the same failure.
[[nodiscard]] constexpr ErrorCode loader_error_code(abix_status status) noexcept {
    return ErrorCode{LOADER_DOMAIN, as_error_value(static_cast<uint32_t>(status)), 0};
}

// A successful subsystem status maps to the canonical success (no domain), not
// to a domain-qualified zero. Failure values keep the enum's numeric value and
// gain the subsystem's domain. The enums are diagnostic vocabulary; the public
// boundary is `Status` / `StatusOr<T>`.
[[nodiscard]] constexpr ErrorCode to_error_code(dll::CallError error) noexcept {
    switch (error) {
        case dll::CallError::NONE:                 return success();
        case dll::CallError::LOADER_MISSING:       return loader_error_code(ABIX_ERROR_LOADER_MISSING);
        case dll::CallError::LOADER_ABI_MISMATCH:  return loader_error_code(ABIX_ERROR_LOADER_ABI_MISMATCH);
        case dll::CallError::METADATA_UNAVAILABLE: return loader_error_code(ABIX_ERROR_METADATA_UNAVAILABLE);
        case dll::CallError::IMAGE_INVALID:        return loader_error_code(ABIX_ERROR_IMAGE_INVALID);
        case dll::CallError::RESOLVER_MISSING:     return loader_error_code(ABIX_ERROR_RESOLVER_MISSING);
        case dll::CallError::INTEGRITY_FAILED:     return loader_error_code(ABIX_ERROR_INTEGRITY_FAILED);
        default: return ErrorCode{CALL_DOMAIN, as_error_value(static_cast<uint32_t>(error)), 0};
    }
}

[[nodiscard]] constexpr ErrorCode to_error_code(poly::InterfaceStatus status) noexcept {
    return status == poly::InterfaceStatus::OK
             ? success()
             : ErrorCode{INTERFACE_DOMAIN, as_error_value(static_cast<uint32_t>(status)), 0};
}

[[nodiscard]] constexpr ErrorCode to_error_code(poly::ModuleStatus status) noexcept {
    return status == poly::ModuleStatus::OK
             ? success()
             : ErrorCode{MODULE_DOMAIN, as_error_value(static_cast<uint32_t>(status)), 0};
}

[[nodiscard]] constexpr ErrorCode to_error_code(poly::ManifestStatus status) noexcept {
    return status == poly::ManifestStatus::OK
             ? success()
             : ErrorCode{MANIFEST_DOMAIN, as_error_value(static_cast<uint32_t>(status)), 0};
}

static_assert(is_success(to_error_code(dll::CallError::NONE)), "CallError::none must map to success");
static_assert(!is_success(to_error_code(dll::CallError::NOT_FOUND)), "CallError failures must not map to success");
static_assert(to_error_code(dll::CallError::NOT_FOUND).domain == CALL_DOMAIN, "CallError must use the call domain");
static_assert(to_error_code(dll::CallError::NOT_FOUND).value == 2, "CallError values must be preserved");
static_assert(to_error_code(dll::CallError::LOADER_MISSING).domain == LOADER_DOMAIN,
    "loader CallError must use the loader domain");
static_assert(
    to_error_code(dll::CallError::LOADER_MISSING).value == 6, "loader CallError must keep the C status value");
static_assert(
    to_error_code(dll::CallError::INTEGRITY_FAILED).value == 11, "loader CallError must keep the C status value");
static_assert(is_success(to_error_code(poly::InterfaceStatus::OK)), "InterfaceStatus::ok must map to success");
static_assert(to_error_code(poly::InterfaceStatus::SIGNATURE_MISMATCH).domain == INTERFACE_DOMAIN,
    "InterfaceStatus must use the interface domain");
static_assert(is_success(to_error_code(poly::ModuleStatus::OK)), "ModuleStatus::ok must map to success");
static_assert(
    to_error_code(poly::ModuleStatus::BUSY).domain == MODULE_DOMAIN, "ModuleStatus must use the module domain");
static_assert(is_success(to_error_code(poly::ManifestStatus::OK)), "ManifestStatus::ok must map to success");
static_assert(to_error_code(poly::ManifestStatus::INVALID_BINDING).domain == MANIFEST_DOMAIN,
    "ManifestStatus must use the manifest domain");

}   // namespace skl::abix
