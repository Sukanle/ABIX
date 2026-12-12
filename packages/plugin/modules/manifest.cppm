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

// Plugin manifest and its structural validation. The wire layout lives in the
// C header so a provider does not need a C++ module just to describe itself.

module;
#include "SKL/ABIX/Plugin/Manifest.h"

export module skl.abix.plugin:manifest;
import std.compat;
import skl.abix.error;

export namespace skl::abix::plugin {

using SemVer = abix_semver;
using PluginHash = abix_plugin_hash;
using Dependency = abix_plugin_dependency;
using Capability = abix_plugin_capability;
using PluginManifest = abix_plugin_manifest;
using PluginQueryFn = abix_plugin_query_fn;

inline constexpr const char *plugin_query_symbol = ABIX_PLUGIN_QUERY_SYMBOL;
inline constexpr uint32_t manifest_version = ABIX_PLUGIN_MANIFEST_VERSION;
inline constexpr uint32_t max_dependencies = ABIX_PLUGIN_MAX_DEPENDENCIES;
inline constexpr uint32_t max_capabilities = ABIX_PLUGIN_MAX_CAPABILITIES;
inline constexpr uint32_t max_name = ABIX_PLUGIN_MAX_NAME;
inline constexpr uint32_t dep_required = ABIX_DEP_REQUIRED;
inline constexpr uint32_t dep_optional = ABIX_DEP_OPTIONAL;
inline constexpr uint32_t dep_any_version = ABIX_DEP_ANY_VERSION;

enum class PluginError : uint32_t {
    OK = 0,
    MANIFEST_MISSING = 1,
    INVALID_MANIFEST = 2,
    DEPENDENCY_MISSING = 3,
    DEPENDENCY_CONFLICT = 4,
    DEPENDENCY_CYCLE = 5,
    VERSION_MISMATCH = 6,
    ABI_MISMATCH = 7,
    DUPLICATE_MODULE = 8,
    CAPACITY_EXCEEDED = 9,
    PREPARE_FAILED = 10,
    COMMIT_FAILED = 11,
    RETIRE_DEFERRED = 12,
};

inline constexpr DomainId plugin_domain = make_skl_domain(ABIX_MODULE_ID, 7);

[[nodiscard]] constexpr ErrorCode to_error_code(PluginError error) noexcept {
    return error == PluginError::OK ? success() : ErrorCode{plugin_domain, static_cast<uint32_t>(error), 0};
}

[[nodiscard]] constexpr Status to_status(PluginError error) noexcept { return Status{to_error_code(error)}; }

[[nodiscard]] constexpr int compare(SemVer lhs, SemVer rhs) noexcept {
    if (lhs.major != rhs.major) return lhs.major < rhs.major ? -1 : 1;
    if (lhs.minor != rhs.minor) return lhs.minor < rhs.minor ? -1 : 1;
    if (lhs.patch != rhs.patch) return lhs.patch < rhs.patch ? -1 : 1;
    return 0;
}

[[nodiscard]] constexpr bool in_range(SemVer value, SemVer minimum, SemVer maximum, bool any_maximum) noexcept {
    return compare(value, minimum) >= 0 && (any_maximum || compare(value, maximum) <= 0);
}

[[nodiscard]] constexpr bool all_zero(PluginHash hash) noexcept { return hash.lo == 0 && hash.hi == 0; }

// Structural validation only. It cannot prove that a provider-owned pointer is
// readable; it rejects what is checked without dereferencing unknown pointers.
[[nodiscard]] inline PluginError validate(const PluginManifest *manifest) noexcept {
    if (manifest == nullptr) return PluginError::MANIFEST_MISSING;
    if (manifest->manifest_version != manifest_version) return PluginError::INVALID_MANIFEST;
    if (manifest->reserved != 0 || manifest->flags != 0) return PluginError::INVALID_MANIFEST;
    if (manifest->name == nullptr || manifest->name[0] == '\0') return PluginError::INVALID_MANIFEST;
    if (strlen(manifest->name) > max_name) return PluginError::INVALID_MANIFEST;
    if (manifest->version.reserved != 0) return PluginError::INVALID_MANIFEST;
    if (manifest->dependency_count > max_dependencies) return PluginError::CAPACITY_EXCEEDED;
    if (manifest->capability_count > max_capabilities) return PluginError::CAPACITY_EXCEEDED;
    if (manifest->dependency_count != 0 && manifest->dependencies == nullptr) return PluginError::INVALID_MANIFEST;
    if (manifest->capability_count != 0 && manifest->capabilities == nullptr) return PluginError::INVALID_MANIFEST;
    for (uint32_t i = 0; i < manifest->dependency_count; ++i) {
        const Dependency &dependency = manifest->dependencies[i];
        if (dependency.name == nullptr || dependency.name[0] == '\0') return PluginError::INVALID_MANIFEST;
        if (dependency.reserved != 0) return PluginError::INVALID_MANIFEST;
        const uint32_t known = ABIX_DEP_REQUIRED | ABIX_DEP_OPTIONAL | ABIX_DEP_ANY_VERSION;
        if ((dependency.flags & ~known) != 0) return PluginError::INVALID_MANIFEST;
        if ((dependency.flags & ABIX_DEP_REQUIRED) != 0 && (dependency.flags & ABIX_DEP_OPTIONAL) != 0)
            return PluginError::INVALID_MANIFEST;
        if (dependency.min_version.reserved != 0 || dependency.max_version.reserved != 0)
            return PluginError::INVALID_MANIFEST;
        if ((dependency.flags & ABIX_DEP_ANY_VERSION) == 0
            && compare(dependency.min_version, dependency.max_version) > 0) {
            return PluginError::INVALID_MANIFEST;
        }
    }
    return PluginError::OK;
}

}   // namespace skl::abix::plugin
