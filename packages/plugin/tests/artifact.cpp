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
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugin_tests_artifact;

import std.compat;
import skl.abix.loader;
import skl.abix.plugin;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::plugin::ImageLayout;
using skl::abix::plugin::MetadataTransport;
using skl::abix::plugin::PluginError;
using skl::abix::plugin::PluginPolicy;
using skl::abix::plugin::PluginTier;

namespace {

using Bytes = std::vector<uint8_t>;

void put16(Bytes &bytes, size_t offset, uint16_t value) {
    bytes[offset] = static_cast<uint8_t>(value & 0XFFU);
    bytes[offset + 1] = static_cast<uint8_t>((value >> 8) & 0XFFU);
}

void put32(Bytes &bytes, size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<uint8_t>((value >> (i * 8)) & 0XFFU);
}

void put64(Bytes &bytes, size_t offset, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<uint8_t>((value >> (i * 8)) & 0XFFU);
}

struct DirectoryEntry {
    uint32_t id;
    uint32_t offset;
    uint32_t byte_length;
    uint32_t count;
    uint32_t entry_size;
    uint32_t flags;
};

// Builds a minimal valid `.abix` with a STRINGS section and an optional
// PLUGIN_POLICY section. The policy fields are parameters so malformed cases
// can be produced by mutating the result.
Bytes make_artifact(bool with_policy) {
    const std::string host = "kernel.abix";
    const std::string loader = "vendor-aes";
    std::string strings;
    strings += host;
    strings.push_back('\0');
    const uint32_t loader_offset = static_cast<uint32_t>(strings.size());
    strings += loader;
    strings.push_back('\0');

    const size_t directory_offset = 24;
    const size_t section_count = with_policy ? 2 : 1;
    const size_t strings_offset = directory_offset + section_count * 24;
    const size_t strings_length = 8 + strings.size();
    const size_t policy_offset = strings_offset + strings_length;

    Bytes bytes(policy_offset + (with_policy ? 60 : 0), 0);
    bytes[0] = 'A';
    bytes[1] = 'B';
    bytes[2] = 'I';
    bytes[3] = 'X';
    put32(bytes, 4, SKL_ABIX_FORMAT_VERSION);
    put16(bytes, 8, 0);
    put16(bytes, 10, 0);
    put32(bytes, 12, 0);
    put32(bytes, 16, static_cast<uint32_t>(section_count));
    put32(bytes, 20, static_cast<uint32_t>(directory_offset));

    const auto write_entry = [&](size_t index, DirectoryEntry entry) {
        const size_t at = directory_offset + index * 24;
        put32(bytes, at, entry.id);
        put32(bytes, at + 4, entry.offset);
        put32(bytes, at + 8, entry.byte_length);
        put32(bytes, at + 12, entry.count);
        put32(bytes, at + 16, entry.entry_size);
        put32(bytes, at + 20, entry.flags);
    };
    write_entry(
        0, DirectoryEntry{1, static_cast<uint32_t>(strings_offset), static_cast<uint32_t>(strings_length), 2, 0, 0});
    put32(bytes, strings_offset, 2);
    put32(bytes, strings_offset + 4, static_cast<uint32_t>(strings.size()));
    memcpy(bytes.data() + strings_offset + 8, strings.data(), strings.size());

    if (with_policy) {
        write_entry(1, DirectoryEntry{36, static_cast<uint32_t>(policy_offset), 60, 1, 60, 0});
        const size_t p = policy_offset;
        put32(bytes, p, 1);        // encoding version
        put32(bytes, p + 4, 3);    // t3
        put32(bytes, p + 8, 1);    // encrypted
        put32(bytes, p + 12, 1);   // virtualized
        put32(bytes, p + 16, 1);   // has host_build_id
        put32(bytes, p + 20, 0);   // host offset
        put32(bytes, p + 24, static_cast<uint32_t>(host.size()));
        put32(bytes, p + 28, loader_offset);
        put32(bytes, p + 32, static_cast<uint32_t>(loader.size()));
        put32(bytes, p + 36, 0);   // requirement_count
        put32(bytes, p + 40, 0);   // capability_count
        put64(bytes, p + 44, 0X0807060504030201ULL);
        put64(bytes, p + 52, 0X100F0E0D0C0B0A09ULL);
    }
    return bytes;
}

size_t policy_offset(const Bytes &bytes) { return bytes.size() - 60; }

}   // namespace

UTest artifact_policy{
    "artifact reader parses PLUGIN_POLICY and maps the loader name", tag{"[plugin][artifact]"}, [] {
        const Bytes artifact = make_artifact(true);
        PluginPolicy policy;
        expect(static_cast<bool>(
            skl::abix::plugin::read_plugin_policy(artifact.data(), artifact.size(), policy) == PluginError::OK));
        expect(static_cast<bool>(policy.present));
        expect(static_cast<bool>(policy.tier == PluginTier::T3));
        expect(static_cast<bool>(policy.metadata_transport == MetadataTransport::ENCRYPTED));
        expect(static_cast<bool>(policy.image_layout == ImageLayout::VIRTUALIZED));
        expect(static_cast<bool>(policy.host == "kernel.abix"));
        expect(static_cast<bool>(policy.loader == "vendor-aes"));
        expect(static_cast<bool>(policy.has_host_build_id));
        expect(static_cast<bool>(policy.host_build_id.lo == 0X0807060504030201ULL));
        expect(static_cast<bool>(policy.host_build_id.hi == 0X100F0E0D0C0B0A09ULL));
        expect(static_cast<bool>(
            skl::abix::plugin::policy_loader_id(policy) == skl::abix::loader::id_from_name("vendor-aes")));
        expect(static_cast<bool>(skl::abix::loader::id_from_name("vendor-aes") != 0));
        expect(static_cast<bool>(skl::abix::loader::id_from_name("") == 0));
        expect(static_cast<bool>(skl::abix::loader::id_from_name("builtin") == 0));
    }};

UTest artifact_leaf{
    "an artifact without PLUGIN_POLICY is a legal leaf", tag{"[plugin][artifact]"}, [] {
        const Bytes artifact = make_artifact(false);
        PluginPolicy policy;
        expect(static_cast<bool>(
            skl::abix::plugin::read_plugin_policy(artifact.data(), artifact.size(), policy) == PluginError::OK));
        expect(static_cast<bool>(!policy.present));
    }};

UTest artifact_fail_closed{
    "malformed policy or container fails closed", tag{"[plugin][artifact]"}, [] {
        const Bytes good = make_artifact(true);
        const size_t p = policy_offset(good);
        PluginPolicy policy;

        auto expect_invalid = [&](const Bytes &bytes) {
            expect(static_cast<bool>(skl::abix::plugin::read_plugin_policy(bytes.data(), bytes.size(), policy)
                                     == PluginError::INVALID_MANIFEST));
        };

        Bytes bad_magic = good;
        bad_magic[0] = 'X';
        expect_invalid(bad_magic);

        Bytes bad_version = good;
        put32(bad_version, 4, SKL_ABIX_FORMAT_VERSION + 1);
        expect_invalid(bad_version);

        Bytes truncated = good;
        truncated.resize(good.size() - 1);
        expect_invalid(truncated);

        Bytes bad_encoding = good;
        put32(bad_encoding, p, 2);
        expect_invalid(bad_encoding);

        Bytes bad_tier = good;
        put32(bad_tier, p + 4, 5);
        expect_invalid(bad_tier);

        Bytes bad_transport = good;
        put32(bad_transport, p + 8, 3);
        expect_invalid(bad_transport);

        Bytes bad_layout = good;
        put32(bad_layout, p + 12, 2);
        expect_invalid(bad_layout);

        Bytes bad_flags = good;
        put32(bad_flags, p + 16, 2);
        expect_invalid(bad_flags);

        Bytes bad_host = good;
        put32(bad_host, p + 20, 0X00010000);
        expect_invalid(bad_host);

        Bytes unknown_required = good;
        put32(unknown_required, 24 + 20, 1);
        put32(unknown_required, 24, 99);
        expect_invalid(unknown_required);

        Bytes duplicate_section = good;
        put32(duplicate_section, 24 + 24, 1);
        expect_invalid(duplicate_section);

        // A t4 policy without host_build_id is rejected.
        Bytes t4_no_id = good;
        put32(t4_no_id, p + 4, 4);
        put32(t4_no_id, p + 16, 0);
        expect_invalid(t4_no_id);
    }};

UTest artifact_meta{
    "artifact meta text mirrors the plugin policy", tag{"[plugin][artifact]"}, [] {
        const std::string text =
            "[package]\n"
            "name = \"demo\"\n"
            "\n"
            "[plugin]\n"
            "tier = \"t4\"\n"
            "host = \"kernel.abix\"\n"
            "loader = \"vendor-aes\"\n"
            "metadata_transport = \"encrypted\"\n"
            "image_layout = \"virtualized\"\n"
            "host_build_id = \"0X100F0E0D0C0B0A090807060504030201\"\n";
        PluginPolicy policy;
        expect(static_cast<bool>(
            skl::abix::plugin::read_plugin_policy_text(text.data(), text.size(), policy) == PluginError::OK));
        expect(static_cast<bool>(policy.present));
        expect(static_cast<bool>(policy.tier == PluginTier::T4));
        expect(static_cast<bool>(policy.host == "kernel.abix"));
        expect(static_cast<bool>(policy.loader == "vendor-aes"));
        expect(static_cast<bool>(policy.metadata_transport == MetadataTransport::ENCRYPTED));
        expect(static_cast<bool>(policy.image_layout == ImageLayout::VIRTUALIZED));
        expect(static_cast<bool>(policy.host_build_id.lo == 0X0807060504030201ULL));
        expect(static_cast<bool>(policy.host_build_id.hi == 0X100F0E0D0C0B0A09ULL));

        const std::string leaf = "[package]\nname = \"leaf\"\n";
        expect(static_cast<bool>(
            skl::abix::plugin::read_plugin_policy_text(leaf.data(), leaf.size(), policy) == PluginError::OK));
        expect(static_cast<bool>(!policy.present));

        const std::string unknown = "[plugin]\ntier = \"t3\"\nhost = \"k\"\nunknown = \"x\"\n";
        expect(static_cast<bool>(skl::abix::plugin::read_plugin_policy_text(unknown.data(), unknown.size(), policy)
                                 == PluginError::INVALID_MANIFEST));
    }};
