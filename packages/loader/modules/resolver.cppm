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

// Symbol resolution over an already-mapped native image.
//
// `DlResolver` is the default implementation: it defers to `dlsym` /
// `GetProcAddress` through the module handle. It deliberately knows nothing
// about ABIX tables, RCU, names hashes or signatures; `raw` mode and the
// Interface discovery entry both need exactly that property.
//
// A virtualized image that has no platform symbol table injects an
// `abix_symbol_resolver` instead (see `SKL/ABIX/CABI/Loader.h`); this module
// stays the built-in reference path.

export module skl.abix.loader:resolver;
import std.compat;
import :module;

export namespace skl::abix::loader {

class DlResolver {
public:
    constexpr DlResolver() noexcept = default;
    explicit constexpr DlResolver(NativeHandle module) noexcept
        : _module(module) {}

    // The returned pointer is valid only while the native module stays loaded.
    [[nodiscard]] void *resolve(const char *name) const noexcept { return symbol_native(_module, name); }

    [[nodiscard]] constexpr NativeHandle native() const noexcept { return _module; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return _module != nullptr; }

private:
    NativeHandle _module = nullptr;
};

// Function form for call sites that already own a native handle and do not need
// the small wrapper object.
[[nodiscard]] inline void *resolve_native(NativeHandle module, const char *name) noexcept {
    return symbol_native(module, name);
}

}   // namespace skl::abix::loader
