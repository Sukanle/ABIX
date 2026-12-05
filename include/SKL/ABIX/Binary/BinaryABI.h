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
#ifndef SKL_ABIX_BINARY_BINARY_ABI_H
#define SKL_ABIX_BINARY_BINARY_ABI_H

// C ABI for the native binary container parser.
//
// `Binary/BinaryImage.h` keeps the C++ `Text` / `Section` / `Export` model and
// the inline find helpers, but the ELF / Mach-O / PE parsing lives in
// `abix-binary`. A consumer compiled with another compiler or another standard
// library can parse an image through the plain C records below without seeing
// `mics::util::vector` or `Text`.
//
// Lifetime: an `abix_binary_image` and every pointer reachable from its info
// record stay valid until `abix_binary_free`. The source bytes are borrowed and
// must outlive the image.

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Util/Config.h"
#include "SKL/ABIX/Util/Version.h"

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(ABIX_BINARY_BUILDING)
#    define ABIX_BINARY_API __declspec(dllexport)
#  elif defined(ABIX_RUNTIME_STATIC)
#    define ABIX_BINARY_API
#  else
#    define ABIX_BINARY_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_BINARY_API __attribute__((visibility("default")))
#else
#  define ABIX_BINARY_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_BINARY_ABI_VERSION_MAJOR 0
#define ABIX_BINARY_ABI_VERSION_MINOR 1
#define ABIX_BINARY_ABI_VERSION_PATCH 0

#define ABIX_BINARY_ABI_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_BINARY_ABI_VERSION_MAJOR, ABIX_BINARY_ABI_VERSION_MINOR, ABIX_BINARY_ABI_VERSION_PATCH)

#define ABIX_BINARY_ABI_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(    \
        ABIX_BINARY_ABI_VERSION_MAJOR, ABIX_BINARY_ABI_VERSION_MINOR, ABIX_BINARY_ABI_VERSION_PATCH)

typedef struct abix_binary_string {
    const char *data;
    size_t size;
} abix_binary_string;

typedef enum abix_binary_format {
    ABIX_BINARY_FORMAT_UNKNOWN = 0,
    ABIX_BINARY_FORMAT_ELF = 1,
    ABIX_BINARY_FORMAT_MACHO = 2,
    ABIX_BINARY_FORMAT_PE = 3
} abix_binary_format;

typedef enum abix_binary_os {
    ABIX_BINARY_OS_UNKNOWN = 0,
    ABIX_BINARY_OS_LINUX = 1,
    ABIX_BINARY_OS_WINDOWS = 2,
    ABIX_BINARY_OS_MACOS = 3,
    ABIX_BINARY_OS_FREEBSD = 4,
    ABIX_BINARY_OS_ANDROID = 5
} abix_binary_os;

typedef enum abix_binary_architecture {
    ABIX_BINARY_ARCH_UNKNOWN = 0,
    ABIX_BINARY_ARCH_X86 = 1,
    ABIX_BINARY_ARCH_X86_64 = 2,
    ABIX_BINARY_ARCH_ARM32 = 3,
    ABIX_BINARY_ARCH_ARM64 = 4,
    ABIX_BINARY_ARCH_RISCV32 = 5,
    ABIX_BINARY_ARCH_RISCV64 = 6
} abix_binary_architecture;

typedef enum abix_binary_endianness {
    ABIX_BINARY_ENDIAN_LITTLE = 0,
    ABIX_BINARY_ENDIAN_BIG = 1
} abix_binary_endianness;

typedef struct abix_binary_target {
    uint8_t format;          // abix_binary_format
    uint8_t os;              // abix_binary_os
    uint8_t endianness;      // abix_binary_endianness
    uint8_t pointer_size;    // 4 or 8
    uint16_t architecture;   // abix_binary_architecture
    uint16_t reserved;
    uint64_t image_base;
} abix_binary_target;

typedef struct abix_binary_section {
    abix_binary_string name;
    abix_binary_string segment;
    uint64_t file_offset;
    uint64_t file_size;
    uint64_t address;
    uint64_t size;
    uint64_t alignment;
    uint32_t type;
    uint32_t reserved;
    uint64_t flags;
} abix_binary_section;

typedef struct abix_binary_export {
    abix_binary_string name;
    uint64_t address;
    uint32_t ordinal;
    uint32_t reserved;
} abix_binary_export;

typedef struct abix_binary_image_info {
    abix_binary_target target;
    uint32_t section_count;
    uint32_t export_count;
    const abix_binary_section *sections;
    const abix_binary_export *exports;
} abix_binary_image_info;

typedef struct abix_binary_image abix_binary_image;

typedef struct abix_binary_error {
    const char *data;
    size_t size;
} abix_binary_error;

typedef struct abix_binary_parse_result {
    abix_binary_image *image;   // null on failure
    abix_binary_error error;    // valid until the next parse on this thread
} abix_binary_parse_result;

// Version probe. A consumer that does not understand the returned value must not
// call the remaining entries.
ABIX_BINARY_API uint32_t abix_binary_abi_version(void);

// Parses one ELF / Mach-O / PE image. `data` is borrowed and must outlive the
// returned image. The result is a C record so the caller does not need a C++
// ABI or a shared STL.
ABIX_BINARY_API abix_binary_parse_result abix_binary_parse(const uint8_t *data, size_t size);

// Releases the image and every record reachable from `abix_binary_info`.
ABIX_BINARY_API void abix_binary_free(abix_binary_image *image);

// The immutable info record, or null when `image` is null.
ABIX_BINARY_API const abix_binary_image_info *abix_binary_info(const abix_binary_image *image);

// Reads the bytes of a canonical ABIX region (".abix.metadata", ".abix.names").
// On success `*data` borrows from the source buffer and `*size` is the region
// length. Returns 1 on success, 0 on failure and fills `error` when it is not
// null.
ABIX_BINARY_API int abix_binary_read_region(const abix_binary_image *image, const char *canonical, const uint8_t **data,
    size_t *size, abix_binary_error *error);

// Pure format probes. They are inline in the C++ header too; these are for a C
// consumer that does not include any C++ machinery.
ABIX_BINARY_API int abix_binary_is_elf(const uint8_t *data, size_t size);
ABIX_BINARY_API int abix_binary_is_macho(const uint8_t *data, size_t size);
ABIX_BINARY_API int abix_binary_is_pe(const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus)
static_assert(ABIX_BINARY_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "binary ABI v0.1.0");
#  if UINTPTR_MAX == UINT64_MAX
static_assert(sizeof(abix_binary_target) == 16, "abix_binary_target layout changed");
static_assert(sizeof(abix_binary_section) == 88, "abix_binary_section layout changed");
static_assert(sizeof(abix_binary_export) == 32, "abix_binary_export layout changed");
static_assert(sizeof(abix_binary_image_info) == 40, "abix_binary_image_info layout changed");
#  endif
#endif

#endif   // SKL_ABIX_BINARY_BINARY_ABI_H
