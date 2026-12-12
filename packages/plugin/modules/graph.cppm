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

// Pure dependency resolution over already-described modules. The transaction
// layer turns these descriptors into loaded nodes; this layer stays free of
// I/O so cycle, range and selection rules are easy to test and reuse.

export module skl.abix.plugin:graph;
import std.compat;
import :manifest;

export namespace skl::abix::plugin {

enum class ModuleSource : uint8_t {
    DYNAMIC = 0,
    STATIC_LINK = 1,
};

enum class VersionPolicy : uint8_t {
    HIGHEST_COMPATIBLE = 0,
    EXACT = 1,
    LOWEST_COMPATIBLE = 2,
    FIRST_FOUND = 3,
};

struct DependencyInfo {
    std::string name;
    SemVer minimum{};
    SemVer maximum{};
    PluginHash abi_hash{};
    uint32_t flags = dep_required;
};

struct ModuleDescriptor {
    std::string name;
    SemVer version{};
    std::string path;
    std::vector<DependencyInfo> dependencies;
    ModuleSource source = ModuleSource::DYNAMIC;
};

struct GraphRequest {
    std::vector<ModuleDescriptor> available;
    std::vector<std::string> roots;   // empty = every available module
    VersionPolicy policy = VersionPolicy::HIGHEST_COMPATIBLE;
};

struct GraphPlan {
    // Dependencies first; deterministic for a given request.
    std::vector<ModuleDescriptor> order;
    std::vector<std::string> warnings;
};

namespace detail {

inline bool satisfies(const ModuleDescriptor &candidate, const DependencyInfo &dependency) noexcept {
    // ABI hashes are optional and are not attached to a manifest yet; the
    // semantic version range is the enforced identity in 0.7.0.
    (void)dependency.abi_hash;
    return in_range(
        candidate.version, dependency.minimum, dependency.maximum, (dependency.flags & dep_any_version) != 0);
}

inline bool candidate_better(const ModuleDescriptor &lhs, const ModuleDescriptor &rhs, VersionPolicy policy) noexcept {
    switch (policy) {
        case VersionPolicy::LOWEST_COMPATIBLE:  return compare(lhs.version, rhs.version) < 0;
        case VersionPolicy::FIRST_FOUND:        return false;
        case VersionPolicy::EXACT:
        case VersionPolicy::HIGHEST_COMPATIBLE: return compare(lhs.version, rhs.version) > 0;
    }
    return false;
}

}   // namespace detail

// Resolve `request.roots` into a dependency-first order. Returns
// PluginError::OK and fills `plan`, or leaves `plan` unspecified on error.
[[nodiscard]] inline PluginError resolve_graph(const GraphRequest &request, GraphPlan &plan) {
    plan = {};
    if (request.available.size() > 1'024) return PluginError::CAPACITY_EXCEEDED;

    std::map<std::string, std::vector<size_t>> by_name;
    for (size_t i = 0; i < request.available.size(); ++i) {
        const auto &module = request.available[i];
        if (module.name.empty()) return PluginError::INVALID_MANIFEST;
        by_name[module.name].push_back(i);
    }
    for (auto &[name, indexes] : by_name) {
        (void)name;
        std::sort(indexes.begin(), indexes.end(), [&](size_t lhs, size_t rhs) {
            return detail::candidate_better(request.available[lhs], request.available[rhs], request.policy);
        });
    }

    std::map<std::string, uint8_t> state;   // 1 = visiting, 2 = done
    std::map<std::string, size_t> chosen;
    std::vector<size_t> order;

    std::function<PluginError(const std::string &, const DependencyInfo *, size_t)> visit;
    visit = [&](const std::string &name, const DependencyInfo *dependency, size_t root_index) -> PluginError {
        (void)root_index;
        if (const auto it = state.find(name); it != state.end()) {
            if (it->second == 1) return PluginError::DEPENDENCY_CYCLE;
            return PluginError::OK;
        }
        const auto candidates = by_name.find(name);
        if (candidates == by_name.end()) {
            if (dependency != nullptr && (dependency->flags & dep_optional) != 0) {
                plan.warnings.push_back("optional dependency missing: " + name);
                return PluginError::OK;
            }
            return PluginError::DEPENDENCY_MISSING;
        }

        size_t selected = request.available.size();
        for (const size_t index : candidates->second) {
            const auto &candidate = request.available[index];
            if (dependency != nullptr && !detail::satisfies(candidate, *dependency)) continue;
            if (dependency == nullptr && request.policy == VersionPolicy::EXACT) {
                // A root without an explicit range uses the first candidate.
                selected = index;
                break;
            }
            selected = index;
            break;
        }
        if (selected == request.available.size()) {
            if (dependency != nullptr && (dependency->flags & dep_optional) != 0) {
                plan.warnings.push_back("optional dependency out of range: " + name);
                return PluginError::OK;
            }
            return PluginError::VERSION_MISMATCH;
        }

        // A duplicate (name, version) with a different path is ambiguous.
        for (const size_t index : candidates->second) {
            if (index == selected) continue;
            const auto &other = request.available[index];
            if (compare(other.version, request.available[selected].version) != 0) continue;
            if (other.path != request.available[selected].path) return PluginError::DUPLICATE_MODULE;
        }

        state[name] = 1;
        const auto &module = request.available[selected];
        for (const auto &child : module.dependencies) {
            const auto child_error = visit(child.name, &child, selected);
            if (child_error != PluginError::OK) return child_error;
        }
        state[name] = 2;
        chosen[name] = selected;
        order.push_back(selected);
        return PluginError::OK;
    };

    std::vector<std::string> roots = request.roots;
    if (roots.empty()) {
        for (const auto &[name, indexes] : by_name) {
            (void)indexes;
            roots.push_back(name);
        }
    }
    std::sort(roots.begin(), roots.end());
    roots.erase(std::unique(roots.begin(), roots.end()), roots.end());

    for (const auto &root : roots) {
        const auto error = visit(root, nullptr, 0);
        if (error != PluginError::OK) return error;
    }
    for (const size_t index : order)
        plan.order.push_back(request.available[index]);
    return PluginError::OK;
}

}   // namespace skl::abix::plugin
