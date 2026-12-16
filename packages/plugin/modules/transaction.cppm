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

std::string stem_from_path(const std::string &path);
PluginError describe(
    const std::string &path, ModuleSource source, ModuleDescriptor &descriptor, std::string *error_text);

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
    [[nodiscard]] Status apply(GraphRequest request, std::vector<std::string> paths, bool reuse) noexcept;

    mutable std::mutex _mutex;
    std::shared_ptr<const GraphSnapshot> _snapshot;
    GraphRequest _request;
    std::vector<std::string> _paths;
    StaticRegistry _static;
};

}   // namespace skl::abix::plugin
