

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

#include "SKL/ABIX/CABI/InterfaceLifecycle.h"

module skl.abix.interface.capi;

import skl.abix.interface;
import skl.abix.error;
import skl.abix.loader;
import skl.abix.runtime;
import skl.abix.utils;


namespace {

// 0.6.0 fixes the C ABI capacity. The C++ templates remain free to pick their
// own compile-time capacities; the accessors below report what this library
// actually allocated.
using Catalog = ::skl::abix::poly::ModuleCatalog<64, 512>;

abix_status map_module_status(::skl::abix::Status status) noexcept {
    using ::skl::abix::poly::ModuleStatus;
    if (status == ModuleStatus::OK || status == ModuleStatus::ALREADY_REGISTERED) return ABIX_SUCCESS;
    if (status == ModuleStatus::BUSY) return ABIX_ERROR_BUSY;
    if (status == ModuleStatus::NOT_REGISTERED) return ABIX_ERROR_NOT_FOUND;
    return ABIX_ERROR_INVALID;
}

abix_status map_manifest_status(::skl::abix::Status status) noexcept {
    using ::skl::abix::poly::ManifestStatus;
    return status == ManifestStatus::OK ? ABIX_SUCCESS : ABIX_ERROR_INVALID;
}

::skl::abix::poly::InterfaceId to_interface_id(abix_interface_id id) noexcept {
    return ::skl::abix::poly::InterfaceId{id.lo, id.hi};
}

void copy_binding(const ::skl::abix::poly::ModuleInterface &in, abix_interface_binding &out) noexcept {
    out.interface_id.lo = in.interface_id.lo;
    out.interface_id.hi = in.interface_id.hi;
    out.interface_version = in.version;
    out.reserved0 = 0;
    out.module_instance = in.module;
    out.methods = reinterpret_cast<const abix_interface_method *>(in.methods);
    out.method_count = in.method_count;
    out.reserved1 = 0;
}

void assign_instance(::skl::abix::poly::ModuleControl &control) noexcept {
    if (control.id == ::skl::abix::poly::INVALID_MODULE_INSTANCE) {
        control.id = ::skl::abix::poly::next_module_instance_id();
    }
}

}   // namespace

struct InterfaceCatalogHandle {
    Catalog registry;
    mutable ::skl::abix::utils::Mutex mutex;
};

struct ModuleControlHandle {
    ::skl::abix::poly::ModuleControl control;
};

inline InterfaceCatalogHandle &catalog_of(abix_interface_catalog *handle) noexcept {
    return *reinterpret_cast<InterfaceCatalogHandle *>(handle);
}

inline const InterfaceCatalogHandle &catalog_of(const abix_interface_catalog *handle) noexcept {
    return *reinterpret_cast<const InterfaceCatalogHandle *>(handle);
}

inline ModuleControlHandle &control_of(abix_module_control *handle) noexcept {
    return *reinterpret_cast<ModuleControlHandle *>(handle);
}

inline const ModuleControlHandle &control_of(const abix_module_control *handle) noexcept {
    return *reinterpret_cast<const ModuleControlHandle *>(handle);
}

extern "C" {

uint32_t abix_interface_lifecycle_version(void) { return ABIX_INTERFACE_LIFECYCLE_VERSION; }

abix_interface_catalog *abix_interface_catalog_create(void) {
    return reinterpret_cast<abix_interface_catalog *>(::skl::abix::mem::create<InterfaceCatalogHandle>());
}

void abix_interface_catalog_destroy(abix_interface_catalog *catalog) {
    if (catalog != nullptr) ::skl::abix::mem::destroy(&catalog_of(catalog));
}

uint32_t abix_interface_catalog_module_capacity(void) { return static_cast<uint32_t>(Catalog::module_capacity()); }

uint32_t abix_interface_catalog_interface_capacity(void) {
    return static_cast<uint32_t>(Catalog::interface_capacity());
}

uint32_t abix_interface_catalog_module_count(const abix_interface_catalog *catalog) {
    if (catalog == nullptr) return 0;
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    return static_cast<uint32_t>(catalog_of(catalog).registry.module_count());
}

uint32_t abix_interface_catalog_interface_count(const abix_interface_catalog *catalog) {
    if (catalog == nullptr) return 0;
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    return static_cast<uint32_t>(catalog_of(catalog).registry.interface_count());
}

abix_module_control *abix_module_control_create(void) {
    auto *handle = ::skl::abix::mem::create<ModuleControlHandle>();
    if (handle != nullptr && handle->control.wait_state() == nullptr) {
        ::skl::abix::mem::destroy(handle);
        return nullptr;
    }
    return reinterpret_cast<abix_module_control *>(handle);
}

void abix_module_control_destroy(abix_module_control *control) {
    if (control != nullptr) ::skl::abix::mem::destroy(&control_of(control));
}

uint64_t abix_module_control_instance(const abix_module_control *control) {
    return control != nullptr ? static_cast<uint64_t>(control_of(control).control.id) : 0;
}

void abix_module_control_set_name(abix_module_control *control, const char *name) {
    if (control != nullptr) control_of(control).control.name = name;
}

abix_status abix_lease_acquire(abix_module_control *control) {
    if (control == nullptr) return ABIX_ERROR_INVALID;
    return ::skl::abix::poly::try_acquire_lease(control_of(control).control) ? ABIX_SUCCESS : ABIX_ERROR_BUSY;
}

abix_status abix_lease_release(abix_module_control *control) {
    if (control == nullptr) return ABIX_ERROR_INVALID;
    return ::skl::abix::poly::release_lease(control_of(control).control) ? ABIX_SUCCESS : ABIX_ERROR_STALE_HANDLE;
}

uint32_t abix_lease_count(const abix_module_control *control) {
    return control != nullptr ? ::skl::abix::poly::module_lease_count(control_of(control).control) : 0;
}

abix_status abix_wait_idle(abix_module_control *control, uint32_t timeout_ms) {
    if (control == nullptr || control_of(control).control.wait_state() == nullptr) return ABIX_ERROR_INVALID;
    return ::skl::abix::poly::wait_for_idle_ms(control_of(control).control, timeout_ms) ? ABIX_SUCCESS
                                                                                        : ABIX_ERROR_BUSY;
}

abix_status abix_interface_register(
    abix_interface_catalog *catalog, abix_module_control *control, const abix_module_manifest *manifest) {
    if (catalog == nullptr || control == nullptr || manifest == nullptr) return ABIX_ERROR_INVALID;
    // Interface/Module.h asserts that the C and C++ manifest layouts match.
    const auto *typed = reinterpret_cast<const ::skl::abix::poly::ModuleManifest *>(manifest);
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    assign_instance(control_of(control).control);
    return map_module_status(catalog_of(catalog).registry.register_module(control_of(control).control, *typed));
}

abix_status abix_interface_unregister(abix_interface_catalog *catalog, uint64_t module_instance) {
    if (catalog == nullptr) return ABIX_ERROR_INVALID;
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    return map_module_status(catalog_of(catalog).registry.unregister_module(module_instance));
}

abix_status abix_interface_find(
    const abix_interface_catalog *catalog, abix_interface_id id, uint32_t version, abix_interface_binding *out) {
    if (catalog == nullptr || out == nullptr) return ABIX_ERROR_INVALID;
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    const auto *binding = catalog_of(catalog).registry.find_first(to_interface_id(id), version);
    if (binding == nullptr) return ABIX_ERROR_NOT_FOUND;
    copy_binding(*binding, *out);
    return ABIX_SUCCESS;
}

uint32_t abix_interface_find_all(const abix_interface_catalog *catalog, abix_interface_id id, uint32_t version,
    abix_interface_binding *out, uint32_t max) {
    if (catalog == nullptr || out == nullptr || max == 0) return 0;
    constexpr size_t kBatch = 64;
    const ::skl::abix::poly::ModuleInterface *batch[kBatch];
    const uint32_t want = max < kBatch ? max : static_cast<uint32_t>(kBatch);
    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    const size_t written = catalog_of(catalog).registry.find_interface(to_interface_id(id), version, batch, want);
    for (size_t i = 0; i < written; ++i)
        copy_binding(*batch[i], out[i]);
    return static_cast<uint32_t>(written);
}

abix_status abix_module_discover(
    void *module_handle, const char *module_path, abix_module_control *control, abix_interface_catalog *catalog) {
    if (module_handle == nullptr || control == nullptr || catalog == nullptr) return ABIX_ERROR_INVALID;

    using QueryFn = const ::skl::abix::poly::ModuleManifest *(*)(void);
    auto handle = static_cast<::skl::abix::loader::NativeHandle>(module_handle);
    auto *query = reinterpret_cast<QueryFn>(::skl::abix::loader::symbol_native(handle, ABIX_MODULE_QUERY_SYMBOL));
    if (query == nullptr) {
        // Probe the removed name only to explain the failure; it is never a
        // fallback. A 0.5 provider must be rebuilt for `abix_module_query`.
        if (::skl::abix::loader::symbol_native(handle, "abix_module_query_v1") != nullptr) {
            ABIX_LOG_ERROR(
                "abix_module_discover: '%s' exports the removed abix_module_query_v1; rebuild it with "
                "abix_module_query",
                module_path != nullptr ? module_path : "<unknown>");
        }
        return ABIX_ERROR_NOT_FOUND;
    }

    const auto *manifest = query();
    const auto manifest_status = ::skl::abix::poly::validate_manifest(manifest);
    if (manifest_status != ::skl::abix::poly::ManifestStatus::OK) return map_manifest_status(manifest_status);

    // From here the loader owns the platform binding: a lease must be able to
    // take a second OS reference and block FreeLibrary/dlclose.
    control_of(control).control.module_handle = module_handle;
    control_of(control).control.module_path = module_path;
    control_of(control).control.pin = &::skl::abix::poly::detail::pin_module;
    control_of(control).control.unpin = &::skl::abix::poly::detail::unpin_module;

    ::skl::abix::utils::LockGuard lock(catalog_of(catalog).mutex);
    assign_instance(control_of(control).control);
    return map_module_status(catalog_of(catalog).registry.register_module(control_of(control).control, *manifest));
}

}   // extern "C"
