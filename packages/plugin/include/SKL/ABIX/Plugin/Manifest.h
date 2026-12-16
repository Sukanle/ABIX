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
#ifndef SKL_ABIX_PLUGIN_MANIFEST_H
#define SKL_ABIX_PLUGIN_MANIFEST_H

#include <stddef.h>
#include <stdint.h>

/*
 * The optional plugin manifest. It is deliberately separate from the fixed
 * 40-byte interface manifest: a module without this export is still a legal
 * leaf module. All pointers are provider-owned and valid while the module is
 * loaded. Unknown flags, versions or non-zero reserved fields fail closed.
 */

#define ABIX_PLUGIN_MANIFEST_VERSION 1U
#define ABIX_PLUGIN_QUERY_SYMBOL "abix_plugin_query"
#define ABIX_PLUGIN_MAX_DEPENDENCIES 64U
#define ABIX_PLUGIN_MAX_CAPABILITIES 256U
#define ABIX_PLUGIN_MAX_NAME 255U

#define ABIX_DEP_REQUIRED (1U << 0)
#define ABIX_DEP_OPTIONAL (1U << 1)
#define ABIX_DEP_ANY_VERSION (1U << 2)

typedef struct abix_semver {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t reserved; /* must be 0 */
} abix_semver;

typedef struct abix_plugin_hash {
    uint64_t lo;
    uint64_t hi;
} abix_plugin_hash;

typedef struct abix_plugin_dependency {
    const char *name;          /* UTF-8, NUL-terminated, provider-owned */
    abix_semver min_version;   /* inclusive */
    abix_semver max_version;   /* inclusive unless ABIX_DEP_ANY_VERSION */
    abix_plugin_hash abi_hash; /* all-zero means ignore */
    uint32_t flags;            /* ABIX_DEP_* */
    uint32_t reserved;         /* must be 0 */
} abix_plugin_dependency;

typedef struct abix_plugin_capability {
    abix_plugin_hash interface_id;
    uint32_t interface_version;
    uint32_t flags;
} abix_plugin_capability;

typedef struct abix_plugin_manifest {
    uint32_t manifest_version; /* ABIX_PLUGIN_MANIFEST_VERSION */
    uint32_t flags;
    const char *name; /* UTF-8, stable plugin name */
    abix_semver version;
    const abix_plugin_dependency *dependencies;
    uint32_t dependency_count;
    uint32_t capability_count;
    const abix_plugin_capability *capabilities;
    const void *extensions;
    uint32_t extension_count;
    uint32_t reserved; /* must be 0 */
} abix_plugin_manifest;

typedef const abix_plugin_manifest *(*abix_plugin_query_fn)(void);

#if defined(_WIN32)
#  define ABIX_PLUGIN_API __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_PLUGIN_API __attribute__((visibility("default")))
#else
#  define ABIX_PLUGIN_API
#endif

#define ABIX_DEFINE_PLUGIN_QUERY(manifest_ptr) \
    ABIX_PLUGIN_API const abix_plugin_manifest *abix_plugin_query(void) { return (manifest_ptr); }

#endif /* SKL_ABIX_PLUGIN_MANIFEST_H */
