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

// File-backed PLUGIN_POLICY readers. The inline byte/text parsers live in the
// artifact interface; this implementation unit owns only the stdio boundary.

module;
#include <cstdio>

module skl.abix.plugin;
import std.compat;
import :artifact;

namespace skl::abix::plugin {

[[nodiscard]] PluginError read_plugin_policy_file(const char *path, PluginPolicy &out) {
    out = {};
    if (path == nullptr || path[0] == '\0') return PluginError::INVALID_MANIFEST;
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return PluginError::MANIFEST_MISSING;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
    const long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
    try {
        std::vector<uint8_t> bytes(static_cast<size_t>(length));
        const size_t read = bytes.empty() ? 0 : fread(bytes.data(), 1, bytes.size(), file);
        fclose(file);
        if (read != bytes.size()) return PluginError::PREPARE_FAILED;
        return read_plugin_policy(bytes.data(), bytes.size(), out);
    } catch (...) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
}

[[nodiscard]] PluginError read_plugin_policy_meta_file(const char *path, PluginPolicy &out) {
    out = {};
    if (path == nullptr || path[0] == '\0') return PluginError::INVALID_MANIFEST;
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return PluginError::MANIFEST_MISSING;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
    const long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
    try {
        std::string text(static_cast<size_t>(length), '\0');
        const size_t read = text.empty() ? 0 : fread(text.data(), 1, text.size(), file);
        fclose(file);
        if (read != text.size()) return PluginError::PREPARE_FAILED;
        return read_plugin_policy_text(text.data(), text.size(), out);
    } catch (...) {
        fclose(file);
        return PluginError::PREPARE_FAILED;
    }
}

}   // namespace skl::abix::plugin
