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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <SKL/ABIX/CABI/InterfaceLifecycle.h>

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if (!(condition)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            abort();                                                                      \
        }                                                                                 \
    } while (0)

static int dummy_entry(void) { return 0; }

static const abix_interface_method methods[] = {
    {{0x1122334455667788ULL, 0x99aabbccddeeff00ULL}, (uintptr_t)&dummy_entry, 0U, 0U},
};
static const abix_interface_manifest_entry interfaces[] = {
    {{0x1f2e3d4cULL, 0x5a6b7c8dULL}, 1U, 0U, methods, 1U, 0U},
};
static const abix_module_manifest manifest = {
    ABIX_MANIFEST_VERSION,
    0U,
    0U,
    1U,
    interfaces,
    0U,
    0U,
    NULL,
};

int main(void) {
    CHECK(abix_interface_lifecycle_version() == ABIX_INTERFACE_LIFECYCLE_VERSION);

    abix_interface_catalog *catalog = abix_interface_catalog_create();
    abix_module_control *control = abix_module_control_create();
    CHECK(catalog != NULL);
    CHECK(control != NULL);

    CHECK(abix_interface_register(catalog, control, &manifest) == ABIX_SUCCESS);
    CHECK(abix_interface_catalog_module_count(catalog) == 1U);
    CHECK(abix_interface_catalog_interface_count(catalog) == 1U);

    const abix_interface_id id = {0x1f2e3d4cULL, 0x5a6b7c8dULL};
    abix_interface_binding binding;
    CHECK(abix_interface_find(catalog, id, 1U, &binding) == ABIX_SUCCESS);
    CHECK(binding.method_count == 1U);
    CHECK(binding.methods == methods);

    CHECK(abix_lease_acquire(control) == ABIX_SUCCESS);
    CHECK(abix_lease_count(control) == 1U);
    CHECK(abix_lease_release(control) == ABIX_SUCCESS);
    CHECK(abix_lease_count(control) == 0U);

    CHECK(abix_interface_unregister(catalog, abix_module_control_instance(control)) == ABIX_SUCCESS);
    CHECK(abix_interface_catalog_module_count(catalog) == 0U);

    abix_interface_catalog_destroy(catalog);
    abix_module_control_destroy(control);
    return 0;
}
