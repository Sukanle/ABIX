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
#ifndef SKL_ABIX_ERROR_RESULT_H
#define SKL_ABIX_ERROR_RESULT_H

#include <utility>

#include "SKL/ABIX/Error/Status.h"

namespace skl::abix {

// C++ value-or-error helper for runtime APIs that return a payload. It is not
// the ABIX-STD wire `abix_result<T>`; that layout belongs to the [[error]]
// contract. This is the in-process facade used when `last_error()` must not be
// the only way to distinguish a valid zero/null payload from a failure.
template<typename T>
struct Result final {
    ErrorCode code = success();
    T value{};

    constexpr Result() noexcept = default;
    constexpr Result(T payload, ErrorCode status = success()) noexcept
        : code(status)
        , value(static_cast<T &&>(payload)) {}

    [[nodiscard]] constexpr bool ok() const noexcept { return is_success(code); }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ok(); }
    [[nodiscard]] constexpr ErrorCode error() const noexcept { return code; }
    [[nodiscard]] constexpr Status status() const noexcept { return Status{code}; }
    [[nodiscard]] constexpr T &operator*() noexcept { return value; }
    [[nodiscard]] constexpr const T &operator*() const noexcept { return value; }
    [[nodiscard]] constexpr T *operator->() noexcept { return &value; }
    [[nodiscard]] constexpr const T *operator->() const noexcept { return &value; }

    [[nodiscard]] static constexpr Result failure(ErrorCode status) noexcept {
        Result result;
        result.code = status;
        return result;
    }
};

}   // namespace skl::abix

#endif   // SKL_ABIX_ERROR_RESULT_H
