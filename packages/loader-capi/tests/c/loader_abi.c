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

/*
 * The loader C ABI must be usable from a plain C11 consumer: no C++ module,
 * no test support library, no runtime state. This file only includes the
 * published CABI header and links the loader C ABI shared library.
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200'809L
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SKL/ABIX/CABI/Loader.h"

#if defined(_WIN32)
#  include <windows.h>
#  define ABIX_PATH_SEP '\\'
#  define ABIX_PLUGIN_SUFFIX ".dll"
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#  define ABIX_PATH_SEP '/'
#  define ABIX_PLUGIN_SUFFIX ".dylib"
#else
#  include <unistd.h>
#  define ABIX_PATH_SEP '/'
#  define ABIX_PLUGIN_SUFFIX ".so"
#endif

#define ABIX_PATH_CAPACITY 4'096

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if (!(condition)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            abort();                                                                      \
        }                                                                                 \
    } while (0)

static int executable_directory(char *out, size_t capacity) {
    char path[ABIX_PATH_CAPACITY];
#if defined(_WIN32)
    const DWORD length = GetModuleFileNameA(NULL, path, (DWORD)sizeof path);
    if (length == 0 || (size_t)length >= sizeof path) return 0;
#elif defined(__APPLE__)
    uint32_t length = (uint32_t)sizeof path;
    if (_NSGetExecutablePath(path, &length) != 0) return 0;
#else
    const ssize_t length = readlink("/proc/self/exe", path, sizeof path - 1);
    if (length <= 0) return 0;
    path[length] = '\0';
#endif
    char *separator = strrchr(path, ABIX_PATH_SEP);
    if (separator == NULL) return 0;
    *separator = '\0';
    if (strlen(path) >= capacity) return 0;
    strcpy(out, path);
    return 1;
}

static int file_exists(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return 0;
    fclose(file);
    return 1;
}

/* Mirrors abix::test::dll_path: tests run below the bin directory, plugins are
 * copied either next to the test or to the bin root. */
static int find_plugin(const char *name, char *out, size_t capacity) {
    char directory[ABIX_PATH_CAPACITY];
    char relative[6][256];
    char candidate[ABIX_PATH_CAPACITY];
    int i;

    if (!executable_directory(directory, sizeof directory)) return 0;

    snprintf(relative[0], sizeof relative[0], "libabix_test_plugin_%s%s", name, ABIX_PLUGIN_SUFFIX);
    snprintf(relative[1], sizeof relative[1], "lib%s%s", name, ABIX_PLUGIN_SUFFIX);
    snprintf(relative[2], sizeof relative[2], "%s%s", name, ABIX_PLUGIN_SUFFIX);
    snprintf(relative[3], sizeof relative[3], "lib%clib%s%s", ABIX_PATH_SEP, name, ABIX_PLUGIN_SUFFIX);
    snprintf(relative[4], sizeof relative[4], "%s%clib%s%s", name, ABIX_PATH_SEP, name, ABIX_PLUGIN_SUFFIX);
    snprintf(relative[5], sizeof relative[5], "bin%clib%s%s", ABIX_PATH_SEP, name, ABIX_PLUGIN_SUFFIX);

    for (int depth = 0; depth < 8; ++depth) {
        for (i = 0; i < 6; ++i) {
            const int length = snprintf(candidate, sizeof candidate, "%s%c%s", directory, ABIX_PATH_SEP, relative[i]);
            if (length > 0 && (size_t)length < sizeof candidate && file_exists(candidate)) {
                if (strlen(candidate) >= capacity) return 0;
                strcpy(out, candidate);
                return 1;
            }
        }
        char *separator = strrchr(directory, ABIX_PATH_SEP);
        if (separator == NULL) break;
        *separator = '\0';
    }
    return 0;
}

static abix_status backend_open(void *ctx, const char *path, abix_loader_image **out) {
    (void)ctx;
    (void)path;
    if (out != NULL) *out = NULL;
    return ABIX_SUCCESS;
}

static abix_status backend_map(void *ctx, abix_loader_image *image) {
    (void)ctx;
    (void)image;
    return ABIX_SUCCESS;
}

static abix_status backend_unmap(void *ctx, abix_loader_image *image) {
    (void)ctx;
    (void)image;
    return ABIX_SUCCESS;
}

static abix_status resolver_resolve(void *ctx, abix_loader_image *image, const char *name, void **fn) {
    (void)ctx;
    (void)image;
    (void)name;
    if (fn != NULL) *fn = NULL;
    return ABIX_ERROR_NOT_FOUND;
}

static abix_status integrity_digest(void *ctx, const char *path, uint8_t out[32]) {
    (void)ctx;
    (void)path;
    if (out != NULL) memset(out, 0, 32);
    return ABIX_SUCCESS;
}

static abix_status integrity_verify(void *ctx, const uint8_t digest[32], const uint8_t *sig, size_t sig_len) {
    (void)ctx;
    (void)digest;
    (void)sig;
    (void)sig_len;
    return ABIX_SUCCESS;
}

static void test_version_and_errors(void) {
    char missing[64];
    abix_module *module = (abix_module *)(uintptr_t)1;
    abix_module_options options = {0};

    CHECK(abix_loader_api_version() == ABIX_LOADER_API_VERSION);
    snprintf(missing, sizeof missing, "no-such-loader-module%s", ABIX_PLUGIN_SUFFIX);

    CHECK(abix_module_open(NULL, NULL, &module) == ABIX_ERROR_INVALID);
    CHECK(module == NULL);

    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open("", NULL, &module) == ABIX_ERROR_INVALID);
    CHECK(module == NULL);

    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open(missing, NULL, &module) == ABIX_ERROR_IMAGE_INVALID);
    CHECK(module == NULL);

    CHECK(abix_module_open(missing, NULL, NULL) == ABIX_ERROR_INVALID);

    options.abi_version = ABIX_LOADER_API_VERSION;
    options.struct_size = (uint32_t)sizeof options;
    options.lazy = 1;
    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open(missing, &options, &module) == ABIX_ERROR_IMAGE_INVALID);
    CHECK(module == NULL);

    options.abi_version = ABIX_LOADER_API_VERSION - 1U;
    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open(missing, &options, &module) == ABIX_ERROR_LOADER_ABI_MISMATCH);
    CHECK(module == NULL);

    options.abi_version = ABIX_LOADER_API_VERSION;
    options.struct_size = 4;
    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open(missing, &options, &module) == ABIX_ERROR_LOADER_ABI_MISMATCH);
    CHECK(module == NULL);

    options.struct_size = (uint32_t)sizeof options;
    options.reserved = 1;
    module = (abix_module *)(uintptr_t)1;
    CHECK(abix_module_open(missing, &options, &module) == ABIX_ERROR_INVALID);
    CHECK(module == NULL);
}

static void test_load_and_resolve(void) {
    char plugin[ABIX_PATH_CAPACITY];
    abix_module *module = NULL;
    void *symbol = (void *)(uintptr_t)1;

    CHECK(find_plugin("plain_c_dll", plugin, sizeof plugin));
    CHECK(abix_module_open(plugin, NULL, &module) == ABIX_SUCCESS);
    CHECK(module != NULL);

    int (*add)(int, int) = (int (*)(int, int))abix_module_symbol(module, "plain_add");
    CHECK(add != NULL);
    CHECK(add(2, 3) == 5);
    CHECK(abix_module_symbol(module, "no_such_symbol") == NULL);
    CHECK(abix_module_symbol(NULL, "plain_add") == NULL);
    CHECK(abix_module_symbol(module, NULL) == NULL);

    CHECK(abix_module_resolve(module, "plain_add", &symbol) == ABIX_SUCCESS);
    CHECK(symbol != NULL);
    symbol = (void *)(uintptr_t)1;
    CHECK(abix_module_resolve(module, "no_such_symbol", &symbol) == ABIX_ERROR_NOT_FOUND);
    CHECK(symbol == NULL);
    CHECK(abix_module_resolve(NULL, "plain_add", &symbol) == ABIX_ERROR_INVALID);

    CHECK(abix_module_close(module) == ABIX_SUCCESS);
    CHECK(abix_module_close(NULL) == ABIX_ERROR_INVALID);
}

static void test_registry(void) {
    abix_loader_registry *registry = NULL;
    const abix_loader_backend *found_backend = NULL;
    const abix_symbol_resolver *found_resolver = NULL;
    const abix_integrity_provider *found_integrity = NULL;

    CHECK(abix_loader_registry_process() != NULL);
    CHECK(abix_loader_registry_create(&registry) == ABIX_SUCCESS);
    CHECK(registry != NULL);

    abix_loader_backend backend = {0};
    backend.abi_version = ABIX_LOADER_BACKEND_VERSION;
    backend.struct_size = (uint32_t)sizeof backend;
    backend.open = backend_open;
    backend.map = backend_map;
    backend.unmap = backend_unmap;

    abix_symbol_resolver resolver = {0};
    resolver.abi_version = ABIX_SYMBOL_RESOLVER_VERSION;
    resolver.struct_size = (uint32_t)sizeof resolver;
    resolver.resolve = resolver_resolve;

    abix_integrity_provider integrity = {0};
    integrity.abi_version = ABIX_INTEGRITY_PROVIDER_VERSION;
    integrity.struct_size = (uint32_t)sizeof integrity;
    integrity.artifact_digest = integrity_digest;
    integrity.verify = integrity_verify;

    CHECK(abix_loader_registry_register_backend(registry, 7, &backend) == ABIX_SUCCESS);
    CHECK(abix_loader_registry_register_resolver(registry, 7, &resolver) == ABIX_SUCCESS);
    CHECK(abix_loader_registry_register_integrity(registry, 7, &integrity) == ABIX_SUCCESS);

    CHECK(abix_loader_registry_find_backend(registry, 7, &found_backend) == ABIX_SUCCESS);
    CHECK(abix_loader_registry_find_resolver(registry, 7, &found_resolver) == ABIX_SUCCESS);
    CHECK(abix_loader_registry_find_integrity(registry, 7, &found_integrity) == ABIX_SUCCESS);
    CHECK(found_backend != NULL && found_backend->open == backend_open);
    CHECK(found_resolver != NULL && found_resolver->resolve == resolver_resolve);
    CHECK(found_integrity != NULL && found_integrity->verify == integrity_verify);

    CHECK(abix_loader_registry_register_backend(registry, 7, &backend) == ABIX_ERROR_BUSY);
    CHECK(abix_loader_registry_register_backend(registry, 0, &backend) == ABIX_ERROR_INVALID);
    CHECK(abix_loader_registry_find_backend(registry, 0, &found_backend) == ABIX_ERROR_NOT_FOUND);
    CHECK(abix_loader_registry_find_backend(registry, 99, &found_backend) == ABIX_ERROR_NOT_FOUND);

    abix_loader_backend bad = backend;
    bad.abi_version = ABIX_LOADER_BACKEND_VERSION - 1U;
    CHECK(abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_LOADER_ABI_MISMATCH);
    bad = backend;
    bad.struct_size = 4;
    CHECK(abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_LOADER_ABI_MISMATCH);
    bad = backend;
    bad.unmap = NULL;
    CHECK(abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_INVALID);

    const abix_symbol_resolver *dl = abix_loader_resolver_dl();
    CHECK(dl != NULL);
    CHECK(dl->abi_version == ABIX_SYMBOL_RESOLVER_VERSION);
    CHECK(dl->resolve != NULL);

    abix_loader_registry_destroy(registry);
    CHECK(abix_loader_registry_find_backend(NULL, 7, &found_backend) == ABIX_ERROR_INVALID);
}

int main(void) {
    test_version_and_errors();
    test_load_and_resolve();
    test_registry();
    return 0;
}
