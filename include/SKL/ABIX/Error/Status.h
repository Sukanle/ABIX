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

#include "SKL/ABIX/Error/ErrorCode.h"

namespace skl::abix {

// Unified C++ status facade over the fixed-layout ErrorCode identity.
//
// Subsystem enums (`dll::CallError`, `poly::InterfaceStatus`, `ModuleStatus`,
// `ManifestStatus`) remain the precise diagnostic vocabulary at their boundary;
// `to_error_code()` maps them here when a failure must cross a module, be
// stored, or be compared with another subsystem. TLS `dll::last_error()` is a
// diagnostic convenience only and is never the sole source of a Status.
struct Status final {
    ErrorCode code = success();

    constexpr Status() noexcept = default;
    constexpr explicit Status(ErrorCode value) noexcept
        : code(value) {}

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

}   // namespace skl::abix

#endif   // SKL_ABIX_ERROR_STATUS_H
