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

// Resolve `request.roots` into a dependency-first order. Returns
// PluginError::OK and fills `plan`, or leaves `plan` unspecified on error.
[[nodiscard]] PluginError resolve_graph(const GraphRequest &request, GraphPlan &plan);

}   // namespace skl::abix::plugin
