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

#include "SKL/ABIX/CABI/Binary.h"

export module skl.abix.binary;
import std.compat;

// ABIX's capability interface over native binary containers.
//
// ABIX does not unify the ELF / Mach-O / PE *headers* into one struct. It
// unifies the *questions asked of a binary module*: what format is this, what
// target does it describe, where is a named region, which symbols does it
// export. Each format adapter (ELF.h / MachO.h / PE.h) translates its native
// structures into this shared model; nothing above `SKL/ABIX/Binary/` sees
// Elf64_Ehdr, mach_header_64 or IMAGE_NT_HEADERS.
//
// Deliberately small for the first version: format / target / sections /
// exports / region lookup. Segments, imports and relocations are future work.


import skl.mics.utils;

export namespace skl::abix::binary {

// Owned byte text used for section/export names and diagnostic messages. It
// replaces std::string so this optional header has no hosted-STL dependency;
// storage comes from MICS's alloc_policy (malloc/free by default) and the
// class is move-only, matching skl::mics::utils::vector.
class Text {
public:
    Text() noexcept = default;
    Text(Text &&) noexcept = default;
    Text &operator=(Text &&) noexcept = default;
    Text(const Text &) = delete;
    Text &operator=(const Text &) = delete;

    bool assign(const char *data, size_t size) noexcept {
        skl::mics::utils::vector_builder<char> builder;
        if (size != 0 && !builder.append(data, size)) return false;
        _chars = std::move(builder).build();
        return true;
    }

    bool assign(skl::mics::utils::string_view text) noexcept { return assign(text.data(), text.size()); }

    bool assign(const char *text) noexcept { return assign(text, text == nullptr ? size_t{0} : strlen(text)); }

    Text &operator=(const char *text) noexcept {
        assign(text);
        return *this;
    }

    const char *data() const noexcept { return _chars.data(); }
    size_t size() const noexcept { return _chars.size(); }
    bool empty() const noexcept { return _chars.empty(); }
    skl::mics::utils::string_view view() const noexcept { return skl::mics::utils::string_view(data(), size()); }

    bool equals(skl::mics::utils::string_view other) const noexcept {
        return size() == other.size() && (size() == 0 || memcmp(data(), other.data(), size()) == 0);
    }

    bool contains(skl::mics::utils::string_view needle) const noexcept {
        if (needle.empty()) return true;
        if (needle.size() > size()) return false;
        for (size_t i = 0; i + needle.size() <= size(); ++i) {
            if (memcmp(data() + i, needle.data(), needle.size()) == 0) return true;
        }
        return false;
    }

    void clear() noexcept { _chars = skl::mics::utils::vector<char>{skl::mics::utils::vector_empty}; }

    static Text from_owned(skl::mics::utils::vector<char> &&chars) noexcept {
        Text text;
        text._chars = std::move(chars);
        return text;
    }

private:
    skl::mics::utils::vector<char> _chars{skl::mics::utils::vector_empty};
};

inline bool operator==(const Text &text, skl::mics::utils::string_view other) noexcept { return text.equals(other); }
inline bool operator==(skl::mics::utils::string_view other, const Text &text) noexcept { return text.equals(other); }
inline bool operator==(const Text &lhs, const Text &rhs) noexcept { return lhs.equals(rhs.view()); }
inline bool operator!=(const Text &text, skl::mics::utils::string_view other) noexcept { return !text.equals(other); }
inline bool operator!=(skl::mics::utils::string_view other, const Text &text) noexcept { return !text.equals(other); }
inline bool operator!=(const Text &lhs, const Text &rhs) noexcept { return !lhs.equals(rhs.view()); }

// Container format. Format is not the platform: PE != Windows, ELF != Linux,
// Mach-O != macOS (see `OperatingSystem`).
enum class Format : uint8_t {
    UNKNOWN,
    ELF,
    MACHO,
    PE
};

enum class OperatingSystem : uint8_t {
    UNKNOWN,
    GNULINUX,
    WINDOWS,
    MACOS,
    FREEBSD,
    ANDROID
};

enum class Architecture : uint16_t {
    UNKNOWN,
    X86,
    X86_64,
    ARM32,
    ARM64,
    RISCV32,
    RISCV64
};

enum class Endianness : uint8_t {
    LITTLE,
    BIG
};

// A linker section (ELF section / Mach-O section / PE section), normalised.
// The native spelling is kept in `name` / `segment`; ABIX-level callers ask for
// canonical names (e.g. ".abix.metadata") through `native_section_name`.
struct Section {
    Text name;      // native name (".text", "__text", ".abix")
    Text segment;   // Mach-O segment name ("__DATA"); empty otherwise
    uint64_t file_offset = 0;
    uint64_t file_size = 0;
    uint64_t address = 0;   // virtual address
    uint64_t size = 0;      // virtual size
    uint64_t alignment = 0;
    uint32_t type = 0;    // native section type
    uint64_t flags = 0;   // native section flags (ELF sh_flags is 64-bit)
};

// An exported symbol: a named address a consumer may bind to.
struct Export {
    Text name;
    uint64_t address = 0;   // virtual address
    uint32_t ordinal = 0;
};

// What the image describes: the two-axis target (format, os) plus the machine
// and memory model.
struct Target {
    Format format = Format::UNKNOWN;
    OperatingSystem os = OperatingSystem::UNKNOWN;
    Architecture architecture = Architecture::UNKNOWN;
    Endianness endian = Endianness::LITTLE;
    uint8_t pointer_size = 0;   // 4 or 8
    uint64_t image_base = 0;    // preferred load address (0 when not applicable)
};

// The plain result a format adapter produces. Kept separate from BinaryImage so
// adapters never touch the image's internals.
struct ParseResult {
    Target target;
    skl::mics::utils::vector<Section> sections{skl::mics::utils::vector_empty};
    skl::mics::utils::vector<Export> exports{skl::mics::utils::vector_empty};
};

// Immutable view over a parsed image. It does not own the bytes: the caller
// keeps the buffer alive for as long as the image is used (the same contract as
// the previous `find_binary_section` entry point).
class BinaryImage {
public:
    BinaryImage() = default;
    BinaryImage(const uint8_t *data, size_t size, ParseResult result)
        : data_(data)
        , size_(size)
        , result_(std::move(result)) {}

    const uint8_t *data() const noexcept { return data_; }
    size_t size() const noexcept { return size_; }

    Format format() const noexcept { return result_.target.format; }
    OperatingSystem os() const noexcept { return result_.target.os; }
    Architecture architecture() const noexcept { return result_.target.architecture; }
    Endianness endian() const noexcept { return result_.target.endian; }
    uint8_t pointer_size() const noexcept { return result_.target.pointer_size; }
    uint64_t image_base() const noexcept { return result_.target.image_base; }
    const Target &target() const noexcept { return result_.target; }

    const skl::mics::utils::vector<Section> &sections() const noexcept { return result_.sections; }
    const skl::mics::utils::vector<Export> &exports() const noexcept { return result_.exports; }

    // `name` is the native section name; use `native_section_name` to translate
    // a canonical ABIX name first.
    const Section *find_section(skl::mics::utils::string_view name) const noexcept;
    const Export *find_export(skl::mics::utils::string_view name) const noexcept;

    // ABIX region lookup by its canonical name (".abix.metadata", ".abix.names");
    // returns the section that carries the region, or nullptr.
    const Section *find_region(skl::mics::utils::string_view canonical) const noexcept;

    // Copies the named region's bytes. Returns false with a descriptive error
    // for a missing section or one with no file content.
    bool read_region(
        skl::mics::utils::string_view canonical, skl::mics::utils::vector<uint8_t> &content, Text &error) const;

private:
    const uint8_t *data_ = nullptr;
    size_t size_ = 0;
    ParseResult result_{};
};

// Translates a canonical ABIX section name into the native spelling of
// `format`. ELF keeps the canonical name; Mach-O uses "__abix_metadata" in the
// "__DATA" segment; PE uses ".abix" / ".abix.n" (PE section names are 8 bytes).
Text native_section_name(Format format, skl::mics::utils::string_view canonical);

// --- shared little-endian byte helpers (also used by the adapters) ---------

namespace detail {

inline bool in_bounds(uint64_t offset, uint64_t length, size_t size) noexcept {
    return offset <= size && length <= size - offset;
}

inline uint16_t read_u16(const uint8_t *data, size_t offset) noexcept {
    return static_cast<uint16_t>(data[offset]) | static_cast<uint16_t>(data[offset + 1]) << 8;
}
inline uint32_t read_u32(const uint8_t *data, size_t offset) noexcept {
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i)
        value |= static_cast<uint32_t>(data[offset + i]) << (i * 8);
    return value;
}
inline uint64_t read_u64(const uint8_t *data, size_t offset) noexcept {
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
        value |= static_cast<uint64_t>(data[offset + i]) << (i * 8);
    return value;
}

inline Text make_error(const char *prefix, skl::mics::utils::string_view middle, const char *suffix) {
    skl::mics::utils::vector_builder<char> builder;
    builder.append(prefix, strlen(prefix));
    builder.append(middle.data(), middle.size());
    builder.append(suffix, strlen(suffix));
    return Text::from_owned(std::move(builder).build());
}

}   // namespace detail

// --- inline implementations ------------------------------------------------

inline Text native_section_name(Format format, skl::mics::utils::string_view canonical) {
    skl::mics::utils::vector_builder<char> builder;
    if (format == Format::MACHO && !canonical.empty() && canonical.data()[0] == '.') {
        // ".abix.metadata" -> "__abix_metadata" (Mach-O names cap at 16 bytes,
        // so the dot-separated ELF spelling cannot be used verbatim).
        builder.push_back('_');
        builder.push_back('_');
        for (size_t i = 1; i < canonical.size(); ++i) {
            const char c = canonical.data()[i];
            builder.push_back(c == '.' ? '_' : c);
        }
        return Text::from_owned(std::move(builder).build());
    }
    if (format == Format::PE) {
        // PE section names are 8 bytes; map the canonical region names to short,
        // explicitly chosen (non-`$`) section names. See docs/architecture/pe-inspection.md.
        if (canonical == ".abix.metadata")
            builder.append(".abix", 5);
        else if (canonical == ".abix.names")
            builder.append(".abix.n", 7);
        else
            builder.append(canonical.data(), canonical.size());
        return Text::from_owned(std::move(builder).build());
    }
    builder.append(canonical.data(), canonical.size());   // ELF keeps the canonical spelling
    return Text::from_owned(std::move(builder).build());
}

inline const Section *BinaryImage::find_section(skl::mics::utils::string_view name) const noexcept {
    for (const auto &section : result_.sections)
        if (section.name.equals(name)) return &section;
    return nullptr;
}

inline const Export *BinaryImage::find_export(skl::mics::utils::string_view name) const noexcept {
    for (const auto &record : result_.exports)
        if (record.name.equals(name)) return &record;
    return nullptr;
}

inline const Section *BinaryImage::find_region(skl::mics::utils::string_view canonical) const noexcept {
    const Text native = native_section_name(result_.target.format, canonical);
    return find_section(native.view());
}

inline bool BinaryImage::read_region(
    skl::mics::utils::string_view canonical, skl::mics::utils::vector<uint8_t> &content, Text &error) const {
    error.clear();
    content = skl::mics::utils::vector<uint8_t>{skl::mics::utils::vector_empty};
    const Section *section = find_region(canonical);
    if (section == nullptr) {
        error = detail::make_error("section '", canonical, "' not found");
        return false;
    }
    if (section->file_size == 0 && section->size > 0) {
        error = detail::make_error("section '", canonical, "' has no file content");
        return false;
    }
    if (!detail::in_bounds(section->file_offset, section->file_size, size_)) {
        error = detail::make_error("section '", canonical, "' is out of bounds");
        return false;
    }

    uint64_t offset = section->file_offset;
    uint64_t length = section->file_size;

    // The PE container wraps the Metadata Region in the ABIX private header
    // (docs/architecture/pe-inspection.md): `.abix` = [AbixPeHeader][Region].
    // ELF/Mach-O store the Region directly. Skip the header so callers always
    // receive the Metadata Region.
    if (result_.target.format == Format::PE && length >= 24) {
        const uint8_t *base = data_ + offset;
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

    if (length > std::numeric_limits<std::size_t>::max()) {
        error = detail::make_error("section '", canonical, "' is too large");
        return false;
    }
    skl::mics::utils::vector_builder<uint8_t> builder;
    if (!builder.append(data_ + offset, static_cast<size_t>(length))) {
        error = detail::make_error("section '", canonical, "' allocation failed");
        return false;
    }
    content = std::move(builder).build();
    return true;
}
inline bool is_elf(const uint8_t *data, size_t size) noexcept {
    return data != nullptr && size >= 4 && data[0] == 0x7f && data[1] == 'E' && data[2] == 'L' && data[3] == 'F';
}
inline bool is_pe(const uint8_t *data, size_t size) noexcept {
    if (data == nullptr || size < 0x40) return false;
    if (data[0] != 'M' || data[1] != 'Z') return false;
    const uint32_t nt = detail::read_u32(data, 0x3C);
    if (!detail::in_bounds(nt, 4, size)) return false;
    return data[nt] == 'P' && data[nt + 1] == 'E' && data[nt + 2] == 0 && data[nt + 3] == 0;
}

inline bool is_macho(const uint8_t *data, size_t size) noexcept {
    if (data == nullptr || size < 4) return false;
    const uint32_t magic = detail::read_u32(data, 0);
    return magic == 0xFEEDFACFu || magic == 0xFEEDFACEu;
}

inline Format detect_format(const uint8_t *data, size_t size) noexcept {
    if (is_elf(data, size)) return Format::ELF;
    if (is_macho(data, size)) return Format::MACHO;
    if (is_pe(data, size)) return Format::PE;
    return Format::UNKNOWN;
}

// Parses any supported container into the shared model. The ELF / Mach-O / PE
// adapters live in `abix-binary`; this wrapper copies the C records into the
// MICS-backed model above. `image` is only modified on success.
inline bool parse_binary_image(const uint8_t *data, size_t size, BinaryImage &image, Text &error) {
    error.clear();

    const ::abix_binary_parse_result parsed = ::abix_binary_parse(data, size);
    if (parsed.image == nullptr) {
        if (parsed.error.data != nullptr && parsed.error.size != 0)
            error.assign(parsed.error.data, parsed.error.size);
        else
            error.assign("failed to parse binary");
        return false;
    }

    const ::abix_binary_image_info *info = ::abix_binary_info(parsed.image);
    ParseResult result;
    bool ok = info != nullptr;
    if (ok) {
        result.target.format = static_cast<Format>(info->target.format);
        result.target.os = static_cast<OperatingSystem>(info->target.os);
        result.target.architecture = static_cast<Architecture>(info->target.architecture);
        result.target.endian = static_cast<Endianness>(info->target.endianness);
        result.target.pointer_size = info->target.pointer_size;
        result.target.image_base = info->target.image_base;

        skl::mics::utils::vector_builder<Section> sections;
        if (info->section_count != 0 && !sections.reserve(info->section_count)) ok = false;
        for (uint32_t i = 0; ok && i < info->section_count; ++i) {
            const ::abix_binary_section &source = info->sections[i];
            Section section;
            ok = section.name.assign(source.name.data, source.name.size)
              && section.segment.assign(source.segment.data, source.segment.size);
            section.file_offset = source.file_offset;
            section.file_size = source.file_size;
            section.address = source.address;
            section.size = source.size;
            section.alignment = source.alignment;
            section.type = source.type;
            section.flags = source.flags;
            if (ok) ok = sections.push_back(std::move(section));
        }
        if (ok) result.sections = std::move(sections).build();

        skl::mics::utils::vector_builder<Export> exports;
        if (ok && info->export_count != 0 && !exports.reserve(info->export_count)) ok = false;
        for (uint32_t i = 0; ok && i < info->export_count; ++i) {
            const ::abix_binary_export &source = info->exports[i];
            Export record;
            ok = record.name.assign(source.name.data, source.name.size);
            record.address = source.address;
            record.ordinal = source.ordinal;
            if (ok) ok = exports.push_back(std::move(record));
        }
        if (ok) result.exports = std::move(exports).build();
    }

    ::abix_binary_free(parsed.image);
    if (!ok) {
        error.assign("out of memory while materialising the binary model");
        return false;
    }

    image = BinaryImage(data, size, std::move(result));
    return true;
}

// The C++ model and the C wire enums are one vocabulary; keep them in lockstep.
static_assert(static_cast<uint8_t>(Format::UNKNOWN) == ABIX_BINARY_FORMAT_UNKNOWN, "Format::unknown changed");
static_assert(static_cast<uint8_t>(Format::ELF) == ABIX_BINARY_FORMAT_ELF, "Format::elf changed");
static_assert(static_cast<uint8_t>(Format::MACHO) == ABIX_BINARY_FORMAT_MACHO, "Format::macho changed");
static_assert(static_cast<uint8_t>(Format::PE) == ABIX_BINARY_FORMAT_PE, "Format::pe changed");
static_assert(static_cast<uint8_t>(OperatingSystem::UNKNOWN) == ABIX_BINARY_OS_UNKNOWN, "OS::unknown changed");
static_assert(static_cast<uint8_t>(OperatingSystem::GNULINUX) == ABIX_BINARY_OS_LINUX, "OS::linux changed");
static_assert(static_cast<uint8_t>(OperatingSystem::WINDOWS) == ABIX_BINARY_OS_WINDOWS, "OS::windows changed");
static_assert(static_cast<uint8_t>(OperatingSystem::MACOS) == ABIX_BINARY_OS_MACOS, "OS::macos changed");
static_assert(static_cast<uint8_t>(OperatingSystem::FREEBSD) == ABIX_BINARY_OS_FREEBSD, "OS::freebsd changed");
static_assert(static_cast<uint8_t>(OperatingSystem::ANDROID) == ABIX_BINARY_OS_ANDROID, "OS::android changed");
static_assert(static_cast<uint16_t>(Architecture::UNKNOWN) == ABIX_BINARY_ARCH_UNKNOWN, "Arch::unknown changed");
static_assert(static_cast<uint16_t>(Architecture::X86) == ABIX_BINARY_ARCH_X86, "Arch::x86 changed");
static_assert(static_cast<uint16_t>(Architecture::X86_64) == ABIX_BINARY_ARCH_X86_64, "Arch::x86_64 changed");
static_assert(static_cast<uint16_t>(Architecture::ARM32) == ABIX_BINARY_ARCH_ARM32, "Arch::arm32 changed");
static_assert(static_cast<uint16_t>(Architecture::ARM64) == ABIX_BINARY_ARCH_ARM64, "Arch::arm64 changed");
static_assert(static_cast<uint16_t>(Architecture::RISCV32) == ABIX_BINARY_ARCH_RISCV32, "Arch::riscv32 changed");
static_assert(static_cast<uint16_t>(Architecture::RISCV64) == ABIX_BINARY_ARCH_RISCV64, "Arch::riscv64 changed");
static_assert(static_cast<uint8_t>(Endianness::LITTLE) == ABIX_BINARY_ENDIAN_LITTLE, "Endianness::little changed");
static_assert(static_cast<uint8_t>(Endianness::BIG) == ABIX_BINARY_ENDIAN_BIG, "Endianness::big changed");

}   // namespace skl::abix::binary
