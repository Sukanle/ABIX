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
#ifndef SKL_ABIX_UTIL_VERSION_H
#define SKL_ABIX_UTIL_VERSION_H

// ABIX version system.
//
// Every ABIX version is one unsigned integer, packed as
//
//   major * 10'000'000 + minor * 100'000 + patch
//
// `major` and `minor` are reduced to two decimal digits, `patch` to five, so
// the value fits a `uint32_t` and still orders correctly across releases:
//
//   SKL_ABIX_VERSION_NUMBER(0, 4, 0) == 400000
//
// `SKL_ABIX_PROJECT_VERSION` is the release version and
// `SKL_ABIX_FORMAT_VERSION` is the `.abix` container generation. They are
// independent: the container restarts its numbering at 0.4.0 and only moves
// when the wire layout changes.
//
// `SKL_ABIX_VERSION(x)` is a different, older macro: it hashes a version
// string into a DLL entry token (see `SKL/ABIX/DLL/Export.h`). The release
// version is spelled `SKL_ABIX_PROJECT_VERSION` to keep the two apart.
//
// This header is the single source of truth. CMake reads the three
// `*_VERSION_MAJOR/MINOR/PATCH` triples from here (see CMakeLists.txt), so the
// numeric macros, `ABIX_VERSION` in the installed package and the version
// string cannot drift apart.

// Pack a semantic version into one unsigned integer. `major` and `minor` are
// reduced to two decimal digits, `patch` to five.
// clang-format off
// The literals are spelled without C++14 digit separators so this header also
// compiles as C11 (the C ABI headers include it). clang-format would otherwise
// insert them.
#define SKL_ABIX_VERSION_NUMBER(major, minor, patch) \
    ((((major) % 100U) * 10000000U) + (((minor) % 100U) * 100000U) + ((patch) % 100000U))
// clang-format on

// Unpack a value produced by SKL_ABIX_VERSION_NUMBER into three unsigned int
// variables. The caller supplies the trailing semicolon:
//
//   SKL_ABIX_VERSION_EXTRACT(version, major, minor, patch);
//
// clang-format off
// Plain literals keep this header valid C11; see the note in Version.h.
#define SKL_ABIX_VERSION_EXTRACT(version, major, minor, patch) \
    major = ((version) / 10000000U);                           \
    minor = (((version) / 100000U) % 100U);                    \
    patch = ((version) % 100000U)
// clang-format on

#define SKL_ABIX_STRINGIFY_DETAIL(value) #value
#define SKL_ABIX_STRINGIFY(value) SKL_ABIX_STRINGIFY_DETAIL(value)

// Build a "MAJOR.MINOR.PATCH" string from a component's triple. The triple
// must be plain decimal macro values so the stringification stays valid in C11.
#define SKL_ABIX_VERSION_STRING_TRIPLE(major, minor, patch) \
    SKL_ABIX_STRINGIFY(major) "." SKL_ABIX_STRINGIFY(minor) "." SKL_ABIX_STRINGIFY(patch)

// Project version. Bump the triple and re-run the build; the CMake project
// version, `ABIX_VERSION` and `SKL_ABIX_PROJECT_VERSION_STRING` follow
// automatically.
// The digits carry no `U` suffix: the stringification below turns them into the
// version string verbatim.
#define SKL_ABIX_VERSION_MAJOR 0
#define SKL_ABIX_VERSION_MINOR 7
#define SKL_ABIX_VERSION_PATCH 0

#define SKL_ABIX_PROJECT_VERSION \
    SKL_ABIX_VERSION_NUMBER(SKL_ABIX_VERSION_MAJOR, SKL_ABIX_VERSION_MINOR, SKL_ABIX_VERSION_PATCH)

#define SKL_ABIX_PROJECT_VERSION_STRING        \
    SKL_ABIX_STRINGIFY(SKL_ABIX_VERSION_MAJOR) \
    "." SKL_ABIX_STRINGIFY(SKL_ABIX_VERSION_MINOR) "." SKL_ABIX_STRINGIFY(SKL_ABIX_VERSION_PATCH)

// `.abix` container format generation. Restarted at 0.4.0; the previous
// `u16` counter is no longer read or written. Bump the patch when the container
// layout changes without breaking the project version contract.
#define SKL_ABIX_FORMAT_VERSION_MAJOR 0
#define SKL_ABIX_FORMAT_VERSION_MINOR 4
#define SKL_ABIX_FORMAT_VERSION_PATCH 0

#define SKL_ABIX_FORMAT_VERSION \
    SKL_ABIX_VERSION_NUMBER(SKL_ABIX_FORMAT_VERSION_MAJOR, SKL_ABIX_FORMAT_VERSION_MINOR, SKL_ABIX_FORMAT_VERSION_PATCH)

#define SKL_ABIX_FORMAT_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(    \
        SKL_ABIX_FORMAT_VERSION_MAJOR, SKL_ABIX_FORMAT_VERSION_MINOR, SKL_ABIX_FORMAT_VERSION_PATCH)

#endif   // SKL_ABIX_UTIL_VERSION_H
