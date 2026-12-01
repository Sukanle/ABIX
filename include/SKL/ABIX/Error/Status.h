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
#ifndef SKL_ABIX_ERROR_STATUS_H
#define SKL_ABIX_ERROR_STATUS_H

#include "SKL/ABIX/Error/Mapping.h"

namespace skl::abix {

// Unified C++ status facade over the fixed-layout ErrorCode identity.
//
// Public API returns `Status` / `StatusOr<T>`. The subsystem enums
// (`dll::CallError`, `poly::InterfaceStatus`, `poly::ModuleStatus`,
// `poly::ManifestStatus`) are diagnostic vocabulary: they convert into a
// `Status` implicitly, and a `Status` can still be compared with them when a
// caller needs the precise reason. There is no TLS fallback.
struct Status final {
    ErrorCode code = success();

    constexpr Status() noexcept = default;
    constexpr explicit Status(ErrorCode value) noexcept
        : code(value) {}
    constexpr Status(dll::CallError value) noexcept
        : code(to_error_code(value)) {}
    constexpr Status(poly::InterfaceStatus value) noexcept
        : code(to_error_code(value)) {}
    constexpr Status(poly::ModuleStatus value) noexcept
        : code(to_error_code(value)) {}
    constexpr Status(poly::ManifestStatus value) noexcept
        : code(to_error_code(value)) {}

    [[nodiscard]] constexpr bool ok() const noexcept { return is_success(code); }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ok(); }
    [[nodiscard]] constexpr ErrorCode error() const noexcept { return code; }

    [[nodiscard]] static constexpr Status from(ErrorCode value) noexcept { return Status{value}; }
    [[nodiscard]] static constexpr Status success_status() noexcept { return Status{}; }
};

static_assert(sizeof(Status) == sizeof(ErrorCode), "Status must not add state to ErrorCode");
static_assert(std::is_trivially_copyable<Status>::value, "Status must stay trivially copyable");
static_assert(is_success(Status{}.code), "default Status is success");
static_assert(
    !Status{
        ErrorCode{call_domain, 1, 0}
}
        .ok(),
    "named failure is not success");

#define SKL_ABIX_STATUS_COMPARE(Enum)                                                                                 \
    [[nodiscard]] constexpr bool operator==(Status lhs, Enum rhs) noexcept { return lhs.code == to_error_code(rhs); } \
    [[nodiscard]] constexpr bool operator!=(Status lhs, Enum rhs) noexcept { return !(lhs == rhs); }                  \
    [[nodiscard]] constexpr bool operator==(Enum lhs, Status rhs) noexcept { return rhs == lhs; }                     \
    [[nodiscard]] constexpr bool operator!=(Enum lhs, Status rhs) noexcept { return !(rhs == lhs); }

SKL_ABIX_STATUS_COMPARE(dll::CallError)
SKL_ABIX_STATUS_COMPARE(poly::InterfaceStatus)
SKL_ABIX_STATUS_COMPARE(poly::ModuleStatus)
SKL_ABIX_STATUS_COMPARE(poly::ManifestStatus)

#undef SKL_ABIX_STATUS_COMPARE

}   // namespace skl::abix

#endif   // SKL_ABIX_ERROR_STATUS_H
