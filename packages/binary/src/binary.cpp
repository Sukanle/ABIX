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

// abix-binary: the ELF / Mach-O / PE adapters and the C ABI wrapper.
//
// The C++ header keeps the model and the inline find helpers; this translation
// unit owns the container parsing and the plain C records a foreign compiler can
// consume.

module;
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Binary.h"

struct abix_binary_image {
    void *record;
};

module skl.abix.binary;
import std.compat;
import skl.mics.utils;

namespace skl::abix::binary {
namespace detail {

// ------------------------------------------------------------------ ELF

bool parse_elf(const uint8_t *data, size_t size, ParseResult &result, Text &error) {
    error.clear();
    if (!is_elf(data, size)) {
        error = "not an ELF file";
        return false;
    }
    if (size < 16) {
        error = "truncated ELF identification";
        return false;
    }
    if (data[4] != 2) {
        error = "unsupported ELF class (only ELF64 is supported)";
        return false;
    }
    if (data[5] != 1) {
        error = "unsupported ELF endianness (only little-endian is supported)";
        return false;
    }
    if (size < 0x40) {
        error = "truncated ELF header";
        return false;
    }

    constexpr size_t SECTION_HEADER_SIZE = 64;
    const uint64_t shoff = read_u64(data, 0x28);
    const uint16_t shentsize = read_u16(data, 0x3A);
    const uint16_t shnum = read_u16(data, 0x3C);
    const uint16_t shstrndx = read_u16(data, 0x3E);

    if (shentsize != SECTION_HEADER_SIZE) {
        error = "unexpected ELF64 section header size";
        return false;
    }
    if (shnum == 0) {
        error = "ELF has no section headers";
        return false;
    }
    if (!in_bounds(shoff, static_cast<uint64_t>(shentsize) * shnum, size)) {
        error = "ELF section header table is out of bounds";
        return false;
    }
    if (shstrndx >= shnum) {
        error = "ELF section name table index is out of range";
        return false;
    }

    const auto header_at = [&](uint16_t index) {
        return static_cast<size_t>(shoff) + static_cast<size_t>(index) * SECTION_HEADER_SIZE;
    };
    const size_t names_header = header_at(shstrndx);
    const uint64_t names_offset = read_u64(data, names_header + 24);
    const uint64_t names_size = read_u64(data, names_header + 32);
    if (!in_bounds(names_offset, names_size, size)) {
        error = "ELF section name table is out of bounds";
        return false;
    }

    const auto name_of = [&](uint32_t name_offset) {
        skl::mics::utils::vector_builder<char> builder;
        if (name_offset >= names_size) return Text::from_owned(std::move(builder).build());
        size_t cursor = static_cast<size_t>(names_offset) + name_offset;
        const size_t end = static_cast<size_t>(names_offset) + static_cast<size_t>(names_size);
        while (cursor < end && data[cursor] != 0)
            builder.push_back(static_cast<char>(data[cursor++]));
        return Text::from_owned(std::move(builder).build());
    };

    result.target.format = Format::ELF;
    result.target.endian = Endianness::LITTLE;
    result.target.pointer_size = 8;
    result.target.image_base = 0;
    result.target.os = data[7] == 9 ? OperatingSystem::FREEBSD : OperatingSystem::GNULINUX;
    switch (read_u16(data, 0x12)) {   // e_machine
        case 3:   result.target.architecture = Architecture::X86; break;
        case 62:  result.target.architecture = Architecture::X86_64; break;
        case 40:  result.target.architecture = Architecture::ARM32; break;
        case 183: result.target.architecture = Architecture::ARM64; break;
        case 243: result.target.architecture = Architecture::RISCV64; break;
        default:  result.target.architecture = Architecture::UNKNOWN; break;
    }

    constexpr uint32_t SECTION_NO_BITS = 8;   // SHT_NOBITS (.bss): no file content

    skl::mics::utils::vector_builder<Section> sections;
    if (!sections.reserve(shnum)) {
        error = "out of memory while parsing ELF sections";
        return false;
    }
    for (uint16_t i = 0; i < shnum; ++i) {
        const size_t header = header_at(i);
        Section section;
        section.type = read_u32(data, header + 4);
        section.flags = read_u64(data, header + 8);
        section.address = read_u64(data, header + 16);
        section.file_offset = read_u64(data, header + 24);
        section.size = read_u64(data, header + 32);
        section.file_size = section.type == SECTION_NO_BITS ? 0 : section.size;
        section.alignment = read_u64(data, header + 48);
        section.name = name_of(read_u32(data, header + 0));
        if (!sections.push_back(std::move(section))) {
            error = "out of memory while parsing ELF sections";
            return false;
        }
    }
    result.sections = std::move(sections).build();

    // Exported symbols come from .dynsym (GLOBAL/WEAK, defined), resolved through
    // the string table referenced by .dynsym's sh_link.
    size_t dynsym_index = result.sections.size();
    for (size_t i = 0; i < result.sections.size(); ++i) {
        if (result.sections[i].name == ".dynsym") {
            dynsym_index = i;
            break;
        }
    }
    skl::mics::utils::vector_builder<Export> exports;
    if (dynsym_index < result.sections.size()) {
        const size_t dynsym_header = header_at(static_cast<uint16_t>(dynsym_index));
        const uint32_t link = read_u32(data, dynsym_header + 40);   // sh_link
        const uint64_t entsize = read_u64(data, dynsym_header + 56);
        const uint64_t step = entsize != 0 ? entsize : 24;
        const Section &dynsym = result.sections[dynsym_index];
        if (link < shnum && in_bounds(dynsym.file_offset, dynsym.file_size, size)) {
            const size_t link_header = header_at(static_cast<uint16_t>(link));
            const uint64_t str_offset = read_u64(data, link_header + 24);
            const uint64_t str_size = read_u64(data, link_header + 32);
            if (in_bounds(str_offset, str_size, size)) {
                for (uint64_t off = 0; off + 24 <= dynsym.file_size; off += step) {
                    const size_t entry = static_cast<size_t>(dynsym.file_offset) + static_cast<size_t>(off);
                    const uint32_t st_name = read_u32(data, entry + 0);
                    const uint8_t st_info = data[entry + 4];
                    const uint16_t st_shndx = read_u16(data, entry + 6);
                    const uint64_t st_value = read_u64(data, entry + 8);
                    const uint8_t binding = static_cast<uint8_t>(st_info >> 4);
                    if (st_shndx == 0 || st_name == 0) continue;   // undefined / anonymous
                    if (binding != 1 && binding != 2) continue;    // GLOBAL / WEAK
                    skl::mics::utils::vector_builder<char> name_builder;
                    size_t cursor = static_cast<size_t>(str_offset) + st_name;
                    const size_t end = static_cast<size_t>(str_offset) + static_cast<size_t>(str_size);
                    while (cursor < end && data[cursor] != 0)
                        name_builder.push_back(static_cast<char>(data[cursor++]));
                    if (name_builder.empty()) continue;
                    Export record;
                    record.name = Text::from_owned(std::move(name_builder).build());
                    record.address = st_value;
                    record.ordinal = 0;
                    if (!exports.push_back(std::move(record))) {
                        error = "out of memory while parsing ELF exports";
                        return false;
                    }
                }
            }
        }
    }
    result.exports = std::move(exports).build();
    return true;
}

// ------------------------------------------------------------------ Mach-O

Text read_fixed_name(const uint8_t *data, size_t offset, size_t capacity) {
    skl::mics::utils::vector_builder<char> builder;
    for (size_t i = 0; i < capacity; ++i) {
        const char c = static_cast<char>(data[offset + i]);
        if (c == '\0') break;
        builder.push_back(c);
    }
    return Text::from_owned(std::move(builder).build());
}

bool parse_macho(const uint8_t *data, size_t size, ParseResult &result, Text &error) {
    error.clear();
    if (!is_macho(data, size)) {
        error = "not a Mach-O file";
        return false;
    }

    const uint32_t magic = read_u32(data, 0);
    const bool is64 = magic == 0XFEEDFACFU;

    constexpr size_t HEADER64_SIZE = 32ULL;
    constexpr size_t HEADER32_SIZE = 28ULL;
    constexpr size_t NCMDS_OFFSET = 16ULL;
    constexpr size_t SIZEOF_CMDS_OFFSET = 20ULL;
    constexpr uint32_t CPU_TYPE_X86 = 7U;
    constexpr uint32_t CPU_TYPE_X84_64 = 0X01000007U;
    constexpr uint32_t CPU_TYPE_ARM = 12U;
    constexpr uint32_t CPUT_TYPE_ARM64 = 0X0100000CU;
    constexpr uint32_t LC_SEGMENT = 0X1U;
    constexpr uint32_t LC_SEGMENT64 = 0X19U;
    constexpr uint32_t LC_SYMTAB = 0X2U;

    const size_t header_size = is64 ? HEADER64_SIZE : HEADER32_SIZE;
    if (size < header_size) {
        error = "truncated Mach-O header";
        return false;
    }

    const uint32_t command_count = read_u32(data, NCMDS_OFFSET);
    const uint32_t commands_size = read_u32(data, SIZEOF_CMDS_OFFSET);
    if (!in_bounds(header_size, commands_size, size)) {
        error = "Mach-O load commands are out of bounds";
        return false;
    }

    result.target.format = Format::MACHO;
    result.target.os = OperatingSystem::MACOS;
    result.target.endian = Endianness::LITTLE;
    result.target.pointer_size = is64 ? 8 : 4;
    result.target.image_base = 0;
    switch (read_u32(data, 4)) {   // cputype
        case CPU_TYPE_X86:    result.target.architecture = Architecture::X86; break;
        case CPU_TYPE_X84_64: result.target.architecture = Architecture::X86_64; break;
        case CPU_TYPE_ARM:    result.target.architecture = Architecture::ARM32; break;
        case CPUT_TYPE_ARM64: result.target.architecture = Architecture::ARM64; break;
        default:              result.target.architecture = Architecture::UNKNOWN; break;
    }

    // LC_SYMTAB location (file offsets), used for exports after the walk.
    uint32_t symtab_symoff = 0, symtab_nsyms = 0, symtab_stroff = 0, symtab_strsize = 0;
    bool has_symtab = false;

    const size_t commands_end = header_size + commands_size;
    size_t cursor = header_size;
    bool saw_text_base = false;
    skl::mics::utils::vector_builder<Section> sections;
    for (uint32_t command = 0; command < command_count; ++command) {
        if (cursor + 8 > commands_end) {
            error = "truncated Mach-O load command";
            return false;
        }
        const uint32_t cmd = read_u32(data, cursor);
        const uint32_t cmdsize = read_u32(data, cursor + 4);
        if (cmdsize < 8 || cursor + cmdsize > commands_end) {
            error = "malformed Mach-O load command";
            return false;
        }

        if (cmd == LC_SYMTAB && cmdsize >= 24) {
            symtab_symoff = read_u32(data, cursor + 8);
            symtab_nsyms = read_u32(data, cursor + 12);
            symtab_stroff = read_u32(data, cursor + 16);
            symtab_strsize = read_u32(data, cursor + 20);
            has_symtab = true;
        }

        const bool segment64 = is64 && cmd == LC_SEGMENT64;
        const bool segment32 = !is64 && cmd == LC_SEGMENT;
        if (segment64 || segment32) {
            const size_t nsects_offset = segment64 ? 64 : 48;
            const size_t section_start = segment64 ? 72 : 56;
            const size_t section_size = segment64 ? 80 : 68;
            if (cmdsize < section_start) {
                error = "malformed Mach-O segment command";
                return false;
            }
            if (!saw_text_base) {
                result.target.image_base = segment64 ? read_u64(data, cursor + 24) : read_u32(data, cursor + 24);
                saw_text_base = true;
            }
            const uint32_t section_count = read_u32(data, cursor + nsects_offset);
            if (section_start + static_cast<size_t>(section_count) * section_size > cmdsize) {
                error = "Mach-O segment section count exceeds command size";
                return false;
            }
            for (uint32_t s = 0; s < section_count; ++s) {
                const size_t header = cursor + section_start + static_cast<size_t>(s) * section_size;
                Section section;
                section.name = read_fixed_name(data, header, 16);
                section.segment = read_fixed_name(data, header + 16, 16);
                if (segment64) {
                    section.address = read_u64(data, header + 32);
                    section.size = read_u64(data, header + 40);
                    section.file_offset = read_u32(data, header + 48);
                    section.alignment = read_u32(data, header + 52);
                    section.flags = read_u32(data, header + 64);
                } else {
                    section.address = read_u32(data, header + 32);
                    section.size = read_u32(data, header + 36);
                    section.file_offset = read_u32(data, header + 40);
                    section.alignment = read_u32(data, header + 44);
                    section.flags = read_u32(data, header + 56);
                }
                // A zero file offset denotes a zero-fill section (no file content).
                section.file_size = (section.file_offset == 0 && section.size > 0) ? 0 : section.size;
                if (!sections.push_back(std::move(section))) {
                    error = "out of memory while parsing Mach-O sections";
                    return false;
                }
            }
        }
        cursor += cmdsize;
    }
    result.sections = std::move(sections).build();

    // Exported symbols: external, defined-in-a-section entries of LC_SYMTAB.
    constexpr uint8_t NEXT = 0x01;
    constexpr uint8_t NTYPE = 0x0e;
    constexpr uint8_t NSECT = 0x0e;
    skl::mics::utils::vector_builder<Export> exports;
    if (has_symtab
        && in_bounds(symtab_symoff, static_cast<uint64_t>(symtab_nsyms) * (is64 ? 16 : 12), size)
        && in_bounds(symtab_stroff, symtab_strsize, size)) {
        const size_t entry_size = is64 ? 16 : 12;
        for (uint32_t i = 0; i < symtab_nsyms; ++i) {
            const size_t entry = static_cast<size_t>(symtab_symoff) + static_cast<size_t>(i) * entry_size;
            const uint32_t n_strx = read_u32(data, entry + 0);
            const uint8_t n_type = data[entry + 4];
            const uint64_t n_value = is64 ? read_u64(data, entry + 8) : read_u32(data, entry + 8);
            if ((n_type & NEXT) == 0 || (n_type & NTYPE) != NSECT) continue;
            if (n_strx == 0) continue;
            skl::mics::utils::vector_builder<char> name_builder;
            size_t cursor2 = static_cast<size_t>(symtab_stroff) + n_strx;
            const size_t end = static_cast<size_t>(symtab_stroff) + static_cast<size_t>(symtab_strsize);
            while (cursor2 < end && data[cursor2] != 0)
                name_builder.push_back(static_cast<char>(data[cursor2++]));
            if (name_builder.empty()) continue;
            Export record;
            record.name = Text::from_owned(std::move(name_builder).build());
            record.address = n_value;
            record.ordinal = 0;
            if (!exports.push_back(std::move(record))) {
                error = "out of memory while parsing Mach-O exports";
                return false;
            }
        }
    }
    result.exports = std::move(exports).build();
    return true;
}

// ------------------------------------------------------------------ PE

Text read_pe_name(const uint8_t *data, size_t offset) {
    skl::mics::utils::vector_builder<char> builder;
    for (size_t i = 0; i < 8; ++i) {
        const char c = static_cast<char>(data[offset + i]);
        if (c == '\0') break;
        builder.push_back(c);
    }
    return Text::from_owned(std::move(builder).build());
}

bool parse_pe(const uint8_t *data, size_t size, ParseResult &result, Text &error) {
    error.clear();
    if (!is_pe(data, size)) {
        error = "not a PE image";
        return false;
    }

    constexpr size_t FILE_HEADER_SIZE = 20;
    constexpr size_t SECTION_HEADER_SIZE = 40;

    const uint32_t nt = read_u32(data, 0x3C);
    const size_t coff = static_cast<size_t>(nt) + 4;
    if (!in_bounds(coff, FILE_HEADER_SIZE, size)) {
        error = "truncated PE header";
        return false;
    }
    const uint16_t machine = read_u16(data, coff + 0);
    const uint16_t section_count = read_u16(data, coff + 2);
    const uint16_t optional_size = read_u16(data, coff + 16);
    const size_t optional = coff + FILE_HEADER_SIZE;
    if (!in_bounds(optional, optional_size, size)) {
        error = "PE optional header is out of bounds";
        return false;
    }
    if (optional_size < 2) {
        error = "truncated PE optional header";
        return false;
    }

    const uint16_t optional_magic = read_u16(data, optional);
    const bool pe32plus = optional_magic == 0x20B;
    if (!pe32plus && optional_magic != 0x10B) {
        error = "unsupported PE optional header magic";
        return false;
    }

    uint64_t image_base = 0;
    size_t data_directory = 0;
    if (pe32plus) {
        if (optional_size < 112 + 8) {
            error = "PE32+ optional header is too small";
            return false;
        }
        image_base = read_u64(data, optional + 24);
        data_directory = optional + 112;
    } else {
        if (optional_size < 96 + 8) {
            error = "PE32 optional header is too small";
            return false;
        }
        image_base = read_u32(data, optional + 28);
        data_directory = optional + 96;
    }

    result.target.format = Format::PE;
    result.target.os = OperatingSystem::WINDOWS;
    result.target.endian = Endianness::LITTLE;
    result.target.pointer_size = pe32plus ? 8 : 4;
    result.target.image_base = image_base;
    switch (machine) {
        case 0x014c: result.target.architecture = Architecture::X86; break;
        case 0x8664: result.target.architecture = Architecture::X86_64; break;
        case 0x01c0:
        case 0x01c4: result.target.architecture = Architecture::ARM32; break;
        case 0xaa64: result.target.architecture = Architecture::ARM64; break;
        default:     result.target.architecture = Architecture::UNKNOWN; break;
    }

    const size_t section_table = optional + optional_size;
    if (!in_bounds(section_table, static_cast<uint64_t>(section_count) * SECTION_HEADER_SIZE, size)) {
        error = "PE section table is out of bounds";
        return false;
    }

    struct SectionRange {
        uint32_t rva;
        uint32_t virtual_size;
        uint32_t raw_size;
        uint32_t raw_offset;
    };
    skl::mics::utils::vector_builder<SectionRange> ranges;
    skl::mics::utils::vector_builder<Section> sections;
    if (!ranges.reserve(section_count) || !sections.reserve(section_count)) {
        error = "out of memory while parsing PE sections";
        return false;
    }

    for (uint16_t i = 0; i < section_count; ++i) {
        const size_t header = section_table + static_cast<size_t>(i) * SECTION_HEADER_SIZE;
        const uint32_t virtual_size = read_u32(data, header + 8);
        const uint32_t virtual_address = read_u32(data, header + 12);
        const uint32_t raw_size = read_u32(data, header + 16);
        const uint32_t raw_offset = read_u32(data, header + 20);

        Section section;
        section.name = read_pe_name(data, header);
        section.address = image_base + virtual_address;
        section.size = virtual_size;
        section.file_offset = raw_offset;
        section.file_size = raw_size;
        section.flags = read_u32(data, header + 36);
        if (!sections.push_back(std::move(section))
            || !ranges.push_back(SectionRange{virtual_address, virtual_size, raw_size, raw_offset})) {
            error = "out of memory while parsing PE sections";
            return false;
        }
    }
    result.sections = std::move(sections).build();
    const skl::mics::utils::vector<SectionRange> range_view = std::move(ranges).build();

    const auto rva_to_offset = [&](uint32_t rva, size_t &offset) -> bool {
        for (const auto &range : range_view) {
            const uint32_t span = range.virtual_size > range.raw_size ? range.virtual_size : range.raw_size;
            if (rva < range.rva || rva >= range.rva + span) continue;
            const uint32_t delta = rva - range.rva;
            if (delta >= range.raw_size) return false;
            offset = static_cast<size_t>(range.raw_offset) + delta;
            return in_bounds(offset, 1, size);
        }
        return false;
    };

    // Export directory is data directory entry 0.
    const uint32_t export_rva = read_u32(data, data_directory + 0);
    const uint32_t export_size = read_u32(data, data_directory + 4);
    size_t export_offset = 0;
    skl::mics::utils::vector_builder<Export> exports;
    if (export_rva != 0
        && export_size >= 40
        && rva_to_offset(export_rva, export_offset)
        && in_bounds(export_offset, 40, size)) {
        const uint32_t ordinal_base = read_u32(data, export_offset + 16);
        const uint32_t name_count = read_u32(data, export_offset + 24);
        const uint32_t functions_rva = read_u32(data, export_offset + 28);
        const uint32_t names_rva = read_u32(data, export_offset + 32);
        const uint32_t ordinals_rva = read_u32(data, export_offset + 36);
        size_t names_offset = 0, functions_offset = 0, ordinals_offset = 0;
        if (name_count != 0
            && rva_to_offset(names_rva, names_offset)
            && rva_to_offset(functions_rva, functions_offset)
            && rva_to_offset(ordinals_rva, ordinals_offset)) {
            for (uint32_t i = 0; i < name_count; ++i) {
                if (!in_bounds(names_offset + static_cast<size_t>(i) * 4, 4, size)) break;
                if (!in_bounds(ordinals_offset + static_cast<size_t>(i) * 2, 2, size)) break;
                size_t name_offset = 0;
                if (!rva_to_offset(read_u32(data, names_offset + static_cast<size_t>(i) * 4), name_offset)) break;
                const uint16_t ordinal = read_u16(data, ordinals_offset + static_cast<size_t>(i) * 2);
                if (!in_bounds(functions_offset + static_cast<size_t>(ordinal) * 4, 4, size)) break;
                const uint32_t function_rva = read_u32(data, functions_offset + static_cast<size_t>(ordinal) * 4);
                skl::mics::utils::vector_builder<char> name_builder;
                size_t cursor = name_offset;
                while (cursor < size && data[cursor] != 0)
                    name_builder.push_back(static_cast<char>(data[cursor++]));
                if (name_builder.empty()) continue;
                Export record;
                record.name = Text::from_owned(std::move(name_builder).build());
                record.address = image_base + function_rva;
                record.ordinal = ordinal_base + ordinal;
                if (!exports.push_back(std::move(record))) {
                    error = "out of memory while parsing PE exports";
                    return false;
                }
            }
        }
    }
    result.exports = std::move(exports).build();
    return true;
}

}   // namespace detail
}   // namespace skl::abix::binary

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
    bool ok = false;
    switch (detect_format(data, size)) {
        case Format::ELF:     ok = detail::parse_elf(data, size, parsed, error); break;
        case Format::MACHO:   ok = detail::parse_macho(data, size, parsed, error); break;
        case Format::PE:      ok = detail::parse_pe(data, size, parsed, error); break;
        case Format::UNKNOWN: error = "not a supported binary (expected ELF, Mach-O or PE)"; break;
    }
    if (!ok) {
        if (error.empty())
            set_error("failed to parse binary");
        else
            set_error(error);
        result.error = error_record();
        return result;
    }

    auto *image = new (std::nothrow) abix_binary_image();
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

    result.image = image;
    result.error = abix_binary_error{nullptr, 0};
    return result;
}

ABIX_BINARY_API void abix_binary_free(abix_binary_image *image) {
    if (image == nullptr) return;
    delete static_cast<BinaryImageRecord *>(image->record);
    delete image;
}

ABIX_BINARY_API const abix_binary_image_info *abix_binary_info(const abix_binary_image *image) {
    return image != nullptr ? &static_cast<const BinaryImageRecord *>(image->record)->info : nullptr;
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

    const auto &record = *static_cast<const BinaryImageRecord *>(image->record);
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
