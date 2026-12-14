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

// The 0.7.0 loader C ABI.
//
// This translation unit owns the C records and the registry. It deliberately
// links only `abix.loader` (which is itself independent of the RCU allocator):
// a consumer that only wants dlopen/dlsym does not inherit libstate.

module;

#include "SKL/ABIX/CABI/Loader.h"

#include <cstdlib>
#include <new>

module skl.abix.loader.capi;

import std.compat;
import skl.abix.loader;

struct ModuleHandle {
    explicit ModuleHandle(skl::abix::loader::Module &&loaded) noexcept
        : module(static_cast<skl::abix::loader::Module &&>(loaded)) {}

    skl::abix::loader::Module module;
};

namespace {

constexpr uint32_t kBuiltinLoaderId = 0;
constexpr size_t kRegistryCapacity = 32;

template<typename T>
struct RegistrySlot {
    uint32_t loader_id = 0;
    bool used = false;
    T value{};
};

struct abix_loader_registry_impl {
    std::mutex mutex;
    bool owned = true;
    RegistrySlot<abix_loader_backend> backends[kRegistryCapacity];
    RegistrySlot<abix_symbol_resolver> resolvers[kRegistryCapacity];
    RegistrySlot<abix_integrity_provider> integrities[kRegistryCapacity];
};

bool valid_struct(
    uint32_t abi_version, uint32_t struct_size, uint32_t expected_version, size_t expected_size) noexcept {
    if (abi_version != expected_version) return false;
    return struct_size == 0 || struct_size >= expected_size;
}

template<typename T>
abix_status register_slot(RegistrySlot<T> (&slots)[kRegistryCapacity], uint32_t loader_id, const T &value) noexcept {
    if (loader_id == kBuiltinLoaderId) return ABIX_ERROR_INVALID;
    for (auto &slot : slots) {
        if (slot.used && slot.loader_id == loader_id) return ABIX_ERROR_BUSY;
    }
    for (auto &slot : slots) {
        if (!slot.used) {
            slot.loader_id = loader_id;
            slot.value = value;
            slot.used = true;
            return ABIX_SUCCESS;
        }
    }
    return ABIX_ERROR_BUSY;
}

template<typename T>
abix_status find_slot(const RegistrySlot<T> (&slots)[kRegistryCapacity], uint32_t loader_id, const T **out) noexcept {
    if (out == nullptr) return ABIX_ERROR_INVALID;
    *out = nullptr;
    if (loader_id == kBuiltinLoaderId) return ABIX_ERROR_NOT_FOUND;
    for (const auto &slot : slots) {
        if (slot.used && slot.loader_id == loader_id) {
            *out = &slot.value;
            return ABIX_SUCCESS;
        }
    }
    return ABIX_ERROR_NOT_FOUND;
}

abix_loader_registry *process_registry() noexcept {
    static abix_loader_registry *registry = []() noexcept -> abix_loader_registry * {
        void *raw = std::malloc(sizeof(abix_loader_registry_impl));
        if (raw == nullptr) return nullptr;
        auto *impl = new (raw) abix_loader_registry_impl;
        impl->owned = false;
        return reinterpret_cast<abix_loader_registry *>(impl);
    }();
    return registry;
}

abix_status dl_resolve(void *, abix_loader_image *image, const char *name, void **fn) noexcept {
    if (image == nullptr || name == nullptr || fn == nullptr) return ABIX_ERROR_INVALID;
    *fn = abix_module_symbol(reinterpret_cast<abix_module *>(image), name);
    return *fn != nullptr ? ABIX_SUCCESS : ABIX_ERROR_NOT_FOUND;
}

const abix_symbol_resolver kDlResolver{ABIX_SYMBOL_RESOLVER_VERSION, sizeof(abix_symbol_resolver), nullptr, dl_resolve};

}   // namespace

extern "C" {

ABIX_LOADER_API uint32_t abix_loader_api_version(void) { return ABIX_LOADER_API_VERSION; }

ABIX_LOADER_API uint32_t abix_loader_id_from_name(const char *name) { return skl::abix::loader::id_from_name(name); }

ABIX_LOADER_API abix_status abix_module_open(const char *path, const abix_module_options *options, abix_module **out) {
    if (out == nullptr) return ABIX_ERROR_INVALID;
    *out = nullptr;
    if (path == nullptr || path[0] == '\0') return ABIX_ERROR_INVALID;

    skl::abix::loader::Options os_options{};
    if (options != nullptr) {
        if (!valid_struct(
                options->abi_version, options->struct_size, ABIX_LOADER_API_VERSION, sizeof(abix_module_options))) {
            return ABIX_ERROR_LOADER_ABI_MISMATCH;
        }
        if (options->reserved != 0) return ABIX_ERROR_INVALID;
        os_options.lazy = options->lazy != 0;
        os_options.global = options->global != 0;
        os_options.nodelete = options->nodelete != 0;
    }

    auto loaded = skl::abix::loader::Module::open(path, os_options);
    if (!loaded) return ABIX_ERROR_IMAGE_INVALID;

    void *raw = std::malloc(sizeof(ModuleHandle));
    if (raw == nullptr) return ABIX_ERROR_OUT_OF_MEMORY;
    *out = reinterpret_cast<abix_module *>(new (raw) ModuleHandle(static_cast<skl::abix::loader::Module &&>(*loaded)));
    return ABIX_SUCCESS;
}

ABIX_LOADER_API void *abix_module_symbol(abix_module *module, const char *name) {
    if (module == nullptr || name == nullptr) return nullptr;
    return reinterpret_cast<ModuleHandle *>(module)->module.symbol(name);
}

ABIX_LOADER_API abix_status abix_module_close(abix_module *module) {
    if (module == nullptr) return ABIX_ERROR_INVALID;
    auto *handle = reinterpret_cast<ModuleHandle *>(module);
    const auto status = handle->module.close();
    handle->~ModuleHandle();
    std::free(handle);
    return status.ok() ? ABIX_SUCCESS : ABIX_ERROR_INVALID;
}

ABIX_LOADER_API const abix_symbol_resolver *abix_loader_resolver_dl(void) { return &kDlResolver; }

ABIX_LOADER_API abix_status abix_module_resolve(abix_module *module, const char *name, void **out) {
    if (out == nullptr) return ABIX_ERROR_INVALID;
    *out = nullptr;
    if (module == nullptr || name == nullptr) return ABIX_ERROR_INVALID;
    *out = abix_module_symbol(module, name);
    return *out != nullptr ? ABIX_SUCCESS : ABIX_ERROR_NOT_FOUND;
}

ABIX_LOADER_API abix_status abix_loader_registry_create(abix_loader_registry **out) {
    if (out == nullptr) return ABIX_ERROR_INVALID;
    *out = nullptr;
    void *raw = std::malloc(sizeof(abix_loader_registry_impl));
    if (raw == nullptr) return ABIX_ERROR_OUT_OF_MEMORY;
    *out = reinterpret_cast<abix_loader_registry *>(new (raw) abix_loader_registry_impl);
    return ABIX_SUCCESS;
}

ABIX_LOADER_API void abix_loader_registry_destroy(abix_loader_registry *registry) {
    if (registry == nullptr) return;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    if (!impl->owned) return;
    impl->~abix_loader_registry_impl();
    std::free(impl);
}

ABIX_LOADER_API abix_loader_registry *abix_loader_registry_process(void) { return process_registry(); }

ABIX_LOADER_API abix_status abix_loader_registry_register_backend(
    abix_loader_registry *registry, uint32_t loader_id, const abix_loader_backend *backend) {
    if (registry == nullptr || backend == nullptr) return ABIX_ERROR_INVALID;
    if (!valid_struct(
            backend->abi_version, backend->struct_size, ABIX_LOADER_BACKEND_VERSION, sizeof(abix_loader_backend))) {
        return ABIX_ERROR_LOADER_ABI_MISMATCH;
    }
    if (backend->open == nullptr || backend->map == nullptr || backend->unmap == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return register_slot(impl->backends, loader_id, *backend);
}

ABIX_LOADER_API abix_status abix_loader_registry_register_resolver(
    abix_loader_registry *registry, uint32_t loader_id, const abix_symbol_resolver *resolver) {
    if (registry == nullptr || resolver == nullptr) return ABIX_ERROR_INVALID;
    if (!valid_struct(
            resolver->abi_version, resolver->struct_size, ABIX_SYMBOL_RESOLVER_VERSION, sizeof(abix_symbol_resolver))) {
        return ABIX_ERROR_LOADER_ABI_MISMATCH;
    }
    if (resolver->resolve == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return register_slot(impl->resolvers, loader_id, *resolver);
}

ABIX_LOADER_API abix_status abix_loader_registry_register_integrity(
    abix_loader_registry *registry, uint32_t loader_id, const abix_integrity_provider *integrity) {
    if (registry == nullptr || integrity == nullptr) return ABIX_ERROR_INVALID;
    if (!valid_struct(integrity->abi_version, integrity->struct_size, ABIX_INTEGRITY_PROVIDER_VERSION,
            sizeof(abix_integrity_provider))) {
        return ABIX_ERROR_LOADER_ABI_MISMATCH;
    }
    if (integrity->artifact_digest == nullptr || integrity->verify == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return register_slot(impl->integrities, loader_id, *integrity);
}

ABIX_LOADER_API abix_status abix_loader_registry_find_backend(
    abix_loader_registry *registry, uint32_t loader_id, const abix_loader_backend **out) {
    if (registry == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return find_slot(impl->backends, loader_id, out);
}

ABIX_LOADER_API abix_status abix_loader_registry_find_resolver(
    abix_loader_registry *registry, uint32_t loader_id, const abix_symbol_resolver **out) {
    if (registry == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return find_slot(impl->resolvers, loader_id, out);
}

ABIX_LOADER_API abix_status abix_loader_registry_find_integrity(
    abix_loader_registry *registry, uint32_t loader_id, const abix_integrity_provider **out) {
    if (registry == nullptr) return ABIX_ERROR_INVALID;
    auto *impl = reinterpret_cast<abix_loader_registry_impl *>(registry);
    std::lock_guard<std::mutex> lock(impl->mutex);
    return find_slot(impl->integrities, loader_id, out);
}

}   // extern "C"
