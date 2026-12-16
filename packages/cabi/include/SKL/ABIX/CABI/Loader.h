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
#ifndef SKL_ABIX_CABI_LOADER_H
#define SKL_ABIX_CABI_LOADER_H

#include "SKL/ABIX/CABI/Config.h"
#include "SKL/ABIX/CABI/Status.h"

/*
 * 0.7.0 loader C ABI.
 *
 * Three independent injection points share one status vocabulary:
 *
 *   abix_loader_backend    bytes -> mapped image -> initializers -> unmap
 *   abix_symbol_resolver   mapped image -> symbol (DlResolver / ImageResolver)
 *   abix_integrity_provider artifact bytes -> digest -> signature verification
 *
 * The built-in OS loader (`abix_module_open/symbol/close`) is the reference
 * path: it links only the loader layer, not the RCU allocator or hash index.
 * A third-party backend owns its image bytes; ABIX never calls `free` on them.
 *
 * Rules common to every callback:
 *   - arguments are borrowed for the duration of the call;
 *   - a callback must not throw a C++ exception across this boundary;
 *   - a failure returns a non-zero `abix_status` and leaves `*out` unchanged;
 *   - `struct_size` zero means "this header's layout"; a smaller or unknown
 *     `abi_version` is rejected with ABIX_ERROR_LOADER_ABI_MISMATCH.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Macros.h"

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ABIX_LOADER_BUILDING)
#    define ABIX_LOADER_API __declspec(dllexport)
#  elif defined(ABIX_RUNTIME_STATIC)
#    define ABIX_LOADER_API
#  else
#    define ABIX_LOADER_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_LOADER_API __attribute__((visibility("default")))
#else
#  define ABIX_LOADER_API
#endif

ABIX_CABI_EXTERN_BEGIN

/* ---- versions ---- */

#define ABIX_LOADER_API_VERSION_MAJOR 0
#define ABIX_LOADER_API_VERSION_MINOR 1
#define ABIX_LOADER_API_VERSION_PATCH 0

#define ABIX_LOADER_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_LOADER_API_VERSION_MAJOR, ABIX_LOADER_API_VERSION_MINOR, ABIX_LOADER_API_VERSION_PATCH)

#define ABIX_LOADER_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(    \
        ABIX_LOADER_API_VERSION_MAJOR, ABIX_LOADER_API_VERSION_MINOR, ABIX_LOADER_API_VERSION_PATCH)

#define ABIX_LOADER_BACKEND_VERSION_MAJOR 0
#define ABIX_LOADER_BACKEND_VERSION_MINOR 1
#define ABIX_LOADER_BACKEND_VERSION_PATCH 0

#define ABIX_LOADER_BACKEND_VERSION \
    SKL_ABIX_VERSION_NUMBER(        \
        ABIX_LOADER_BACKEND_VERSION_MAJOR, ABIX_LOADER_BACKEND_VERSION_MINOR, ABIX_LOADER_BACKEND_VERSION_PATCH)

#define ABIX_LOADER_BACKEND_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(        \
        ABIX_LOADER_BACKEND_VERSION_MAJOR, ABIX_LOADER_BACKEND_VERSION_MINOR, ABIX_LOADER_BACKEND_VERSION_PATCH)

#define ABIX_SYMBOL_RESOLVER_VERSION_MAJOR 0
#define ABIX_SYMBOL_RESOLVER_VERSION_MINOR 1
#define ABIX_SYMBOL_RESOLVER_VERSION_PATCH 0

#define ABIX_SYMBOL_RESOLVER_VERSION \
    SKL_ABIX_VERSION_NUMBER(         \
        ABIX_SYMBOL_RESOLVER_VERSION_MAJOR, ABIX_SYMBOL_RESOLVER_VERSION_MINOR, ABIX_SYMBOL_RESOLVER_VERSION_PATCH)

#define ABIX_SYMBOL_RESOLVER_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(         \
        ABIX_SYMBOL_RESOLVER_VERSION_MAJOR, ABIX_SYMBOL_RESOLVER_VERSION_MINOR, ABIX_SYMBOL_RESOLVER_VERSION_PATCH)

#define ABIX_INTEGRITY_PROVIDER_VERSION_MAJOR 0
#define ABIX_INTEGRITY_PROVIDER_VERSION_MINOR 1
#define ABIX_INTEGRITY_PROVIDER_VERSION_PATCH 0

#define ABIX_INTEGRITY_PROVIDER_VERSION                                                                   \
    SKL_ABIX_VERSION_NUMBER(ABIX_INTEGRITY_PROVIDER_VERSION_MAJOR, ABIX_INTEGRITY_PROVIDER_VERSION_MINOR, \
        ABIX_INTEGRITY_PROVIDER_VERSION_PATCH)

#define ABIX_INTEGRITY_PROVIDER_VERSION_STRING                                                                   \
    SKL_ABIX_VERSION_STRING_TRIPLE(ABIX_INTEGRITY_PROVIDER_VERSION_MAJOR, ABIX_INTEGRITY_PROVIDER_VERSION_MINOR, \
        ABIX_INTEGRITY_PROVIDER_VERSION_PATCH)

#define ABIX_LOADER_REGISTRY_VERSION_MAJOR 0
#define ABIX_LOADER_REGISTRY_VERSION_MINOR 1
#define ABIX_LOADER_REGISTRY_VERSION_PATCH 0

#define ABIX_LOADER_REGISTRY_VERSION \
    SKL_ABIX_VERSION_NUMBER(         \
        ABIX_LOADER_REGISTRY_VERSION_MAJOR, ABIX_LOADER_REGISTRY_VERSION_MINOR, ABIX_LOADER_REGISTRY_VERSION_PATCH)

#define ABIX_LOADER_REGISTRY_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(         \
        ABIX_LOADER_REGISTRY_VERSION_MAJOR, ABIX_LOADER_REGISTRY_VERSION_MINOR, ABIX_LOADER_REGISTRY_VERSION_PATCH)

/* ---- built-in OS loader ---- */

typedef struct abix_module abix_module;

typedef struct abix_module_options {
    uint32_t abi_version; /* ABIX_LOADER_API_VERSION */
    uint32_t struct_size;
    uint8_t lazy;
    uint8_t global;
    uint8_t nodelete;
    uint8_t reserved; /* must be 0 */
} abix_module_options;

/* Probe the loader C ABI. A caller must not use the entry points below when
 * the returned value is not the version it was compiled against. */
ABIX_LOADER_API uint32_t abix_loader_api_version(void);

/* Stable loader id for a backend name from a plugin policy. Empty and the
 * built-in spellings ("builtin", "os", "dlopen") map to 0; other names use
 * FNV-1a 32 with zero remapped to 1. Registering the same id twice is BUSY. */
ABIX_LOADER_API uint32_t abix_loader_id_from_name(const char *name);

/* Open a standard OS module. `options` may be null for the defaults.
 * On failure `*out` is left null. The module owns its diagnostic path copy. */
ABIX_LOADER_API abix_status abix_module_open(const char *path, const abix_module_options *options, abix_module **out);

/* Resolve an untyped symbol. The pointer is valid only until close. */
ABIX_LOADER_API void *abix_module_symbol(abix_module *module, const char *name);

/* Release the OS reference and destroy the handle. The handle is invalid after
 * this call, including when the function returns a failure. */
ABIX_LOADER_API abix_status abix_module_close(abix_module *module);

/* Convenience form: `abix_module_symbol` with a status and an out-parameter.
 * Returns ABIX_ERROR_NOT_FOUND when the symbol is absent. */
ABIX_LOADER_API abix_status abix_module_resolve(abix_module *module, const char *name, void **out);

/* ---- third-party loader backend ---- */

typedef struct abix_loader_image abix_loader_image;

typedef struct abix_loader_backend {
    uint32_t abi_version; /* ABIX_LOADER_BACKEND_VERSION */
    uint32_t struct_size;
    void *ctx;

    /* Open and decrypt. Executable mapping is not required yet. */
    abix_status (*open)(void *ctx, const char *path, abix_loader_image **out);

    /* Map the image. A failure must roll back the resources from `open`. */
    abix_status (*map)(void *ctx, abix_loader_image *image);

    /* Run .init_array / TLS initialization once, before publish. */
    abix_status (*run_initializers)(void *ctx, abix_loader_image *image);

    /* Clear and unmap. Called only after an RCU grace period; idempotent. */
    abix_status (*unmap)(void *ctx, abix_loader_image *image);

    /* Optional decrypted metadata region. `*data` may be null with `*len == 0`. */
    abix_status (*metadata)(void *ctx, abix_loader_image *image, const uint8_t **data, size_t *len);

    /* Optional; used only when no abix_symbol_resolver is registered. */
    abix_status (*symbol)(void *ctx, abix_loader_image *image, const char *name, void **fn);

    /* Optional canonical digest of the mapped image. */
    abix_status (*image_digest)(void *ctx, abix_loader_image *image, uint8_t out[32]);

    /* Optional mapped image view for the built-in ImageResolver. `base` is the
     * image's preferred load address and `size` bounds every table read. A
     * backend that provides neither `symbol` nor a registered resolver must
     * implement this for standard ELF / PE / Mach-O images. */
    abix_status (*image_view)(void *ctx, abix_loader_image *image, const void **base, size_t *size);
} abix_loader_backend;

/* ---- symbol resolver ---- */

typedef struct abix_symbol_resolver {
    uint32_t abi_version; /* ABIX_SYMBOL_RESOLVER_VERSION */
    uint32_t struct_size;
    void *ctx;

    /* Resolve a symbol on an already mapped image. */
    abix_status (*resolve)(void *ctx, abix_loader_image *image, const char *name, void **fn);
} abix_symbol_resolver;

/* Default DlResolver for the built-in OS loader. The `image` argument of
 * `resolve` is the matching `abix_module *`; `ctx` is unused. A third-party
 * backend with its own image layout must register a real resolver instead. */
ABIX_LOADER_API const abix_symbol_resolver *abix_loader_resolver_dl(void);

/* ---- integrity provider ---- */

typedef struct abix_integrity_provider {
    uint32_t abi_version; /* ABIX_INTEGRITY_PROVIDER_VERSION */
    uint32_t struct_size;
    void *ctx;

    /* Digest the distributed bytes (ciphertext/archive), before decryption. */
    abix_status (*artifact_digest)(void *ctx, const char *path, uint8_t out[32]);

    /* Verify a detached signature over that digest. */
    abix_status (*verify)(void *ctx, const uint8_t digest[32], const uint8_t *sig, size_t sig_len);
} abix_integrity_provider;

/* ---- registry ---- */

typedef struct abix_loader_registry abix_loader_registry;

/* loader_id 0 is the built-in OS loader. A registered id is a stable uint32_t;
 * a missing id fails closed and never falls back to dlopen. */
ABIX_LOADER_API abix_status abix_loader_registry_create(abix_loader_registry **out);
ABIX_LOADER_API void abix_loader_registry_destroy(abix_loader_registry *registry);

/* The process-wide registry used when LoadOptions does not carry one. */
ABIX_LOADER_API abix_loader_registry *abix_loader_registry_process(void);

ABIX_LOADER_API abix_status abix_loader_registry_register_backend(
    abix_loader_registry *registry, uint32_t loader_id, const abix_loader_backend *backend);
ABIX_LOADER_API abix_status abix_loader_registry_register_resolver(
    abix_loader_registry *registry, uint32_t loader_id, const abix_symbol_resolver *resolver);
ABIX_LOADER_API abix_status abix_loader_registry_register_integrity(
    abix_loader_registry *registry, uint32_t loader_id, const abix_integrity_provider *integrity);

ABIX_LOADER_API abix_status abix_loader_registry_find_backend(
    abix_loader_registry *registry, uint32_t loader_id, const abix_loader_backend **out);
ABIX_LOADER_API abix_status abix_loader_registry_find_resolver(
    abix_loader_registry *registry, uint32_t loader_id, const abix_symbol_resolver **out);
ABIX_LOADER_API abix_status abix_loader_registry_find_integrity(
    abix_loader_registry *registry, uint32_t loader_id, const abix_integrity_provider **out);

ABIX_CABI_EXTERN_END

static_assert(sizeof(abix_module_options) == 12, "abix_module_options layout changed");
static_assert(offsetof(abix_module_options, lazy) == 8, "abix_module_options::lazy offset changed");
static_assert(sizeof(abix_loader_backend) == 80, "abix_loader_backend layout changed");
static_assert(sizeof(abix_symbol_resolver) == 24, "abix_symbol_resolver layout changed");
static_assert(sizeof(abix_integrity_provider) == 32, "abix_integrity_provider layout changed");

#if ABIX_LOADER_API_VERSION != SKL_ABIX_VERSION_NUMBER(0, 1, 0)
#  error the loader C ABI version is 0.1.0
#endif

#endif   // SKL_ABIX_CABI_LOADER_H
