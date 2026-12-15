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
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>
#if defined(_WIN32)
#  include <windows.h>
#  undef ERROR
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#  include <unistd.h>
#else
#  include <unistd.h>
#endif

export module abix.test.support;

import std.compat;
import skl.mics.utils;

// Plugin types are declared by their fixture modules. The test support only
// forward-declares them so the type tags below can be formed in any consumer.
export struct Resource;
export struct Config;
export struct Socket;
export struct CalcState;
export struct CalcConfig;
export struct SharedCounter;
export struct Player;

#define ABIX_TEST_TYPE_TAG(T, tag)                                                         \
    template<>                                                                             \
    struct skl::mics::utils::type_tag<T> {                                                 \
        static constexpr bool defined = true;                                              \
        static constexpr skl::mics::utils::hash64_t value = skl::mics::utils::cstr64(tag); \
    }

ABIX_TEST_TYPE_TAG(Resource, "dlltest::Resource");
ABIX_TEST_TYPE_TAG(Config, "dlltest::Config");
ABIX_TEST_TYPE_TAG(Socket, "dlltest::Socket");
ABIX_TEST_TYPE_TAG(CalcState, "math_dll::CalcState");
ABIX_TEST_TYPE_TAG(CalcConfig, "math_dll::CalcConfig");
ABIX_TEST_TYPE_TAG(SharedCounter, "math_dll::SharedCounter");
ABIX_TEST_TYPE_TAG(Player, "closed::Player");

#undef ABIX_TEST_TYPE_TAG

export namespace abix::test {

// A public projection of the closed_dll Player layout. The v1 and v2 fixtures
// must agree on these offsets; the tests compare them at runtime.
struct PlayerPublic {
    char reserved[16];
    int health;
    float x;
    float y;
};

static_assert(offsetof(PlayerPublic, health) == 16, "PlayerPublic::health offset must be 16");
static_assert(offsetof(PlayerPublic, x) == 20, "PlayerPublic::x offset must be 20");
static_assert(offsetof(PlayerPublic, y) == 24, "PlayerPublic::y offset must be 24");

namespace detail {
inline std::string plugin_suffix() {
#if defined(_WIN32)
    return ".dll";
#elif defined(__APPLE__)
    return ".dylib";
#else
    return ".so";
#endif
}

inline std::string executable_path() {
#if defined(_WIN32)
    std::vector<char> buffer(1'024);
    DWORD length = GetModuleFileNameA(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    return length == 0 ? std::string{} : std::string(buffer.data(), length);
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size);
    _NSGetExecutablePath(buffer.data(), &size);
    return std::string(buffer.data());
#else
    size_t size = 256;
    for (;;) {
        std::vector<char> buffer(size);
        const ssize_t length = readlink("/proc/self/exe", buffer.data(), size);
        if (length < 0) return {};
        if (static_cast<size_t>(length) < size) return std::string(buffer.data(), static_cast<size_t>(length));
        size *= 2;
    }
#endif
}
}   // namespace detail

inline bool file_exists(std::string_view path) {
    const std::string text(path);
    FILE *file = std::fopen(text.c_str(), "rb");
    if (file == nullptr) return false;
    std::fclose(file);
    return true;
}

inline const char *hot_name(int index) {
    static char buffer[16];
    const auto out = std::format_to_n(buffer, sizeof(buffer) - 1, "h_{:02d}", index);
    *out.out = '\0';
    return buffer;
}

inline const char *cold_name(int index) {
    static char buffer[16];
    const auto out = std::format_to_n(buffer, sizeof(buffer) - 1, "e_{:04d}", index);
    *out.out = '\0';
    return buffer;
}

inline double ns() {
    using namespace std::chrono;
    return duration<double, std::nano>(steady_clock::now().time_since_epoch()).count();
}

// Locates a plugin built as an mcpp shared target. Tests run from
// target/<triple>/<hash>/bin/<package>/..., while plugins land in
// target/<triple>/<hash>/bin/lib<name>.so (or a per-target directory).
inline std::string dll_path(std::string_view name) {
    const std::string suffix = detail::plugin_suffix();
    const std::filesystem::path executable = detail::executable_path();
    std::filesystem::path directory = executable.parent_path();
    for (int depth = 0; depth < 8 && !directory.empty(); ++depth) {
        const std::string lib_name = "lib" + std::string(name) + suffix;
        const std::string plain_name = std::string(name) + suffix;
        const std::filesystem::path candidates[] = {
            directory / lib_name,
            directory / ("libabix_test_plugin_" + std::string(name) + suffix),
            directory / plain_name,
            directory / "lib" / lib_name,
            directory / std::string(name) / lib_name,
            directory / "bin" / lib_name,
        };
        for (const auto &candidate : candidates) {
            std::error_code error;
            if (std::filesystem::exists(candidate, error)) return candidate.string();
        }
        directory = directory.parent_path();
    }
    return (executable.parent_path() / ("lib" + std::string(name) + suffix)).string();
}

// The object type is a template parameter so this header can stay free of the
// dll module and be used by any package's tests.
template<typename Object>
inline bool load_plugin(Object &lib, std::string_view name, std::string &reason) {
    const std::string path = dll_path(name);
    if (lib.load(path.c_str())) return true;
    reason = "cannot load plugin '" + path + "'";
    return false;
}

// A reader that stays inside the read side until released. Only the RCU tests
// use it, so it is defined in the RCU test source, not here.

}   // namespace abix::test
