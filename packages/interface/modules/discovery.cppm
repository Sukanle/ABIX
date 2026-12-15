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

module;
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  undef ERROR
// windows.h defines `interface` as an object-like macro; the module name below
// is a C++ module partition component, not COM.
#  undef interface
#else
#  include <dlfcn.h>
#  if defined(__linux__)
#    include <link.h>
#  endif
#endif

export module skl.abix.interface:discovery;
import skl.abix.dll;
import :module.catalog;
import :module.id;
import skl.abix.utils;

export {

    namespace skl::abix::poly {

    // Discovery ties the loader to the registry: after a module is loaded, ask it
    // for its manifest through the fixed entry, validate it, and register what it
    // implements. The platform export table is only consulted for that one symbol;
    // no interface meaning is inferred from any other export.

    struct DiscoveryResult {
        Status manifest{ManifestStatus::NULL_MANIFEST};
        Status registration{ModuleStatus::INVALID_MANIFEST};
        const ModuleManifest *queried = nullptr;
        // True when the module still exports the removed `abix_module_query_v1`
        // entry. The lookup is already fail-closed; this flag and the log line make
        // the cause explicit instead of reporting a silent "no manifest".
        bool legacy_symbol = false;

        bool ok() const noexcept { return manifest == ManifestStatus::OK && registration == ModuleStatus::OK; }
    };

    namespace detail {

    // Take/remove one OS-level reference to the module so a held lease blocks
    // FreeLibrary/dlclose at the OS level. Windows resolves the base address with
    // GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS (which increments the reference count).
    // POSIX uses RTLD_NOLOAD on the recorded path: that resolves the already-loaded
    // object instead of opening whatever file now sits at the path. On Linux the
    // link_map bases are compared as well, so an atomic file replacement cannot
    // silently pin a different mapping. A single reference is held across all
    // leases: it is taken when the first lease is acquired and dropped when the last
    // is released.
    inline bool pin_module(ModuleControl &control) noexcept {
#ifdef _WIN32
        if (control.module_handle == nullptr) return false;
        HMODULE pinned = nullptr;
        return GetModuleHandleExA(
                   GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCSTR>(control.module_handle), &pinned)
            != 0;
#else
        if (control.module_path == nullptr) return false;
#  if defined(RTLD_NOLOAD)
        void *pinned = dlopen(control.module_path, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD);
#  else
        void *pinned = dlopen(control.module_path, RTLD_NOW | RTLD_LOCAL);
#  endif
        if (pinned == nullptr) return false;
#  if defined(__linux__) && defined(RTLD_DI_LINKMAP)
        link_map *loaded = nullptr;
        link_map *candidate = nullptr;
        if (dlinfo(control.module_handle, RTLD_DI_LINKMAP, &loaded) == 0
            && dlinfo(pinned, RTLD_DI_LINKMAP, &candidate) == 0
            && loaded != candidate) {
            dlclose(pinned);
            return false;
        }
#  endif
        control.pin_state = pinned;
        return true;
#endif
    }

    inline void unpin_module(ModuleControl &control) noexcept {
#ifdef _WIN32
        if (control.module_handle != nullptr) FreeLibrary(reinterpret_cast<HMODULE>(control.module_handle));
#else
        if (control.pin_state != nullptr) {
            dlclose(control.pin_state);
            control.pin_state = nullptr;
        }
#endif
    }

    }   // namespace detail

    // Bind the loaded module's platform identity to the lifecycle control so leases
    // can hold an OS-level reference. The loader (this discovery step) is the only
    // place that knows the handle and path, which is why ModuleControl stays out of
    // the registry.
    inline void bind_module_platform(ModuleControl &control, const dll::Object &module) noexcept {
        control.module_handle = module.module();
        control.module_path = module.module_path();
        control.pin = &detail::pin_module;
        control.unpin = &detail::unpin_module;
    }

    // Resolve `abix_module_query` from a loaded module, validate it, and register
    // its interfaces. `control` is the lifecycle control for this load; it becomes
    // active on success. A missing entry, an unknown manifest version, a malformed
    // manifest or a duplicate declaration all fail explicitly. A provider that only
    // exports the removed 0.5 `abix_module_query_v1` fails closed and is reported
    // through `DiscoveryResult::legacy_symbol`; there is no alias and no fallback.
    template<size_t ModuleCapacity = 16, size_t InterfaceCapacity = 128>
    inline DiscoveryResult discover_module(const dll::Object &module, ModuleControl &control,
        ModuleCatalog<ModuleCapacity, InterfaceCapacity> &registry) noexcept {
        DiscoveryResult result;
        using QueryFn = const ModuleManifest *(*)(void);
        auto query = reinterpret_cast<QueryFn>(module.find_symbol(module_query_symbol));
        if (query == nullptr) {
            // Probe the removed name only to explain the failure. Looking it up is
            // never a fallback: a 0.5 provider must be rebuilt for `abix_module_query`.
            result.legacy_symbol = module.find_symbol("abix_module_query_v1") != nullptr;
            if (result.legacy_symbol) {
                utils::log(utils::LogLevel::ERROR,
                    "discover_module: '%s' exports the removed abix_module_query_v1; rebuild it with abix_module_query",
                    module.module_path() != nullptr ? module.module_path() : "<unknown>");
            }
            result.manifest = ManifestStatus::NULL_MANIFEST;
            result.registration = ModuleStatus::INVALID_MANIFEST;
            return result;
        }
        result.queried = query();
        result.manifest = validate_manifest(result.queried);
        if (result.manifest != ManifestStatus::OK) {
            result.registration = ModuleStatus::INVALID_MANIFEST;
            return result;
        }
        bind_module_platform(control, module);
        // Identity is assigned by the loader, not the catalog. Keep an existing id so
        // a repeated discovery still reports `already_registered` for the same load.
        if (control.id == INVALID_MODULE_INSTANCE) control.id = next_module_instance_id();
        result.registration = registry.register_module(control, *result.queried);
        return result;
    }

    }   // namespace skl::abix::poly
}
