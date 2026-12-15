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

#if defined(_WIN32)
#  include <windows.h>
#  undef ERROR
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#  include <unistd.h>
#else
#  include <unistd.h>
#endif

module abix.test.support;

import std.compat;

namespace abix::test {

namespace detail {

std::string plugin_suffix() {
#if defined(_WIN32)
    return ".dll";
#elif defined(__APPLE__)
    return ".dylib";
#else
    return ".so";
#endif
}

std::string executable_path() {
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
    std::size_t size = 256;
    for (;;) {
        std::vector<char> buffer(size);
        const ssize_t length = readlink("/proc/self/exe", buffer.data(), size);
        if (length < 0) return {};
        if (static_cast<std::size_t>(length) < size)
            return std::string(buffer.data(), static_cast<std::size_t>(length));
        size *= 2;
    }
#endif
}

}   // namespace detail

bool file_exists(std::string_view path) {
    const std::string text(path);
    std::FILE *file = std::fopen(text.c_str(), "rb");
    if (file == nullptr) return false;
    std::fclose(file);
    return true;
}

const char *hot_name(int index) {
    static char buffer[16];
    const auto out = std::format_to_n(buffer, sizeof(buffer) - 1, "h_{:02d}", index);
    *out.out = '\0';
    return buffer;
}

const char *cold_name(int index) {
    static char buffer[16];
    const auto out = std::format_to_n(buffer, sizeof(buffer) - 1, "e_{:04d}", index);
    *out.out = '\0';
    return buffer;
}

double ns() {
    using namespace std::chrono;
    return duration<double, std::nano>(steady_clock::now().time_since_epoch()).count();
}

// Locates a plugin built as an mcpp shared target. Tests run from
// target/<triple>/<hash>/bin/<package>/..., while plugins land in
// target/<triple>/<hash>/bin/lib<name>.so (or a per-target directory).
std::string dll_path(std::string_view name) {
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

}   // namespace abix::test
