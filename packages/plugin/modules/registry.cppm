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

// Static module registry. Build systems generate the table; this module only
// provides the runtime lookup and the same descriptor shape the dynamic scan
// produces. Linker-section collection can be added behind this API later.

export module skl.abix.plugin:registry;
import std.compat;
import :manifest;
import :graph;

export namespace skl::abix::plugin {

struct StaticSymbol {
    const char *name = nullptr;
    uintptr_t address = 0;
};

struct StaticModule {
    const char *name = nullptr;
    PluginQueryFn plugin_query = nullptr;
    const void *(*interface_query)() = nullptr;
    const StaticSymbol *symbols = nullptr;
    uint32_t symbol_count = 0;
};

[[nodiscard]] inline void *static_symbol(const StaticModule &module, const char *name) noexcept {
    if (name == nullptr) return nullptr;
    for (uint32_t i = 0; i < module.symbol_count; ++i) {
        if (module.symbols[i].name != nullptr && strcmp(module.symbols[i].name, name) == 0) {
            return reinterpret_cast<void *>(module.symbols[i].address);
        }
    }
    return nullptr;
}

// A small, non-owning registry. The caller keeps the descriptors alive for the
// lifetime of the graph (generated tables are static storage).
class StaticRegistry {
public:
    StaticRegistry() = default;

    [[nodiscard]] PluginError add(const StaticModule *module) noexcept {
        if (module == nullptr || module->name == nullptr || module->name[0] == '\0')
            return PluginError::INVALID_MANIFEST;
        if (_modules.size() >= 64) return PluginError::CAPACITY_EXCEEDED;
        for (const auto *existing : _modules) {
            if (strcmp(existing->name, module->name) == 0) return PluginError::DUPLICATE_MODULE;
        }
        _modules.push_back(module);
        return PluginError::OK;
    }

    [[nodiscard]] const StaticModule *find(const char *name) const noexcept {
        if (name == nullptr) return nullptr;
        for (const auto *module : _modules) {
            if (strcmp(module->name, name) == 0) return module;
        }
        return nullptr;
    }

    [[nodiscard]] size_t size() const noexcept { return _modules.size(); }
    [[nodiscard]] const StaticModule *at(size_t index) const noexcept {
        return index < _modules.size() ? _modules[index] : nullptr;
    }

    // Describes every static module for the graph resolver. A static module
    // without a plugin manifest is a legal leaf with version 0.0.0.
    [[nodiscard]] PluginError descriptors(std::vector<ModuleDescriptor> &out) const {
        for (const auto *module : _modules) {
            ModuleDescriptor descriptor;
            descriptor.name = module->name;
            descriptor.path = module->name;
            descriptor.source = ModuleSource::STATIC_LINK;
            if (module->plugin_query != nullptr) {
                const PluginManifest *manifest = module->plugin_query();
                const auto error = validate(manifest);
                if (error != PluginError::OK) return error;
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
            out.push_back(std::move(descriptor));
        }
        return PluginError::OK;
    }

private:
    std::vector<const StaticModule *> _modules;
};

}   // namespace skl::abix::plugin
