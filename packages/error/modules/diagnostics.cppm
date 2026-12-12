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


// Diagnostic vocabulary for failures that need more detail than the public
// `Status` facade carries. These values are a stable host-side compatibility
// surface: they are the numeric payload of `ErrorCode` in their matching
// domain, so they must not be renumbered. Public API returns `Status` /
// `StatusOr<T>`; reach for these enums only when a caller needs to branch on
// the precise reason (logs, assertions, tests).

export module skl.abix.error:diagnostics;
import std.compat;

export namespace skl::abix {
namespace dll {

enum class CallError : uint8_t {
    NONE = 0,
    NOT_LOADED = 1,
    NOT_FOUND = 2,
    SIG_MISMATCH = 3,
    VERSION_MISMATCH = 4,
    STALE_HANDLE = 5,
    TABLE_CHANGED = 6,
    INVALID = 7,
    LOAD_FAILED = 8,
    UNLOADING = 9,
    // A configured reclaim timeout also bounds how long an operation waits for the
    // Control writer lock, so a host with a time budget is not left spinning behind
    // another operation. Only reported when a timeout is configured.
    LOCK_TIMEOUT = 10,
    // The runtime could not provide a reader slot for this image/thread: the
    // process reader table is full, or the RCU layout of this image does not
    // match the support library's. The call was not made.
    RUNTIME_UNAVAILABLE = 11,
    // 0.7.0 loader diagnostics. A selected backend/resolver is never silently
    // skipped: a missing id or a version mismatch is reported here.
    LOADER_MISSING = 12,
    LOADER_ABI_MISMATCH = 13,
    METADATA_UNAVAILABLE = 14,
    IMAGE_INVALID = 15,
    RESOLVER_MISSING = 16,
    INTEGRITY_FAILED = 17,
};

// Stable spelling for diagnostics and logs. Keep this in sync with the enum;
// the numeric values above are a host-side compatibility surface and must not
// be renumbered.
constexpr const char *to_string(CallError error) noexcept {
    switch (error) {
        case CallError::NONE:                 return "none";
        case CallError::NOT_LOADED:           return "not_loaded";
        case CallError::NOT_FOUND:            return "not_found";
        case CallError::SIG_MISMATCH:         return "sig_mismatch";
        case CallError::VERSION_MISMATCH:     return "version_mismatch";
        case CallError::STALE_HANDLE:         return "stale_handle";
        case CallError::TABLE_CHANGED:        return "table_changed";
        case CallError::INVALID:              return "invalid";
        case CallError::LOAD_FAILED:          return "load_failed";
        case CallError::UNLOADING:            return "unloading";
        case CallError::LOCK_TIMEOUT:         return "lock_timeout";
        case CallError::RUNTIME_UNAVAILABLE:  return "runtime_unavailable";
        case CallError::LOADER_MISSING:       return "loader_missing";
        case CallError::LOADER_ABI_MISMATCH:  return "loader_abi_mismatch";
        case CallError::METADATA_UNAVAILABLE: return "metadata_unavailable";
        case CallError::IMAGE_INVALID:        return "image_invalid";
        case CallError::RESOLVER_MISSING:     return "resolver_missing";
        case CallError::INTEGRITY_FAILED:     return "integrity_failed";
    }
    return "unknown";
}

static_assert(static_cast<uint8_t>(CallError::NONE) == 0, "CallError values are a stable host-side surface");
static_assert(static_cast<uint8_t>(CallError::LOCK_TIMEOUT) == 10, "CallError values are a stable host-side surface");
static_assert(
    static_cast<uint8_t>(CallError::RUNTIME_UNAVAILABLE) == 11, "CallError values are a stable host-side surface");
static_assert(static_cast<uint8_t>(CallError::LOADER_MISSING) == 12, "CallError values are a stable host-side surface");
static_assert(
    static_cast<uint8_t>(CallError::INTEGRITY_FAILED) == 17, "CallError values are a stable host-side surface");

}   // namespace dll

namespace poly {

enum class InterfaceStatus : uint32_t {
    OK = 0,
    INVALID_TABLE = 1,
    DUPLICATE_IMPLEMENTATION = 2,
    CAPACITY_EXCEEDED = 3,
    // No implementation for (concrete_type, interface_id) at all.
    INTERFACE_NOT_FOUND = 4,
    // An implementation exists, but not for the requested version.
    VERSION_MISMATCH = 5,
    // The requested slot is not bound in this implementation.
    METHOD_NOT_FOUND = 6,
    // The method table has a slot above the handle's capacity.
    METHOD_CAPACITY_EXCEEDED = 7,
    // The bound method's recorded signature differs from the expected one, so a
    // call through the assumed function type would be unsafe.
    SIGNATURE_MISMATCH = 8,
};

static_assert(
    static_cast<uint32_t>(InterfaceStatus::OK) == 0, "InterfaceStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(InterfaceStatus::SIGNATURE_MISMATCH) == 8,
    "InterfaceStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(InterfaceStatus status) noexcept {
    switch (status) {
        case InterfaceStatus::OK:                       return "ok";
        case InterfaceStatus::INVALID_TABLE:            return "invalid_table";
        case InterfaceStatus::DUPLICATE_IMPLEMENTATION: return "duplicate_implementation";
        case InterfaceStatus::CAPACITY_EXCEEDED:        return "capacity_exceeded";
        case InterfaceStatus::INTERFACE_NOT_FOUND:      return "interface_not_found";
        case InterfaceStatus::VERSION_MISMATCH:         return "version_mismatch";
        case InterfaceStatus::METHOD_NOT_FOUND:         return "method_not_found";
        case InterfaceStatus::METHOD_CAPACITY_EXCEEDED: return "method_capacity_exceeded";
        case InterfaceStatus::SIGNATURE_MISMATCH:       return "signature_mismatch";
    }
    return "unknown";
}

enum class ModuleStatus : uint32_t {
    OK = 0,
    ALREADY_REGISTERED = 1,            // the same control is already registered
    INVALID_MANIFEST = 2,              // structural or version error in the manifest
    INVALID_STATE = 3,                 // the control is not in the loading state
    CAPACITY_EXCEEDED = 4,             // no free module slot
    INTERFACE_CAPACITY_EXCEEDED = 5,   // no room for the module's interfaces
    DUPLICATE_INTERFACE = 6,           // the manifest declares the same id+version twice
    NOT_REGISTERED = 7,                // unregistering an unknown instance
    BUSY = 8,                          // unload refused: leases are still active
    INVALID_ID = 9,                    // the control has no loader-assigned instance id
};

static_assert(
    static_cast<uint32_t>(ModuleStatus::OK) == 0, "ModuleStatus values are a diagnostics compatibility surface");
static_assert(
    static_cast<uint32_t>(ModuleStatus::BUSY) == 8, "ModuleStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(ModuleStatus::INVALID_ID) == 9,
    "ModuleStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(ModuleStatus status) noexcept {
    switch (status) {
        case ModuleStatus::OK:                          return "ok";
        case ModuleStatus::ALREADY_REGISTERED:          return "already_registered";
        case ModuleStatus::INVALID_MANIFEST:            return "invalid_manifest";
        case ModuleStatus::INVALID_STATE:               return "invalid_state";
        case ModuleStatus::CAPACITY_EXCEEDED:           return "capacity_exceeded";
        case ModuleStatus::INTERFACE_CAPACITY_EXCEEDED: return "interface_capacity_exceeded";
        case ModuleStatus::DUPLICATE_INTERFACE:         return "duplicate_interface";
        case ModuleStatus::NOT_REGISTERED:              return "not_registered";
        case ModuleStatus::BUSY:                        return "busy";
        case ModuleStatus::INVALID_ID:                  return "invalid_id";
    }
    return "unknown";
}

enum class ManifestStatus : uint32_t {
    OK = 0,
    NULL_MANIFEST = 1,
    UNSUPPORTED_VERSION = 2,   // manifest_version is not known
    INVALID_INTERFACE = 3,     // an entry has no id, or a bad method table
    INVALID_BINDING = 4,       // a bound method has no adapter entry, or duplicate slot
    TOO_MANY_INTERFACES = 5,
    TOO_MANY_METHODS = 6,
};

static_assert(
    static_cast<uint32_t>(ManifestStatus::OK) == 0, "ManifestStatus values are a diagnostics compatibility surface");
static_assert(static_cast<uint32_t>(ManifestStatus::TOO_MANY_METHODS) == 6,
    "ManifestStatus values are a diagnostics compatibility surface");

constexpr const char *to_string(ManifestStatus status) noexcept {
    switch (status) {
        case ManifestStatus::OK:                  return "ok";
        case ManifestStatus::NULL_MANIFEST:       return "null_manifest";
        case ManifestStatus::UNSUPPORTED_VERSION: return "unsupported_version";
        case ManifestStatus::INVALID_INTERFACE:   return "invalid_interface";
        case ManifestStatus::INVALID_BINDING:     return "invalid_binding";
        case ManifestStatus::TOO_MANY_INTERFACES: return "too_many_interfaces";
        case ManifestStatus::TOO_MANY_METHODS:    return "too_many_methods";
    }
    return "unknown";
}

}   // namespace poly
}   // namespace skl::abix
