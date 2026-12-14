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

// Offline reader for the optional PLUGIN_POLICY section of an `.abix`
// artifact. This is the ABIX side of the V7-15 lockstep with AMC: AMC writes
// the section, ABIX validates the container and exposes loader /
// metadata_transport / image_layout without parsing the rest of the artifact.
//
// The section is optional: a leaf artifact without it is valid and yields
// `present == false`. Unknown required sections, malformed directories,
// unknown policy versions/enums and out-of-range strings fail closed.

module;
#include "SKL/ABIX/Macros.h"
#include <cstdio>

export module skl.abix.plugin:artifact;
import std.compat;
import skl.abix.loader;
import :manifest;

export namespace skl::abix::plugin {

enum class PluginTier : uint32_t {
    NONE = 0,
    T3 = 3,
    T4 = 4,
};

enum class MetadataTransport : uint32_t {
    EMBEDDED = 0,
    ENCRYPTED = 1,
    SIDECAR = 2,
};

enum class ImageLayout : uint32_t {
    STANDARD = 0,
    VIRTUALIZED = 1,
};

struct PluginPolicy {
    bool present = false;
    PluginTier tier = PluginTier::NONE;
    MetadataTransport metadata_transport = MetadataTransport::EMBEDDED;
    ImageLayout image_layout = ImageLayout::STANDARD;
    std::string host;
    std::string loader;
    bool has_host_build_id = false;
    PluginHash host_build_id{};
    uint32_t requirement_count = 0;
    uint32_t capability_count = 0;
};

namespace detail {

inline constexpr uint32_t kAbixHeaderSize = 24;
inline constexpr uint32_t kAbixDirectoryEntrySize = 24;
inline constexpr uint32_t kPluginPolicySection = 36;
inline constexpr uint32_t kStringsSection = 1;
inline constexpr uint32_t kPluginPolicyEntrySize = 60;
inline constexpr uint32_t kPluginPolicyEncodingVersion = 1;
inline constexpr uint32_t kPluginPolicyHasBuildId = 1U << 0;
inline constexpr uint32_t kKnownSectionMax = 38;
inline constexpr uint32_t kSectionRequired = 1U << 0;

struct DirectoryEntry {
    uint32_t id = 0;
    uint32_t offset = 0;
    uint32_t byte_length = 0;
    uint32_t count = 0;
    uint32_t entry_size = 0;
    uint32_t flags = 0;
};

inline bool in_bounds(size_t size, uint64_t offset, uint64_t length) noexcept {
    return offset <= size && length <= size - offset;
}

inline uint16_t get_u16(const uint8_t *bytes, size_t offset) noexcept {
    return static_cast<uint16_t>(bytes[offset] | (static_cast<uint16_t>(bytes[offset + 1]) << 8));
}

inline uint32_t get_u32(const uint8_t *bytes, size_t offset) noexcept {
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<uint32_t>(bytes[offset + i]) << (i * 8);
    return value;
}

inline uint64_t get_u64(const uint8_t *bytes, size_t offset) noexcept {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i)
        value |= static_cast<uint64_t>(bytes[offset + i]) << (i * 8);
    return value;
}

inline bool table_size_matches(const DirectoryEntry &entry) noexcept {
    if (entry.entry_size == 0) return true;
    const uint64_t expected = static_cast<uint64_t>(entry.count) * entry.entry_size;
    return expected <= 0XFFFFFFFFULL && entry.byte_length == expected;
}

}   // namespace detail

// Parse the optional PLUGIN_POLICY section from an `.abix` image already in
// memory. The container header and every directory entry are bounds-checked;
// a malformed container fails with INVALID_MANIFEST instead of being treated
// as a leaf artifact.
[[nodiscard]] inline PluginError read_plugin_policy(const uint8_t *bytes, size_t size, PluginPolicy &out) {
    out = {};
    using namespace detail;
    if (bytes == nullptr || size < kAbixHeaderSize || memcmp(bytes, "ABIX", 4) != 0)
        return PluginError::INVALID_MANIFEST;
    const uint32_t version = get_u32(bytes, 4);
    const uint16_t hash_algorithm = get_u16(bytes, 8);
    const uint32_t section_count = get_u32(bytes, 16);
    const uint32_t directory_offset = get_u32(bytes, 20);
    if (version != SKL_ABIX_FORMAT_VERSION || hash_algorithm != 0) return PluginError::INVALID_MANIFEST;
    if (section_count == 0
        || section_count > 64
        || !in_bounds(size, directory_offset, static_cast<uint64_t>(section_count) * kAbixDirectoryEntrySize)) {
        return PluginError::INVALID_MANIFEST;
    }

    DirectoryEntry entries[64]{};
    for (uint32_t i = 0; i < section_count; ++i) {
        const size_t base = static_cast<size_t>(directory_offset) + static_cast<size_t>(i) * kAbixDirectoryEntrySize;
        DirectoryEntry &entry = entries[i];
        entry.id = get_u32(bytes, base);
        entry.offset = get_u32(bytes, base + 4);
        entry.byte_length = get_u32(bytes, base + 8);
        entry.count = get_u32(bytes, base + 12);
        entry.entry_size = get_u32(bytes, base + 16);
        entry.flags = get_u32(bytes, base + 20);
        if (entry.id == 0 || !in_bounds(size, entry.offset, entry.byte_length) || !table_size_matches(entry))
            return PluginError::INVALID_MANIFEST;
        for (uint32_t previous = 0; previous < i; ++previous) {
            if (entries[previous].id == entry.id) return PluginError::INVALID_MANIFEST;
        }
        if (entry.id > kKnownSectionMax && (entry.flags & kSectionRequired) != 0) return PluginError::INVALID_MANIFEST;
    }

    const DirectoryEntry *policy = nullptr;
    const DirectoryEntry *strings = nullptr;
    for (uint32_t i = 0; i < section_count; ++i) {
        if (entries[i].id == kPluginPolicySection) policy = &entries[i];
        if (entries[i].id == kStringsSection) strings = &entries[i];
    }
    if (policy == nullptr) return PluginError::OK;

    if (policy->count != 1
        || policy->entry_size != kPluginPolicyEntrySize
        || policy->byte_length != kPluginPolicyEntrySize
        || strings == nullptr
        || strings->byte_length < 8) {
        return PluginError::INVALID_MANIFEST;
    }

    const size_t string_count = get_u32(bytes, strings->offset);
    const size_t string_byte_count = get_u32(bytes, strings->offset + 4);
    if (string_count != strings->count
        || string_byte_count != strings->byte_length - 8
        || !in_bounds(size, static_cast<uint64_t>(strings->offset) + 8, string_byte_count)) {
        return PluginError::INVALID_MANIFEST;
    }
    const auto read_string = [&](uint32_t offset, uint32_t length, std::string &value) -> bool {
        if (offset > string_byte_count || length > string_byte_count - offset) return false;
        const size_t start = static_cast<size_t>(strings->offset) + 8 + offset;
        if (!in_bounds(size, start, length)) return false;
        value.assign(reinterpret_cast<const char *>(bytes + start), length);
        return true;
    };

    const size_t p = policy->offset;
    const uint32_t encoding = get_u32(bytes, p);
    const uint32_t tier = get_u32(bytes, p + 4);
    const uint32_t transport = get_u32(bytes, p + 8);
    const uint32_t layout = get_u32(bytes, p + 12);
    const uint32_t flags = get_u32(bytes, p + 16);
    const uint32_t host_offset = get_u32(bytes, p + 20);
    const uint32_t host_length = get_u32(bytes, p + 24);
    const uint32_t loader_offset = get_u32(bytes, p + 28);
    const uint32_t loader_length = get_u32(bytes, p + 32);
    const uint32_t requirement_count = get_u32(bytes, p + 36);
    const uint32_t capability_count = get_u32(bytes, p + 40);
    const uint64_t build_id_lo = get_u64(bytes, p + 44);
    const uint64_t build_id_hi = get_u64(bytes, p + 52);

    if (encoding != kPluginPolicyEncodingVersion
        || (tier != 3 && tier != 4)
        || transport > 2
        || layout > 1
        || (flags & ~kPluginPolicyHasBuildId) != 0
        || requirement_count > max_dependencies
        || capability_count > max_capabilities) {
        return PluginError::INVALID_MANIFEST;
    }
    const bool has_build_id = (flags & kPluginPolicyHasBuildId) != 0;
    if ((tier == 4 && !has_build_id)
        || !read_string(host_offset, host_length, out.host)
        || !read_string(loader_offset, loader_length, out.loader)
        || out.host.empty()) {
        return PluginError::INVALID_MANIFEST;
    }

    out.present = true;
    out.tier = static_cast<PluginTier>(tier);
    out.metadata_transport = static_cast<MetadataTransport>(transport);
    out.image_layout = static_cast<ImageLayout>(layout);
    out.has_host_build_id = has_build_id;
    out.host_build_id = PluginHash{build_id_lo, build_id_hi};
    out.requirement_count = requirement_count;
    out.capability_count = capability_count;
    return PluginError::OK;
}

[[nodiscard]] inline PluginError read_plugin_policy_file(const char *path, PluginPolicy &out) {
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

// Offline fallback: the `[plugin]` block of the `.abix.meta` text mirror. The
// parser is deliberately narrow (quoted strings, the six known keys) and fails
// closed on unknown keys or malformed values, just like the binary section.
[[nodiscard]] inline PluginError read_plugin_policy_text(const char *text, size_t size, PluginPolicy &out) {
    out = {};
    if (text == nullptr) return PluginError::INVALID_MANIFEST;
    const std::string_view source(text, size);
    const auto trim = [](std::string_view value) {
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t' || value.front() == '\r'))
            value.remove_prefix(1);
        while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r'))
            value.remove_suffix(1);
        return value;
    };
    const auto parse_hex = [](std::string_view value, uint64_t &result) -> bool {
        if (value.starts_with("0x") || value.starts_with("0X")) value.remove_prefix(2);
        if (value.size() != 16) return false;
        uint64_t parsed = 0;
        for (char c : value) {
            const unsigned digit = c >= '0' && c <= '9' ? static_cast<unsigned>(c - '0')
                                 : c >= 'a' && c <= 'f' ? static_cast<unsigned>(c - 'a' + 10)
                                 : c >= 'A' && c <= 'F' ? static_cast<unsigned>(c - 'A' + 10)
                                                        : 16U;
            if (digit >= 16U) return false;
            parsed = (parsed << 4) | digit;
        }
        result = parsed;
        return true;
    };

    bool in_plugin = false;
    bool seen_plugin = false;
    bool seen_tier = false;
    bool seen_host = false;
    size_t position = 0;
    while (position <= source.size()) {
        size_t end = source.find('\n', position);
        if (end == std::string_view::npos) end = source.size();
        std::string_view line = trim(source.substr(position, end - position));
        position = end + 1;
        if (line.empty() || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.size() < 3 || line.back() != ']') return PluginError::INVALID_MANIFEST;
            const std::string_view name = trim(line.substr(1, line.size() - 2));
            in_plugin = name == "plugin";
            if (in_plugin) seen_plugin = true;
            continue;
        }
        if (!in_plugin) continue;
        const size_t equals = line.find('=');
        if (equals == std::string_view::npos) return PluginError::INVALID_MANIFEST;
        const std::string_view key = trim(line.substr(0, equals));
        const std::string_view value = trim(line.substr(equals + 1));
        if (value.size() < 2 || value.front() != '"' || value.back() != '"') return PluginError::INVALID_MANIFEST;
        std::string decoded;
        for (size_t i = 1; i + 1 < value.size(); ++i) {
            char c = value[i];
            if (c == '\\' && i + 2 < value.size()) {
                const char escaped = value[++i];
                decoded.push_back(escaped);
            } else {
                decoded.push_back(c);
            }
        }
        const std::string_view plain = decoded;
        if (key == "tier") {
            if (plain == "t3")
                out.tier = PluginTier::T3;
            else if (plain == "t4")
                out.tier = PluginTier::T4;
            else
                return PluginError::INVALID_MANIFEST;
            seen_tier = true;
        } else if (key == "host") {
            out.host = std::string(plain);
            seen_host = true;
        } else if (key == "loader") {
            out.loader = std::string(plain);
        } else if (key == "metadata_transport") {
            if (plain == "embedded")
                out.metadata_transport = MetadataTransport::EMBEDDED;
            else if (plain == "encrypted")
                out.metadata_transport = MetadataTransport::ENCRYPTED;
            else if (plain == "sidecar")
                out.metadata_transport = MetadataTransport::SIDECAR;
            else
                return PluginError::INVALID_MANIFEST;
        } else if (key == "image_layout") {
            if (plain == "standard")
                out.image_layout = ImageLayout::STANDARD;
            else if (plain == "virtualized")
                out.image_layout = ImageLayout::VIRTUALIZED;
            else
                return PluginError::INVALID_MANIFEST;
        } else if (key == "host_build_id") {
            if (plain.size() != 32 && !(plain.size() == 34 && (plain.starts_with("0x") || plain.starts_with("0X"))))
                return PluginError::INVALID_MANIFEST;
            const std::string_view hex = plain.starts_with("0x") || plain.starts_with("0X") ? plain.substr(2) : plain;
            if (hex.size() != 32) return PluginError::INVALID_MANIFEST;
            uint64_t hi = 0;
            uint64_t lo = 0;
            if (!parse_hex(hex.substr(0, 16), hi) || !parse_hex(hex.substr(16, 16), lo))
                return PluginError::INVALID_MANIFEST;
            out.host_build_id = PluginHash{lo, hi};
            out.has_host_build_id = true;
        } else {
            return PluginError::INVALID_MANIFEST;
        }
    }
    if (!seen_plugin) return PluginError::OK;
    if (!seen_tier || !seen_host || out.host.empty()) return PluginError::INVALID_MANIFEST;
    if (out.tier == PluginTier::T4 && !out.has_host_build_id) return PluginError::INVALID_MANIFEST;
    out.present = true;
    return PluginError::OK;
}

[[nodiscard]] inline PluginError read_plugin_policy_meta_file(const char *path, PluginPolicy &out) {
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

// Maps the policy's loader string to the uint32_t id the host registers its
// backend under (`abix_loader_id_from_name` / `loader::id_from_name`).
[[nodiscard]] inline uint32_t policy_loader_id(const PluginPolicy &policy) noexcept {
    return skl::abix::loader::id_from_name(policy.loader.c_str());
}

}   // namespace skl::abix::plugin
