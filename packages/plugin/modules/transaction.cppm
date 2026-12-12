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

// Transactional plugin graph. A snapshot is immutable once published; reload
// prepares a new snapshot and swaps one shared_ptr under a mutex. Readers that
// already hold the old snapshot keep their nodes (and therefore the underlying
// dll::Object / loader module) alive until they release it.

module;
#include "SKL/ABIX/Plugin/Manifest.h"

export module skl.abix.plugin:transaction;
import std.compat;
import skl.abix.error;
import skl.abix.dll;
import skl.abix.loader;
import :manifest;
import :graph;
import :registry;

export namespace skl::abix::plugin {

struct GraphNodeState {
    std::string name;
    SemVer version{};
    std::string path;
    ModuleSource source = ModuleSource::DYNAMIC;
    const PluginManifest *manifest = nullptr;
    const StaticModule *static_module = nullptr;
    std::unique_ptr<skl::abix::dll::Object> object;
    uint64_t generation = 0;

    [[nodiscard]] void *symbol(const char *name) const noexcept {
        if (object) return object->find_symbol(name);
        return static_module != nullptr ? static_symbol(*static_module, name) : nullptr;
    }
};

struct GraphNode {
    std::shared_ptr<GraphNodeState> state;
    bool reused = false;
};

struct GraphSnapshot {
    uint64_t generation = 0;
    std::vector<GraphNode> nodes;
    std::vector<std::string> warnings;

    [[nodiscard]] std::shared_ptr<GraphNodeState> find(std::string_view name) const {
        for (const auto &node : nodes) {
            if (node.state && node.state->name == name) return node.state;
        }
        return {};
    }

    [[nodiscard]] bool reused(std::string_view name) const {
        for (const auto &node : nodes) {
            if (node.state && node.state->name == name) return node.reused;
        }
        return false;
    }
};

namespace detail {

inline std::string stem_from_path(const std::string &path) {
    const size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name.resize(dot);
    if (name.starts_with("lib")) name.erase(0, 3);
    return name;
}

inline PluginError describe(
    const std::string &path, ModuleSource source, ModuleDescriptor &descriptor, std::string *error_text) {
    auto module = skl::abix::loader::Module::open(path.c_str());
    if (!module) {
        if (error_text != nullptr) *error_text = "cannot open " + path;
        return PluginError::PREPARE_FAILED;
    }
    descriptor.name = stem_from_path(path);
    descriptor.path = path;
    descriptor.source = source;
    auto *query = reinterpret_cast<PluginQueryFn>(module->symbol(plugin_query_symbol));
    if (query != nullptr) {
        const PluginManifest *manifest = query();
        const auto error = validate(manifest);
        if (error != PluginError::OK) {
            if (error_text != nullptr) *error_text = "invalid manifest in " + path;
            return error;
        }
        descriptor.name = manifest->name;
        descriptor.version = manifest->version;
        for (uint32_t i = 0; i < manifest->dependency_count; ++i) {
            const auto &dependency = manifest->dependencies[i];
            DependencyInfo info;
            info.name = dependency.name;
            info.minimum = dependency.min_version;
            info.maximum = dependency.max_version;
            info.abi_hash = dependency.abi_hash;
            info.flags = dependency.flags;
            descriptor.dependencies.push_back(std::move(info));
        }
    }
    return PluginError::OK;
}

}   // namespace detail

class PluginGraph {
public:
    PluginGraph() = default;

    [[nodiscard]] StaticRegistry &static_registry() noexcept { return _static; }
    [[nodiscard]] const StaticRegistry &static_registry() const noexcept { return _static; }

    [[nodiscard]] Status load(const GraphRequest &request, std::vector<std::string> paths = {}) noexcept {
        return apply(request, std::move(paths), /*reuse=*/false);
    }

    [[nodiscard]] Status reload() noexcept { return apply(_request, _paths, /*reuse=*/true); }

    [[nodiscard]] std::shared_ptr<const GraphSnapshot> snapshot() const noexcept {
        std::lock_guard lock(_mutex);
        return _snapshot;
    }

    [[nodiscard]] std::shared_ptr<GraphNodeState> node(std::string_view name) const noexcept {
        auto current = snapshot();
        return current ? current->find(name) : std::shared_ptr<GraphNodeState>{};
    }

    [[nodiscard]] uint64_t generation() const noexcept {
        auto current = snapshot();
        return current ? current->generation : 0;
    }

private:
    [[nodiscard]] Status apply(GraphRequest request, std::vector<std::string> paths, bool reuse) noexcept {
        std::vector<ModuleDescriptor> available;
        _static.descriptors(available);
        for (const auto &path : paths) {
            ModuleDescriptor descriptor;
            std::string error_text;
            const auto error = detail::describe(path, ModuleSource::DYNAMIC, descriptor, &error_text);
            if (error != PluginError::OK) return to_status(error);
            available.push_back(std::move(descriptor));
        }
        for (auto &extra : request.available)
            available.push_back(std::move(extra));

        GraphPlan plan;
        const auto resolved = resolve_graph(GraphRequest{std::move(available), request.roots, request.policy}, plan);
        if (resolved != PluginError::OK) return to_status(resolved);

        auto previous = snapshot();
        auto next = std::make_shared<GraphSnapshot>();
        next->generation = previous ? previous->generation + 1 : 1;
        next->warnings = std::move(plan.warnings);

        for (auto &descriptor : plan.order) {
            std::shared_ptr<GraphNodeState> state;
            bool reused_node = false;
            if (reuse && previous) {
                if (auto old = previous->find(descriptor.name)) {
                    if (compare(old->version, descriptor.version) == 0
                        && old->path == descriptor.path
                        && old->source == descriptor.source) {
                        state = std::move(old);
                        reused_node = true;
                    }
                }
            }
            if (!state) {
                state = std::make_shared<GraphNodeState>();
                state->name = descriptor.name;
                state->version = descriptor.version;
                state->path = descriptor.path;
                state->source = descriptor.source;
                if (descriptor.source == ModuleSource::STATIC_LINK) {
                    state->static_module = _static.find(descriptor.name.c_str());
                } else {
                    auto module = skl::abix::loader::Module::open(descriptor.path.c_str());
                    if (!module) return to_status(PluginError::PREPARE_FAILED);
                    auto *query = reinterpret_cast<PluginQueryFn>(module->symbol(plugin_query_symbol));
                    if (query != nullptr) {
                        state->manifest = query();
                        if (validate(state->manifest) != PluginError::OK)
                            return to_status(PluginError::INVALID_MANIFEST);
                    }
                    auto object =
                        skl::abix::dll::Object::from_module(static_cast<skl::abix::loader::Module &&>(*module));
                    if (!object) return object.status();
                    state->object =
                        std::make_unique<skl::abix::dll::Object>(static_cast<skl::abix::dll::Object &&>(*object));
                }
            }
            state->generation = next->generation;
            next->nodes.push_back(GraphNode{std::move(state), reused_node});
        }

        {
            std::lock_guard lock(_mutex);
            _snapshot = std::move(next);
            _request = std::move(request);
            _paths = std::move(paths);
        }
        return Status{};
    }

    mutable std::mutex _mutex;
    std::shared_ptr<const GraphSnapshot> _snapshot;
    GraphRequest _request;
    std::vector<std::string> _paths;
    StaticRegistry _static;
};

}   // namespace skl::abix::plugin
