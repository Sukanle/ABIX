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
#ifndef SKL_ABIX_DLL_CALL_ERROR_H
#define SKL_ABIX_DLL_CALL_ERROR_H

#include <stdint.h>

namespace skl::abix::dll {

enum class CallError : uint8_t {
    none = 0,
    not_loaded = 1,
    not_found = 2,
    sig_mismatch = 3,
    version_mismatch = 4,
    stale_handle = 5,
    table_changed = 6,
    invalid = 7,
    load_failed = 8,
    unloading = 9,
    // A configured reclaim timeout also bounds how long an operation waits for the
    // Control writer lock, so a host with a time budget is not left spinning behind
    // another operation. Only reported when a timeout is configured.
    lock_timeout = 10,
};

// Stable spelling for diagnostics and logs. Keep this in sync with the enum;
// the numeric values above are a host-side compatibility surface and must not
// be renumbered.
constexpr const char *to_string(CallError error) noexcept {
    switch (error) {
        case CallError::none:             return "none";
        case CallError::not_loaded:       return "not_loaded";
        case CallError::not_found:        return "not_found";
        case CallError::sig_mismatch:     return "sig_mismatch";
        case CallError::version_mismatch: return "version_mismatch";
        case CallError::stale_handle:     return "stale_handle";
        case CallError::table_changed:    return "table_changed";
        case CallError::invalid:          return "invalid";
        case CallError::load_failed:      return "load_failed";
        case CallError::unloading:        return "unloading";
        case CallError::lock_timeout:     return "lock_timeout";
    }
    return "unknown";
}

static_assert(static_cast<uint8_t>(CallError::none) == 0, "CallError values are a stable host-side surface");
static_assert(static_cast<uint8_t>(CallError::lock_timeout) == 10, "CallError values are a stable host-side surface");

}   // namespace skl::abix::dll

#endif   // SKL_ABIX_DLL_CALL_ERROR_H
