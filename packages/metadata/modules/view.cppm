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

// Lazy, non-owning ranges over a ModuleDescriptor. The descriptor already owns
// pointer+count arrays; this view only re-exposes them as std::span, so dump and
// query paths never copy or materialise the table.

export module skl.abix.metadata:view;
import std.compat;
import :descriptor;

export namespace skl::abix::metadata {

class ModuleView {
public:
    constexpr ModuleView() noexcept = default;
    constexpr explicit ModuleView(const ModuleDescriptor &module) noexcept
        : _module(&module) {}

    [[nodiscard]] constexpr bool empty() const noexcept { return _module == nullptr; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return !empty(); }
    [[nodiscard]] constexpr const ModuleDescriptor *module() const noexcept { return _module; }
    [[nodiscard]] constexpr const char *name() const noexcept { return _module != nullptr ? _module->name : nullptr; }
    [[nodiscard]] constexpr const char *version() const noexcept {
        return _module != nullptr ? _module->version : nullptr;
    }

    [[nodiscard]] constexpr std::span<const TypeDescriptor> types() const noexcept {
        return _module != nullptr ? std::span<const TypeDescriptor>(_module->types, _module->type_count)
                                  : std::span<const TypeDescriptor>{};
    }

    [[nodiscard]] constexpr std::span<const model::TypeDesc> canonical_types() const noexcept {
        return _module != nullptr ? std::span<const model::TypeDesc>(_module->canonical_types, _module->type_count)
                                  : std::span<const model::TypeDesc>{};
    }

    [[nodiscard]] constexpr std::span<const model::TypeLayout> canonical_layouts() const noexcept {
        return _module != nullptr ? std::span<const model::TypeLayout>(_module->canonical_layouts, _module->type_count)
                                  : std::span<const model::TypeLayout>{};
    }

    [[nodiscard]] constexpr std::span<const FieldDescriptor> fields(const TypeDescriptor &type) const noexcept {
        return std::span<const FieldDescriptor>(type.fields, type.field_count);
    }

    [[nodiscard]] constexpr std::span<const FunctionDescriptor> functions() const noexcept {
        return _module != nullptr ? std::span<const FunctionDescriptor>(_module->functions, _module->function_count)
                                  : std::span<const FunctionDescriptor>{};
    }

    [[nodiscard]] constexpr std::span<const ParameterDescriptor> parameters(
        const FunctionDescriptor &function) const noexcept {
        return std::span<const ParameterDescriptor>(function.parameters, function.parameter_count);
    }

    [[nodiscard]] constexpr std::span<const SymbolDescriptor> symbols() const noexcept {
        return _module != nullptr ? std::span<const SymbolDescriptor>(_module->symbols, _module->symbol_count)
                                  : std::span<const SymbolDescriptor>{};
    }

private:
    const ModuleDescriptor *_module = nullptr;
};

[[nodiscard]] constexpr ModuleView view(const ModuleDescriptor &module) noexcept { return ModuleView{module}; }

}   // namespace skl::abix::metadata
