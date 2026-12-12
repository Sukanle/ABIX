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

// Symbol resolution over a standard *mapped* image.
//
// `DlResolver` asks the platform loader; `ImageResolver` reads the image's own
// export tables. It covers the three formats a backend can preserve without a
// custom resolver:
//
//   ELF      PT_DYNAMIC + DT_SYMTAB / DT_STRTAB / DT_HASH or DT_GNU_HASH
//   PE       the export directory (RVAs are relative to the mapped base)
//   Mach-O   LC_SYMTAB names translated through the segment table
//
// The parser is read-only and bounds-checked. It never executes image code and
// never treats a malformed table as a successful lookup.

module;
#include "SKL/ABIX/CABI/Loader.h"

export module skl.abix.loader:image.resolver;
import std.compat;

export namespace skl::abix::loader {

namespace detail {

inline bool bounds_ok(size_t size, uint64_t offset, uint64_t length) noexcept {
    return offset <= size && length <= size - offset;
}

struct ImageBytes {
    const uint8_t *data = nullptr;
    size_t size = 0;
    bool little = true;

    [[nodiscard]] bool in(uint64_t offset, uint64_t length) const noexcept {
        return data != nullptr && bounds_ok(size, offset, length);
    }

    [[nodiscard]] uint16_t u16(uint64_t offset) const noexcept {
        if (!in(offset, 2)) return 0;
        if (little) return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
        return static_cast<uint16_t>((data[offset] << 8) | data[offset + 1]);
    }

    [[nodiscard]] uint32_t u32(uint64_t offset) const noexcept {
        if (!in(offset, 4)) return 0;
        uint32_t value = 0;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned shift = little ? i * 8 : (3 - i) * 8;
            value |= static_cast<uint32_t>(data[offset + i]) << shift;
        }
        return value;
    }

    [[nodiscard]] uint64_t u64(uint64_t offset) const noexcept {
        if (!in(offset, 8)) return 0;
        uint64_t value = 0;
        for (unsigned i = 0; i < 8; ++i) {
            const unsigned shift = little ? i * 8 : (7 - i) * 8;
            value |= static_cast<uint64_t>(data[offset + i]) << shift;
        }
        return value;
    }

    [[nodiscard]] const char *cstr(uint64_t offset) const noexcept {
        if (offset >= size) return nullptr;
        const void *end = memchr(data + offset, '\0', size - offset);
        return end != nullptr ? reinterpret_cast<const char *>(data + offset) : nullptr;
    }
};

inline bool name_matches(const char *actual, const char *name) noexcept {
    return actual != nullptr && name != nullptr && strcmp(actual, name) == 0;
}

inline uint64_t va_to_offset(uint64_t value, uint64_t image_base) noexcept {
    return value >= image_base ? value - image_base : value;
}

// ---- ELF -----------------------------------------------------------------

inline bool elf_lookup(const ImageBytes &bytes, const char *name, void **out) noexcept {
    if (!bytes.in(0, 0x34) || bytes.u32(0) != 0X464C457FU) return false;
    const uint8_t elf_class = bytes.data[4];
    const uint8_t elf_data = bytes.data[5];
    if (elf_class != 1 && elf_class != 2) return false;
    if (elf_data != 1 && elf_data != 2) return false;
    const bool is64 = elf_class == 2;
    ImageBytes view = bytes;
    view.little = elf_data == 1;

    const uint64_t phoff = is64 ? view.u64(32) : view.u32(28);
    const uint16_t phentsize = is64 ? view.u16(54) : view.u16(42);
    const uint16_t phnum = is64 ? view.u16(56) : view.u16(44);
    if (phentsize < (is64 ? 56U : 32U) || phnum == 0) return false;

    uint64_t image_base = 0;
    uint64_t dynamic = 0;
    uint64_t dynamic_size = 0;
    bool have_base = false;
    for (uint16_t i = 0; i < phnum; ++i) {
        const uint64_t header = phoff + static_cast<uint64_t>(i) * phentsize;
        if (!view.in(header, phentsize)) return false;
        const uint32_t type = view.u32(header);
        const uint64_t offset = is64 ? view.u64(header + 8) : view.u32(header + 4);
        const uint64_t vaddr = is64 ? view.u64(header + 16) : view.u32(header + 8);
        const uint64_t filesz = is64 ? view.u64(header + 32) : view.u32(header + 16);
        const uint64_t memsz = is64 ? view.u64(header + 40) : view.u32(header + 20);
        if (type == 1) {   // PT_LOAD
            if (!have_base || vaddr < image_base) {
                image_base = vaddr;
                have_base = true;
            }
        } else if (type == 2) {   // PT_DYNAMIC
            dynamic = vaddr;
            dynamic_size = memsz != 0 ? memsz : filesz;
        }
    }
    if (dynamic == 0 || dynamic_size == 0) return false;

    uint64_t hash = 0;
    uint64_t strtab = 0;
    uint64_t symtab = 0;
    uint64_t strsz = 0;
    uint64_t gnuhash = 0;
    const uint64_t dynamic_offset = va_to_offset(dynamic, image_base);
    const uint64_t entry_size = is64 ? 16 : 8;
    for (uint64_t offset = dynamic_offset; offset + entry_size <= dynamic_offset + dynamic_size; offset += entry_size) {
        if (!view.in(offset, entry_size)) return false;
        const int64_t tag = is64 ? static_cast<int64_t>(view.u64(offset)) : static_cast<int32_t>(view.u32(offset));
        const uint64_t value = is64 ? view.u64(offset + 8) : view.u32(offset + 4);
        switch (tag) {
            case 0:          offset = dynamic_offset + dynamic_size; break;   // DT_NULL
            case 4:          hash = value; break;                             // DT_HASH
            case 5:          strtab = value; break;                           // DT_STRTAB
            case 6:          symtab = value; break;                           // DT_SYMTAB
            case 10:         strsz = value; break;                            // DT_STRSZ
            case 0X6FFFFEF5: gnuhash = value; break;                          // DT_GNU_HASH
            default:         break;
        }
    }
    if (strtab == 0 || symtab == 0) return false;

    const uint64_t strtab_offset = va_to_offset(strtab, image_base);
    const uint64_t symtab_offset = va_to_offset(symtab, image_base);
    const uint64_t sym_size = is64 ? 24 : 16;

    uint64_t symbol_count = 0;
    if (hash != 0) {
        const uint64_t hash_offset = va_to_offset(hash, image_base);
        if (!view.in(hash_offset, 8)) return false;
        symbol_count = view.u32(hash_offset + 4);   // nchain
    } else if (gnuhash != 0) {
        const uint64_t gnu = va_to_offset(gnuhash, image_base);
        if (!view.in(gnu, 16)) return false;
        const uint32_t buckets = view.u32(gnu);
        const uint32_t symoffset = view.u32(gnu + 4);
        const uint32_t bloom_size = view.u32(gnu + 8);
        const uint64_t bloom_bytes = static_cast<uint64_t>(bloom_size) * (is64 ? 8 : 4);
        const uint64_t bucket_offset = gnu + 16 + bloom_bytes;
        const uint64_t chain_offset = bucket_offset + static_cast<uint64_t>(buckets) * 4;
        if (!view.in(bucket_offset, static_cast<uint64_t>(buckets) * 4)) return false;
        uint64_t max_index = 0;
        bool any = false;
        for (uint32_t i = 0; i < buckets; ++i) {
            const uint32_t bucket = view.u32(bucket_offset + static_cast<uint64_t>(i) * 4);
            if (bucket == 0) continue;
            any = true;
            if (bucket < symoffset) return false;
            if (bucket > max_index) max_index = bucket;
            uint64_t chain = bucket;
            for (;;) {
                const uint64_t entry = chain_offset + (chain - symoffset) * 4;
                if (!view.in(entry, 4)) return false;
                const uint32_t value = view.u32(entry);
                if (value & 1U) break;
                ++chain;
                if (chain - symoffset > (1U << 24)) return false;
            }
            if (chain > max_index) max_index = chain;
        }
        if (!any) return false;
        symbol_count = max_index + 1;
    } else {
        return false;
    }

    if (strsz != 0 && !view.in(strtab_offset, strsz)) return false;
    for (uint64_t i = 0; i < symbol_count; ++i) {
        const uint64_t sym = symtab_offset + i * sym_size;
        if (!view.in(sym, sym_size)) return false;
        const uint32_t name_offset = view.u32(sym);
        if (name_offset == 0) continue;
        if (strsz != 0 && name_offset >= strsz) continue;
        const char *symbol_name = view.cstr(strtab_offset + name_offset);
        if (!name_matches(symbol_name, name)) continue;
        const uint16_t shndx = is64 ? view.u16(sym + 6) : view.u16(sym + 14);
        if (shndx == 0) continue;   // SHN_UNDEF
        const uint64_t value = is64 ? view.u64(sym + 8) : view.u32(sym + 4);
        *out = const_cast<uint8_t *>(bytes.data) + va_to_offset(value, image_base);
        return true;
    }
    return false;
}

// ---- PE ------------------------------------------------------------------

inline bool pe_lookup(const ImageBytes &bytes, const char *name, void **out) noexcept {
    if (!bytes.in(0, 0X40) || bytes.u16(0) != 0X5A4DU) return false;   // MZ
    const uint32_t pe_offset = bytes.u32(0X3C);
    if (!bytes.in(pe_offset, 24) || bytes.u32(pe_offset) != 0X00004550U) return false;   // PE\0\0
    const uint16_t optional_size = bytes.u16(pe_offset + 20);
    const uint64_t optional = static_cast<uint64_t>(pe_offset) + 24;
    if (!bytes.in(optional, optional_size) || optional_size < 2) return false;
    const uint16_t magic = bytes.u16(optional);
    const bool pe64 = magic == 0X20B;
    if (!pe64 && magic != 0X10B) return false;
    const uint64_t directories = optional + (pe64 ? 112 : 96);
    if (!bytes.in(directories, 8)) return false;
    const uint32_t export_rva = bytes.u32(directories);
    if (export_rva == 0) return false;

    const uint64_t export_dir = export_rva;
    if (!bytes.in(export_dir, 40)) return false;
    const uint32_t number_of_names = bytes.u32(export_dir + 24);
    const uint32_t functions = bytes.u32(export_dir + 28);
    const uint32_t names = bytes.u32(export_dir + 32);
    const uint32_t ordinals = bytes.u32(export_dir + 36);
    if (number_of_names == 0 || functions == 0 || names == 0 || ordinals == 0) return false;
    if (!bytes.in(names, static_cast<uint64_t>(number_of_names) * 4)
        || !bytes.in(ordinals, static_cast<uint64_t>(number_of_names) * 2)) {
        return false;
    }
    for (uint32_t i = 0; i < number_of_names; ++i) {
        const uint32_t name_rva = bytes.u32(static_cast<uint64_t>(names) + i * 4);
        const char *symbol_name = bytes.cstr(name_rva);
        if (!name_matches(symbol_name, name)) continue;
        const uint16_t ordinal = bytes.u16(static_cast<uint64_t>(ordinals) + i * 2);
        const uint64_t function_slot = static_cast<uint64_t>(functions) + static_cast<uint64_t>(ordinal) * 4;
        if (!bytes.in(function_slot, 4)) return false;
        const uint32_t function_rva = bytes.u32(function_slot);
        if (function_rva == 0) continue;
        *out = const_cast<uint8_t *>(bytes.data) + function_rva;
        return true;
    }
    return false;
}

// ---- Mach-O --------------------------------------------------------------

struct MachSegment {
    uint64_t vmaddr = 0;
    uint64_t vmsize = 0;
    uint64_t fileoff = 0;
    uint64_t filesize = 0;
};

inline bool macho_translate(const MachSegment *segments, size_t count, uint64_t file_offset, uint64_t &va) noexcept {
    for (size_t i = 0; i < count; ++i) {
        const auto &segment = segments[i];
        if (file_offset >= segment.fileoff && file_offset - segment.fileoff < segment.filesize) {
            va = segment.vmaddr + (file_offset - segment.fileoff);
            return true;
        }
    }
    return false;
}

inline bool macho_lookup(const ImageBytes &bytes, const char *name, void **out) noexcept {
    if (!bytes.in(0, 28)) return false;
    const uint32_t raw_magic = bytes.u32(0);
    bool little = true;
    bool is64 = true;
    if (raw_magic == 0XFEEDFACFU) {
        little = true;
        is64 = true;
    } else if (raw_magic == 0XCFFAEDFEU) {
        little = false;
        is64 = true;
    } else if (raw_magic == 0XFEEDFACEU) {
        little = true;
        is64 = false;
    } else if (raw_magic == 0XCEFAEDFEU) {
        little = false;
        is64 = false;
    } else {
        return false;
    }
    ImageBytes view = bytes;
    view.little = little;
    const uint64_t header_size = is64 ? 32 : 28;
    if (!view.in(0, header_size)) return false;
    const uint32_t ncmds = view.u32(16);
    const uint32_t sizeofcmds = view.u32(20);
    if (ncmds == 0 || !view.in(header_size, sizeofcmds)) return false;

    MachSegment segments[16];
    size_t segment_count = 0;
    uint64_t symoff = 0;
    uint64_t nsyms = 0;
    uint64_t stroff = 0;
    uint64_t strsize = 0;
    bool have_symtab = false;

    uint64_t command = header_size;
    for (uint32_t i = 0; i < ncmds; ++i) {
        if (!view.in(command, 8)) return false;
        const uint32_t cmd = view.u32(command);
        const uint32_t cmdsize = view.u32(command + 4);
        if (cmdsize < 8 || !view.in(command, cmdsize)) return false;
        if (cmd == 0X19U && is64 && cmdsize >= 72) {   // LC_SEGMENT_64
            if (segment_count < 16) {
                auto &segment = segments[segment_count++];
                segment.vmaddr = view.u64(command + 24);
                segment.vmsize = view.u64(command + 32);
                segment.fileoff = view.u64(command + 40);
                segment.filesize = view.u64(command + 48);
            }
        } else if (cmd == 0X1U && !is64 && cmdsize >= 56) {   // LC_SEGMENT
            if (segment_count < 16) {
                auto &segment = segments[segment_count++];
                segment.vmaddr = view.u32(command + 24);
                segment.vmsize = view.u32(command + 28);
                segment.fileoff = view.u32(command + 32);
                segment.filesize = view.u32(command + 36);
            }
        } else if (cmd == 0X2U && cmdsize >= 24) {   // LC_SYMTAB
            symoff = view.u32(command + 8);
            nsyms = view.u32(command + 12);
            stroff = view.u32(command + 16);
            strsize = view.u32(command + 20);
            have_symtab = true;
        }
        command += cmdsize;
    }
    if (!have_symtab || segment_count == 0) return false;

    uint64_t image_base = segments[0].vmaddr;
    for (size_t i = 0; i < segment_count; ++i) {
        if (segments[i].fileoff == 0 && segments[i].filesize != 0) {
            image_base = segments[i].vmaddr;
            break;
        }
    }

    uint64_t symtab_va = 0;
    uint64_t strtab_va = 0;
    if (!macho_translate(segments, segment_count, symoff, symtab_va)
        || !macho_translate(segments, segment_count, stroff, strtab_va)) {
        return false;
    }
    const uint64_t symtab = va_to_offset(symtab_va, image_base);
    const uint64_t strtab = va_to_offset(strtab_va, image_base);
    if (strsize != 0 && !view.in(strtab, strsize)) return false;
    const uint64_t nlist_size = is64 ? 16 : 12;

    for (uint64_t i = 0; i < nsyms; ++i) {
        const uint64_t entry = symtab + i * nlist_size;
        if (!view.in(entry, nlist_size)) return false;
        const uint32_t name_offset = view.u32(entry);
        if (name_offset == 0 || (strsize != 0 && name_offset >= strsize)) continue;
        if (is64) {
            const uint8_t type = view.data[entry + 4];
            if ((type & 0XE0U) != 0) continue;   // N_STAB
            if ((type & 0X0EU) == 0) continue;   // N_UNDF
        } else {
            const uint8_t type = view.data[entry + 4];
            if ((type & 0XE0U) != 0 || (type & 0X0EU) == 0) continue;
        }
        const char *symbol_name = view.cstr(strtab + name_offset);
        if (!name_matches(symbol_name, name)) continue;
        const uint64_t value = is64 ? view.u64(entry + 8) : view.u32(entry + 8);
        *out = const_cast<uint8_t *>(bytes.data) + va_to_offset(value, image_base);
        return true;
    }
    return false;
}

}   // namespace detail

// Read-only resolver over one mapped image. `base` must point at the image's
// preferred load address (the first PT_LOAD for ELF, the module base for PE,
// the __TEXT vmaddr for Mach-O) and `size` bounds every table read.
class ImageResolver {
public:
    constexpr ImageResolver() noexcept = default;
    ImageResolver(const void *base, size_t size) noexcept { reset(base, size); }
    ImageResolver(const ImageResolver &) = delete;
    ImageResolver &operator=(const ImageResolver &) = delete;

    // Rebinds the resolver. Must be used instead of copy assignment because the
    // C record's `ctx` points back at this object.
    void reset(const void *base, size_t size) noexcept {
        _base = static_cast<const uint8_t *>(base);
        _size = size;
        _c_abi.abi_version = ABIX_SYMBOL_RESOLVER_VERSION;
        _c_abi.struct_size = sizeof(abix_symbol_resolver);
        _c_abi.ctx = this;
        _c_abi.resolve = &resolve_thunk;
    }

    [[nodiscard]] constexpr bool valid() const noexcept { return _base != nullptr && _size != 0; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return valid(); }

    [[nodiscard]] void *resolve(const char *name) const noexcept {
        if (!valid() || name == nullptr) return nullptr;
        detail::ImageBytes bytes{_base, _size, true};
        void *result = nullptr;
        if (detail::elf_lookup(bytes, name, &result)) return result;
        if (detail::pe_lookup(bytes, name, &result)) return result;
        if (detail::macho_lookup(bytes, name, &result)) return result;
        return nullptr;
    }

    // The record is owned by this ImageResolver and is valid for its lifetime.
    [[nodiscard]] const abix_symbol_resolver *as_c_abi() const noexcept { return &_c_abi; }

    [[nodiscard]] const uint8_t *base() const noexcept { return _base; }
    [[nodiscard]] constexpr size_t size() const noexcept { return _size; }

private:
    static abix_status resolve_thunk(void *ctx, abix_loader_image *, const char *name, void **fn) noexcept {
        auto *resolver = static_cast<const ImageResolver *>(ctx);
        if (fn != nullptr) *fn = nullptr;
        if (resolver == nullptr || name == nullptr || fn == nullptr) return ABIX_ERROR_INVALID;
        *fn = resolver->resolve(name);
        return *fn != nullptr ? ABIX_SUCCESS : ABIX_ERROR_NOT_FOUND;
    }

    const uint8_t *_base = nullptr;
    size_t _size = 0;
    abix_symbol_resolver _c_abi{};
};

}   // namespace skl::abix::loader
