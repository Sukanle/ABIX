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
#ifndef SKL_ABIX_CABI_INTERFACE_LIFECYCLE_H
#define SKL_ABIX_CABI_INTERFACE_LIFECYCLE_H

/*
 * C ABI for the Interface lifecycle: the catalog, module control/lease and
 * discovery.
 *
 * The contract records themselves live in `CABI/Interface.h`. This header is
 * the compiled half: it owns the registry state machine and the module lease so
 * a C, Rust or Zig consumer can register, find and lease without the C++
 * templates. The polymorphic forwarding layer (`InterfaceRef`, `Proxy`,
 * `Declaration`) stays header-only C++: a ref resolves an adapter once and then
 * calls the native function pointer directly, so routing each call through this
 * ABI would add an indirect hop and lose the template type safety.
 *
 * Link `ABIX::capi_interface` (or `libabix-interface-abi`). The C++ API
 * (`ModuleCatalog`, `ModuleLease`, `discover_module`) remains available and is
 * the implementation this ABI wraps.
 */

#include <stdint.h>

#include "SKL/ABIX/CABI/Config.h"
#include "SKL/ABIX/CABI/Interface.h"
#include "SKL/ABIX/Util/Version.h"

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ABIX_INTERFACE_BUILDING)
#    define ABIX_INTERFACE_API __declspec(dllexport)
#  elif defined(ABIX_INTERFACE_STATIC)
#    define ABIX_INTERFACE_API
#  else
#    define ABIX_INTERFACE_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_INTERFACE_API __attribute__((visibility("default")))
#else
#  define ABIX_INTERFACE_API
#endif

ABIX_CABI_EXTERN_BEGIN

#define ABIX_INTERFACE_LIFECYCLE_VERSION_MAJOR 0
#define ABIX_INTERFACE_LIFECYCLE_VERSION_MINOR 1
#define ABIX_INTERFACE_LIFECYCLE_VERSION_PATCH 0

#define ABIX_INTERFACE_LIFECYCLE_VERSION                                                                    \
    SKL_ABIX_VERSION_NUMBER(ABIX_INTERFACE_LIFECYCLE_VERSION_MAJOR, ABIX_INTERFACE_LIFECYCLE_VERSION_MINOR, \
        ABIX_INTERFACE_LIFECYCLE_VERSION_PATCH)

#define ABIX_INTERFACE_LIFECYCLE_VERSION_STRING                                                                    \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_INTERFACE_LIFECYCLE_VERSION_MAJOR, ABIX_INTERFACE_LIFECYCLE_VERSION_MINOR, \
        ABIX_INTERFACE_LIFECYCLE_VERSION_PATCH)

/* Opaque catalog and per-module control. Create/destroy are the only owners. */
typedef struct abix_interface_catalog abix_interface_catalog;
typedef struct abix_module_control abix_module_control;

/* One resolved implementation of an interface. `methods` points at the
 * provider-owned adapter table; it stays valid while the module is loaded and
 * the binding holds a lease. */
typedef struct abix_interface_binding {
    abix_interface_id interface_id;
    uint32_t interface_version;
    uint32_t reserved0;
    uint64_t module_instance;
    const abix_interface_method *methods;
    uint32_t method_count;
    uint32_t reserved1;
} abix_interface_binding;

/* --- catalog ------------------------------------------------------------- */

/* Capacity is fixed for 0.6.0 and reported by the accessors below. */
ABIX_INTERFACE_API uint32_t abix_interface_lifecycle_version(void);
ABIX_INTERFACE_API abix_interface_catalog *abix_interface_catalog_create(void);
ABIX_INTERFACE_API void abix_interface_catalog_destroy(abix_interface_catalog *catalog);
ABIX_INTERFACE_API uint32_t abix_interface_catalog_module_capacity(void);
ABIX_INTERFACE_API uint32_t abix_interface_catalog_interface_capacity(void);
ABIX_INTERFACE_API uint32_t abix_interface_catalog_module_count(const abix_interface_catalog *catalog);
ABIX_INTERFACE_API uint32_t abix_interface_catalog_interface_count(const abix_interface_catalog *catalog);

/* --- module control and lease ------------------------------------------- */

ABIX_INTERFACE_API abix_module_control *abix_module_control_create(void);
ABIX_INTERFACE_API void abix_module_control_destroy(abix_module_control *control);
ABIX_INTERFACE_API uint64_t abix_module_control_instance(const abix_module_control *control);
ABIX_INTERFACE_API void abix_module_control_set_name(abix_module_control *control, const char *name);

/* Acquiring a lease pins the module at the OS level on the first lease. A
 * failed or racing acquire reports ABIX_ERROR_BUSY and changes nothing. */
ABIX_INTERFACE_API abix_status abix_lease_acquire(abix_module_control *control);
ABIX_INTERFACE_API abix_status abix_lease_release(abix_module_control *control);
ABIX_INTERFACE_API uint32_t abix_lease_count(const abix_module_control *control);
ABIX_INTERFACE_API abix_status abix_wait_idle(abix_module_control *control, uint32_t timeout_ms);

/* --- registration and lookup -------------------------------------------- */

/* Register a validated manifest. `control` must outlive the entry; if it has
 * no instance id yet, registration assigns one (the C ABI acts as the loader).
 * The C and C++ manifest layouts are asserted equal in Interface/Module.h. */
ABIX_INTERFACE_API abix_status abix_interface_register(
    abix_interface_catalog *catalog, abix_module_control *control, const abix_module_manifest *manifest);
/* Begins an unload; succeeds only when every lease has been released. */
ABIX_INTERFACE_API abix_status abix_interface_unregister(abix_interface_catalog *catalog, uint64_t module_instance);

/* Newest implementation of (id, version); version 0 matches any version. */
ABIX_INTERFACE_API abix_status abix_interface_find(
    const abix_interface_catalog *catalog, abix_interface_id id, uint32_t version, abix_interface_binding *out);
/* Every implementation of (id, version); returns the number written (<= max). */
ABIX_INTERFACE_API uint32_t abix_interface_find_all(const abix_interface_catalog *catalog, abix_interface_id id,
    uint32_t version, abix_interface_binding *out, uint32_t max);

/* --- discovery ----------------------------------------------------------- */

/* Resolve `abix_module_query` from an already-loaded module handle, validate
 * the manifest and register it. `module_path` is required on POSIX to take a
 * second OS reference and must outlive the control. A module that only exports
 * the removed `abix_module_query_v1` fails closed with ABIX_ERROR_NOT_FOUND. */
ABIX_INTERFACE_API abix_status abix_module_discover(
    void *module_handle, const char *module_path, abix_module_control *control, abix_interface_catalog *catalog);

ABIX_CABI_EXTERN_END

static_assert(ABIX_INTERFACE_LIFECYCLE_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "interface lifecycle ABI v0.1.0");
static_assert(offsetof(abix_interface_binding, interface_id) == 0, "abix_interface_binding layout changed");
static_assert(offsetof(abix_interface_binding, interface_version) == 16, "abix_interface_binding layout changed");
static_assert(offsetof(abix_interface_binding, module_instance) == 24, "abix_interface_binding layout changed");
static_assert(offsetof(abix_interface_binding, methods) == 32, "abix_interface_binding layout changed");
static_assert(sizeof(abix_interface_binding) == 48, "abix_interface_binding layout changed");

#endif /* SKL_ABIX_CABI_INTERFACE_LIFECYCLE_H */
