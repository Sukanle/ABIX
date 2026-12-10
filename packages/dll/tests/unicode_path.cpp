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

import std.compat;

import skl.abix.dll;
import skl.abix.conf;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::DLL_SUFFIX;

using skl::abix::dll::Function;
using skl::abix::dll::Object;

// The public loader contract is UTF-8 on every platform. On Windows the path has
// to be converted before LoadLibraryW; LoadLibraryA would interpret these bytes
// in the process ANSI code page and fail in a non-ASCII install directory. This
// regression copies the fixture to such a directory instead of relying on the
// build tree path, so a revert to the `A` API fails here.

namespace fs = std::filesystem;

std::string u8_to_string(const char *text) { return text; }
#if defined(__cpp_char8_t)
std::string u8_to_string(const char8_t *text) { return std::string(reinterpret_cast<const char *>(text)); }
#endif

fs::path utf8_path(const std::string &text) { return fs::u8path(text); }

struct TempDirCleanup {
    fs::path path;
    ~TempDirCleanup() {
        std::error_code error;
        fs::remove_all(path, error);
    }
};

UTest case_869{"DLL-UTF8.loads a module from a non-ASCII path", tag{"[dll][unicode]"}, [] {
                   const fs::path source = utf8_path(dll_path("math_dll"));
                   expect(fatal(static_cast<bool>(fs::exists(source))));

                   std::error_code error;
                   const fs::path base = fs::temp_directory_path(error);
                   expect(fatal(static_cast<bool>(!(error))));

                   // U+6D4B U+8BD5 = 测试, U+63D2 U+4EF6 = 插件. Spelled with escapes so the
                   // source encoding does not matter to the compiler.
                   const fs::path directory = base / utf8_path(u8_to_string(u8"abix-\u6d4b\u8bd5-\u63d2\u4ef6"));
                   fs::remove_all(directory, error);
                   expect(fatal(static_cast<bool>(fs::create_directories(directory, error))));
                   expect(fatal(static_cast<bool>(!(error))));
                   TempDirCleanup cleanup{directory};

                   // U+4E2D U+6587 = 中文.
                   const fs::path target =
                       directory / utf8_path(u8_to_string(u8"\u4e2d\u6587") + std::string(DLL_SUFFIX));
                   fs::copy_file(source, target, fs::copy_options::overwrite_existing, error);
                   expect(fatal(static_cast<bool>(!(error))));
                   // A shared plugin depends on the ABIX shared libraries beside it.
                   for (const auto &entry : fs::directory_iterator(source.parent_path(), error)) {
                       if (!entry.is_regular_file() || entry.path().extension() != source.extension()) continue;
                       fs::copy_file(entry.path(), directory / entry.path().filename(),
                           fs::copy_options::overwrite_existing, error);
                       expect(fatal(static_cast<bool>(!(error))));
                   }

                   const auto utf8_native = target.u8string();
                   const std::string utf8(utf8_native.begin(), utf8_native.end());
                   expect(fatal(static_cast<bool>(!(utf8.empty()))));

                   Object lib;
                   (void)0 /* CAPTURE: utf8 */;
                   expect(fatal(static_cast<bool>(lib.load(utf8.c_str()))));
                   expect(fatal(static_cast<bool>(lib.is_loaded())));

                   Function<int(int, int)> add(lib, "add");
                   expect(fatal(static_cast<bool>(add.valid())));
                   expect(fatal(static_cast<bool>(*add.call(2, 3) == 5)));
               }};

UTest case_2177{"DLL-UTF8.rejects an invalid UTF-8 path without crashing", tag{"[dll][unicode][error]"}, [] {
                    Object lib;
                    // 0xC3 must be followed by a continuation byte; '(' is not one. The loader
                    // must fail closed instead of reinterpreting the bytes in the ANSI code page.
                    expect(static_cast<bool>(!(lib.load("\xC3\x28"))));
                    expect(static_cast<bool>(!(lib.is_loaded())));
                }};
