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

// The C ABI wrapper for the binary parser. The C++ module owns the parser; this
// translation unit owns only the C records so a C consumer links
// libbinary-capi without importing C++ symbols.

module;

#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Binary.h"

module skl.abix.binary.capi;

import std.compat;
import skl.abix.binary;
import skl.mics.utils;

// The C header keeps `abix_binary_image` opaque; this module-private record is
// the real handle behind it.
struct BinaryImageHandle {
    void *record = nullptr;
};

namespace {

using namespace skl::abix::binary;

thread_local char g_binary_error[256];
thread_local size_t g_binary_error_size = 0;

abix_binary_error error_record() { return abix_binary_error{g_binary_error, g_binary_error_size}; }

void set_error(const Text &text) {
    g_binary_error_size = text.size() < sizeof(g_binary_error) ? text.size() : sizeof(g_binary_error) - 1;
    if (g_binary_error_size != 0) memcpy(g_binary_error, text.data(), g_binary_error_size);
    g_binary_error[g_binary_error_size] = '\0';
}

void set_error(const char *text) {
    if (text == nullptr) {
        g_binary_error_size = 0;
        g_binary_error[0] = '\0';
        return;
    }
    const size_t length = strlen(text);
    g_binary_error_size = length < sizeof(g_binary_error) ? length : sizeof(g_binary_error) - 1;
    memcpy(g_binary_error, text, g_binary_error_size);
    g_binary_error[g_binary_error_size] = '\0';
}

struct BinaryImageRecord {
    const uint8_t *data = nullptr;
    size_t size = 0;
    ParseResult parsed;
    abix_binary_section *sections = nullptr;
    abix_binary_export *exports = nullptr;
    abix_binary_image_info info{};

    ~BinaryImageRecord() {
        free(sections);
        free(exports);
    }
};

abix_binary_target to_c_target(const Target &target) {
    abix_binary_target out{};
    out.format = static_cast<uint8_t>(target.format);
    out.os = static_cast<uint8_t>(target.os);
    out.endianness = static_cast<uint8_t>(target.endian);
    out.pointer_size = target.pointer_size;
    out.architecture = static_cast<uint16_t>(target.architecture);
    out.image_base = target.image_base;
    return out;
}

abix_binary_section to_c_section(const Section &section) {
    abix_binary_section out{};
    out.name = abix_binary_string{section.name.data(), section.name.size()};
    out.segment = abix_binary_string{section.segment.data(), section.segment.size()};
    out.file_offset = section.file_offset;
    out.file_size = section.file_size;
    out.address = section.address;
    out.size = section.size;
    out.alignment = section.alignment;
    out.type = section.type;
    out.flags = section.flags;
    return out;
}

abix_binary_export to_c_export(const Export &record) {
    abix_binary_export out{};
    out.name = abix_binary_string{record.name.data(), record.name.size()};
    out.address = record.address;
    out.ordinal = record.ordinal;
    return out;
}

bool materialize(BinaryImageRecord &record, Text &error) {
    const size_t section_count = record.parsed.sections.size();
    const size_t export_count = record.parsed.exports.size();
    if (section_count != 0) {
        record.sections = static_cast<abix_binary_section *>(calloc(section_count, sizeof(abix_binary_section)));
        if (record.sections == nullptr) {
            error = "out of memory while exporting binary sections";
            return false;
        }
    }
    if (export_count != 0) {
        record.exports = static_cast<abix_binary_export *>(calloc(export_count, sizeof(abix_binary_export)));
        if (record.exports == nullptr) {
            error = "out of memory while exporting binary exports";
            return false;
        }
    }
    for (size_t i = 0; i < section_count; ++i)
        record.sections[i] = to_c_section(record.parsed.sections[i]);
    for (size_t i = 0; i < export_count; ++i)
        record.exports[i] = to_c_export(record.parsed.exports[i]);

    record.info.target = to_c_target(record.parsed.target);
    record.info.section_count = static_cast<uint32_t>(section_count);
    record.info.export_count = static_cast<uint32_t>(export_count);
    record.info.sections = record.sections;
    record.info.exports = record.exports;
    return true;
}

}   // namespace

extern "C" {

ABIX_BINARY_API uint32_t abix_binary_abi_version(void) { return ABIX_BINARY_ABI_VERSION; }

ABIX_BINARY_API abix_binary_parse_result abix_binary_parse(const uint8_t *data, size_t size) {
    g_binary_error_size = 0;
    g_binary_error[0] = '\0';

    abix_binary_parse_result result{};
    Text error;
    ParseResult parsed;
    const bool ok = parse_binary(data, size, parsed, error);
    if (!ok) {
        if (error.empty())
            set_error("failed to parse binary");
        else
            set_error(error);
        result.error = error_record();
        return result;
    }

    auto *image = new (std::nothrow) BinaryImageHandle();
    auto *record = new (std::nothrow) BinaryImageRecord();
    if (image == nullptr || record == nullptr) {
        delete record;
        delete image;
        set_error("out of memory while creating the binary image");
        result.error = error_record();
        return result;
    }
    image->record = record;
    record->data = data;
    record->size = size;
    record->parsed = std::move(parsed);
    if (!materialize(*record, error)) {
        set_error(error);
        delete record;
        delete image;
        result.error = error_record();
        return result;
    }

    result.image = reinterpret_cast<abix_binary_image *>(image);
    result.error = abix_binary_error{nullptr, 0};
    return result;
}

ABIX_BINARY_API void abix_binary_free(abix_binary_image *image) {
    if (image == nullptr) return;
    auto *handle = reinterpret_cast<BinaryImageHandle *>(image);
    delete static_cast<BinaryImageRecord *>(handle->record);
    delete handle;
}

ABIX_BINARY_API const abix_binary_image_info *abix_binary_info(const abix_binary_image *image) {
    return image != nullptr
             ? &static_cast<const BinaryImageRecord *>(reinterpret_cast<const BinaryImageHandle *>(image)->record)->info
             : nullptr;
}

ABIX_BINARY_API int abix_binary_read_region(const abix_binary_image *image, const char *canonical, const uint8_t **data,
    size_t *size, abix_binary_error *out_error) {
    if (out_error != nullptr) *out_error = abix_binary_error{nullptr, 0};
    if (image == nullptr || canonical == nullptr || data == nullptr || size == nullptr) {
        Text error;
        error = "invalid binary region request";
        set_error(error);
        if (out_error != nullptr) *out_error = error_record();
        return 0;
    }

    const auto &record =
        *static_cast<const BinaryImageRecord *>(reinterpret_cast<const BinaryImageHandle *>(image)->record);
    const Target &target = record.parsed.target;
    const Text native =
        native_section_name(target.format, ::skl::mics::utils::string_view(canonical, strlen(canonical)));
    const Section *section = nullptr;
    for (const auto &candidate : record.parsed.sections) {
        if (candidate.name == native) {
            section = &candidate;
            break;
        }
    }

    Text error;
    if (section == nullptr) {
        error = detail::make_error(
            "section '", ::skl::mics::utils::string_view(canonical, strlen(canonical)), "' not found");
    } else if (section->file_size == 0 && section->size > 0) {
        error = detail::make_error(
            "section '", ::skl::mics::utils::string_view(canonical, strlen(canonical)), "' has no file content");
    } else if (!detail::in_bounds(section->file_offset, section->file_size, record.size)) {
        error = detail::make_error(
            "section '", ::skl::mics::utils::string_view(canonical, strlen(canonical)), "' is out of bounds");
    }
    if (!error.empty()) {
        set_error(error);
        if (out_error != nullptr) *out_error = error_record();
        return 0;
    }

    uint64_t offset = section->file_offset;
    uint64_t length = section->file_size;

    if (length > std::numeric_limits<std::size_t>::max()) {
        Text too_large = detail::make_error(
            "section '", ::skl::mics::utils::string_view(canonical, strlen(canonical)), "' is too large");
        set_error(too_large);
        if (out_error != nullptr) *out_error = error_record();
        return 0;
    }

    // The PE container wraps the Metadata Region in the ABIX private header.
    if (target.format == Format::PE && length >= 24) {
        const uint8_t *base = record.data + offset;
        if (base[0] == 'A' && base[1] == 'B' && base[2] == 'I' && base[3] == 'X') {
            const uint16_t version = detail::read_u16(base, 4);
            const uint16_t header_size = detail::read_u16(base, 6);
            const uint32_t region_offset = detail::read_u32(base, 12);
            const uint32_t region_size = detail::read_u32(base, 16);
            if (version == 1
                && header_size >= 24
                && region_offset >= header_size
                && static_cast<uint64_t>(region_offset) + region_size <= length) {
                offset += region_offset;
                length = region_size;
            }
        }
    }

    *data = record.data + offset;
    *size = static_cast<size_t>(length);
    return 1;
}

ABIX_BINARY_API int abix_binary_is_elf(const uint8_t *data, size_t size) {
    return skl::abix::binary::is_elf(data, size) ? 1 : 0;
}

ABIX_BINARY_API int abix_binary_is_macho(const uint8_t *data, size_t size) {
    return skl::abix::binary::is_macho(data, size) ? 1 : 0;
}

ABIX_BINARY_API int abix_binary_is_pe(const uint8_t *data, size_t size) {
    return skl::abix::binary::is_pe(data, size) ? 1 : 0;
}

}   // extern "C"
