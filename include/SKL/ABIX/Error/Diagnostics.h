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
#ifndef SKL_ABIX_ERROR_DIAGNOSTICS_H
#define SKL_ABIX_ERROR_DIAGNOSTICS_H

#include <stdint.h>

// Diagnostic vocabulary for failures that need more detail than the public
// `Status` facade carries. These values are a stable host-side compatibility
// surface: they are the numeric payload of `ErrorCode` in their matching
// domain, so they must not be renumbered. Public API returns `Status` /
// `StatusOr<T>`; reach for these enums only when a caller needs to branch on
// the precise reason (logs, assertions, tests).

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
    // The runtime could not provide a reader slot for this image/thread: the
    // process reader table is full, or the RCU layout of this image does not
    // match the support library's. The call was not made.
    runtime_unavailable = 11,
};

// Stable spelling for diagnostics and logs. Keep this in sync with the enum;
// the numeric values above are a host-side compatibility surface and must not
// be renumbered.
constexpr const char *to_string(CallError error) noexcept {
    switch (error) {
        case CallError::none:                return "none";
        case CallError::not_loaded:          return "not_loaded";
        case CallError::not_found:           return "not_found";
        case CallError::sig_mismatch:        return "sig_mismatch";
        case CallError::version_mismatch:    return "version_mismatch";
        case CallError::stale_handle:        return "stale_handle";
        case CallError::table_changed:       return "table_changed";
        case CallError::invalid:             return "invalid";
        case CallError::load_failed:         return "load_failed";
        case CallError::unloading:           return "unloading";
        case CallError::lock_timeout:        return "lock_timeout";
        case CallError::runtime_unavailable: return "runtime_unavailable";
    }
    return "unknown";
}

static_assert(static_cast<uint8_t>(CallError::none) == 0, "CallError values are a stable host-side surface");
static_assert(static_cast<uint8_t>(CallError::lock_timeout) == 10, "CallError values are a stable host-side surface");
static_assert(
    static_cast<uint8_t>(CallError::runtime_unavailable) == 11, "CallError values are a stable host-side surface");

}   // namespace skl::abix::dll

namespace skl::abix::poly {

enum class InterfaceStatus : uint32_t {
    ok = 0,
    invalid_table = 1,
    duplicate_implementation = 2,
    capacity_exceeded = 3,
    // No implementation for (concrete_type, interface_id) at all.
    interface_not_found = 4,
    // An implementation exists, but not for the requested version.
    version_mismatch = 5,
    // The requested slot is not bound in this implementation.
    method_not_found = 6,
    // The method table has a slot above the handle's capacity.
    method_capacity_exceeded = 7,
    // The bound method's recorded signature differs from the expected one, so a
    // call through the assumed function type would be unsafe.
    signature_mismatch = 8,
};

static_assert(
    static_cast<uint32_t>(InterfaceStatus::ok) == 0, "InterfaceStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(InterfaceStatus::signature_mismatch) == 8,
    "InterfaceStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(InterfaceStatus status) noexcept {
    switch (status) {
        case InterfaceStatus::ok:                       return "ok";
        case InterfaceStatus::invalid_table:            return "invalid_table";
        case InterfaceStatus::duplicate_implementation: return "duplicate_implementation";
        case InterfaceStatus::capacity_exceeded:        return "capacity_exceeded";
        case InterfaceStatus::interface_not_found:      return "interface_not_found";
        case InterfaceStatus::version_mismatch:         return "version_mismatch";
        case InterfaceStatus::method_not_found:         return "method_not_found";
        case InterfaceStatus::method_capacity_exceeded: return "method_capacity_exceeded";
        case InterfaceStatus::signature_mismatch:       return "signature_mismatch";
    }
    return "unknown";
}

enum class ModuleStatus : uint32_t {
    ok = 0,
    already_registered = 1,            // the same control is already registered
    invalid_manifest = 2,              // structural or version error in the manifest
    invalid_state = 3,                 // the control is not in the loading state
    capacity_exceeded = 4,             // no free module slot
    interface_capacity_exceeded = 5,   // no room for the module's interfaces
    duplicate_interface = 6,           // the manifest declares the same id+version twice
    not_registered = 7,                // unregistering an unknown instance
    busy = 8,                          // unload refused: leases are still active
    invalid_id = 9,                    // the control has no loader-assigned instance id
};

static_assert(
    static_cast<uint32_t>(ModuleStatus::ok) == 0, "ModuleStatus values are a diagnostics compatibility surface");
static_assert(
    static_cast<uint32_t>(ModuleStatus::busy) == 8, "ModuleStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(ModuleStatus::invalid_id) == 9,
    "ModuleStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(ModuleStatus status) noexcept {
    switch (status) {
        case ModuleStatus::ok:                          return "ok";
        case ModuleStatus::already_registered:          return "already_registered";
        case ModuleStatus::invalid_manifest:            return "invalid_manifest";
        case ModuleStatus::invalid_state:               return "invalid_state";
        case ModuleStatus::capacity_exceeded:           return "capacity_exceeded";
        case ModuleStatus::interface_capacity_exceeded: return "interface_capacity_exceeded";
        case ModuleStatus::duplicate_interface:         return "duplicate_interface";
        case ModuleStatus::not_registered:              return "not_registered";
        case ModuleStatus::busy:                        return "busy";
        case ModuleStatus::invalid_id:                  return "invalid_id";
    }
    return "unknown";
}

enum class ManifestStatus : uint32_t {
    ok = 0,
    null_manifest = 1,
    unsupported_version = 2,   // manifest_version is not known
    invalid_interface = 3,     // an entry has no id, or a bad method table
    invalid_binding = 4,       // a bound method has no adapter entry, or duplicate slot
    too_many_interfaces = 5,
    too_many_methods = 6,
};

static_assert(
    static_cast<uint32_t>(ManifestStatus::ok) == 0, "ManifestStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(ManifestStatus::too_many_methods) == 6,
    "ManifestStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(ManifestStatus status) noexcept {
    switch (status) {
        case ManifestStatus::ok:                  return "ok";
        case ManifestStatus::null_manifest:       return "null_manifest";
        case ManifestStatus::unsupported_version: return "unsupported_version";
        case ManifestStatus::invalid_interface:   return "invalid_interface";
        case ManifestStatus::invalid_binding:     return "invalid_binding";
        case ManifestStatus::too_many_interfaces: return "too_many_interfaces";
        case ManifestStatus::too_many_methods:    return "too_many_methods";
    }
    return "unknown";
}

}   // namespace skl::abix::poly

#endif   // SKL_ABIX_ERROR_DIAGNOSTICS_H
