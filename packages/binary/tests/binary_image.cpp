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
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <sys/mman.h>
#  include <unistd.h>
#endif
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.binary_tests_binary_image;

import std.compat;

import skl.abix.binary;
import skl.mics.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::binary::Architecture;
using skl::abix::binary::BinaryImage;
using skl::abix::binary::Format;
using skl::abix::binary::native_section_name;
using skl::abix::binary::OperatingSystem;
using skl::abix::binary::parse_binary_image;
using skl::abix::binary::Section;
using skl::abix::binary::Text;

namespace {

void put_u16(std::vector<uint8_t> &bytes, size_t offset, uint16_t value) {
    bytes[offset] = static_cast<uint8_t>(value);
    bytes[offset + 1] = static_cast<uint8_t>(value >> 8);
}
void put_u32(std::vector<uint8_t> &bytes, size_t offset, uint32_t value) {
    for (int i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}
void put_u64(std::vector<uint8_t> &bytes, size_t offset, uint64_t value) {
    for (int i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

// A minimal PE32+ image: DOS header, one `.abix` section carrying 8 bytes of
// payload, and no data directories (so no exports).
::std::vector<uint8_t> make_pe() {
    std::vector<uint8_t> bytes(0X208, 0);
    bytes[0] = 'M';
    bytes[1] = 'Z';
    put_u32(bytes, 0X3C, 0X40);   // e_lfanew

    const size_t nt = 0X40;
    bytes[nt] = 'P';
    bytes[nt + 1] = 'E';

    const size_t coff = nt + 4;
    put_u16(bytes, coff + 0, 0X8664);   // Machine = amd64
    put_u16(bytes, coff + 2, 1);        // NumberOfSections
    put_u16(bytes, coff + 16, 240);     // SizeOfOptionalHeader (PE32+)

    const size_t optional = coff + 20;
    put_u16(bytes, optional + 0, 0X20B);             // PE32+
    put_u64(bytes, optional + 24, 0X140000000ULL);   // ImageBase

    const size_t sect = optional + 240;
    const char name[] = ".abix";
    for (size_t i = 0; i < 5; ++i)
        bytes[sect + i] = static_cast<uint8_t>(name[i]);
    put_u32(bytes, sect + 8, 8);         // VirtualSize
    put_u32(bytes, sect + 12, 0X1000);   // VirtualAddress
    put_u32(bytes, sect + 16, 8);        // SizeOfRawData
    put_u32(bytes, sect + 20, 0X200);    // PointerToRawData

    const char payload[] = {'A', 'B', 'I', 'X', 'D', 'A', 'T', 'A'};
    for (size_t i = 0; i < 8; ++i)
        bytes[0X200 + i] = static_cast<uint8_t>(payload[i]);
    return bytes;
}

// A minimal PE32+ image carrying one named export ("my_export"), so the export
// parser can be exercised without a real toolchain.
::std::vector<uint8_t> make_pe_with_export() {
    std::vector<uint8_t> bytes(0X400, 0);
    bytes[0] = 'M';
    bytes[1] = 'Z';
    put_u32(bytes, 0X3C, 0X40);

    const size_t nt = 0X40;
    bytes[nt] = 'P';
    bytes[nt + 1] = 'E';

    const size_t coff = nt + 4;
    put_u16(bytes, coff + 0, 0X8664);   // amd64
    put_u16(bytes, coff + 2, 1);        // one section
    put_u16(bytes, coff + 16, 240);     // PE32+ optional header

    const size_t optional = coff + 20;
    put_u16(bytes, optional + 0, 0X20B);
    put_u64(bytes, optional + 24, 0X140000000ULL);

    const size_t data_dir = optional + 112;
    put_u32(bytes, data_dir + 0, 0X1000);   // export directory RVA
    put_u32(bytes, data_dir + 4, 40);       // export directory size

    const size_t sect = optional + 240;
    const char name[] = ".rdata";
    for (size_t i = 0; i < 6; ++i)
        bytes[sect + i] = static_cast<uint8_t>(name[i]);
    put_u32(bytes, sect + 8, 0X100);     // VirtualSize
    put_u32(bytes, sect + 12, 0X1000);   // VirtualAddress
    put_u32(bytes, sect + 16, 0X200);    // SizeOfRawData
    put_u32(bytes, sect + 20, 0X200);    // PointerToRawData

    const size_t raw = 0X200;
    put_u32(bytes, raw + 16, 1);          // export Base
    put_u32(bytes, raw + 20, 1);          // NumberOfFunctions
    put_u32(bytes, raw + 24, 1);          // NumberOfNames
    put_u32(bytes, raw + 28, 0X1028);     // AddressOfFunctions
    put_u32(bytes, raw + 32, 0X102C);     // AddressOfNames
    put_u32(bytes, raw + 36, 0X1030);     // AddressOfNameOrdinals
    put_u32(bytes, raw + 0X28, 0X2000);   // function RVA
    put_u32(bytes, raw + 0X2C, 0X1040);   // name RVA
    put_u16(bytes, raw + 0X30, 0);        // ordinal index
    const char symbol[] = "my_export";
    for (size_t i = 0; i < 9; ++i)
        bytes[raw + 0X40 + i] = static_cast<uint8_t>(symbol[i]);
    return bytes;
}

// A minimal PE32 (0x10B, 32-bit) image with the same shape as make_pe(): the
// 32-bit optional header stores ImageBase at +28 and the data directories at
// +96, so this exercises the non-PE32+ layout branch.
::std::vector<uint8_t> make_pe32() {
    std::vector<uint8_t> bytes(0X208, 0);
    bytes[0] = 'M';
    bytes[1] = 'Z';
    put_u32(bytes, 0X3C, 0X40);   // e_lfanew

    const size_t nt = 0X40;
    bytes[nt] = 'P';
    bytes[nt + 1] = 'E';

    const size_t coff = nt + 4;
    put_u16(bytes, coff + 0, 0X014C);   // Machine = i386
    put_u16(bytes, coff + 2, 1);        // NumberOfSections
    put_u16(bytes, coff + 16, 224);     // SizeOfOptionalHeader (PE32)

    const size_t optional = coff + 20;
    put_u16(bytes, optional + 0, 0X10B);         // PE32
    put_u32(bytes, optional + 28, 0X00400000);   // ImageBase (u32 in PE32)

    const size_t sect = optional + 224;
    const char name[] = ".abix";
    for (size_t i = 0; i < 5; ++i)
        bytes[sect + i] = static_cast<uint8_t>(name[i]);
    put_u32(bytes, sect + 8, 8);         // VirtualSize
    put_u32(bytes, sect + 12, 0X1000);   // VirtualAddress
    put_u32(bytes, sect + 16, 8);        // SizeOfRawData
    put_u32(bytes, sect + 20, 0X200);    // PointerToRawData

    const char payload[] = {'A', 'B', 'I', 'X', 'D', 'A', 'T', 'A'};
    for (size_t i = 0; i < 8; ++i)
        bytes[0X200 + i] = static_cast<uint8_t>(payload[i]);
    return bytes;
}

// A PE whose e_lfanew points at the last four bytes: the `PE\0\0` signature fits
// but the 20-byte COFF file header does not. `is_pe` accepts it, so the parser
// must reject it before reading the header fields (guards against a
// heap-buffer-overflow on truncated input).
::std::vector<uint8_t> make_truncated_pe() {
    std::vector<uint8_t> bytes(0X44, 0);
    bytes[0] = 'M';
    bytes[1] = 'Z';
    put_u32(bytes, 0X3C, 0X40);   // signature fits, COFF header does not
    bytes[0X40] = 'P';
    bytes[0X41] = 'E';
    return bytes;
}

// A scratch buffer of `size` bytes that ends exactly at a page boundary whose next
// page is inaccessible: any read past `size()` faults instead of quietly returning
// neighbouring bytes. That is what makes "the parser must not read the fields of a
// truncated header" testable without a sanitizer (ASan is not linkable on the
// MinGW toolchain this project also builds with).
class GuardedBuffer {
public:
    explicit GuardedBuffer(size_t size)
        : _size(size) {
#if defined(_WIN32)
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        _page = info.dwPageSize;
#else
        _page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
#endif
        _span = ((size + _page - 1) / _page + 1) * _page;
#if defined(_WIN32)
        _base = static_cast<uint8_t *>(VirtualAlloc(nullptr, _span, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (_base) {
            DWORD previous = 0;
            if (!VirtualProtect(_base + _span - _page, _page, PAGE_NOACCESS, &previous)) {
                VirtualFree(_base, 0, MEM_RELEASE);
                _base = nullptr;
            }
        }
#else
        void *mapped = mmap(nullptr, _span, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        _base = (mapped == MAP_FAILED) ? nullptr : static_cast<uint8_t *>(mapped);
        if (_base && mprotect(_base + _span - _page, _page, PROT_NONE) != 0) {
            munmap(_base, _span);
            _base = nullptr;
        }
#endif
        if (_base) _data = _base + (_span - _page - size);
    }
    ~GuardedBuffer() {
        if (!_base) return;
#if defined(_WIN32)
        VirtualFree(_base, 0, MEM_RELEASE);
#else
        munmap(_base, _span);
#endif
    }
    GuardedBuffer(const GuardedBuffer &) = delete;
    GuardedBuffer &operator=(const GuardedBuffer &) = delete;

    uint8_t *data() const noexcept { return _data; }
    size_t size() const noexcept { return _size; }
    bool valid() const noexcept { return _data != nullptr; }

private:
    uint8_t *_base = nullptr;
    uint8_t *_data = nullptr;
    size_t _size = 0;
    size_t _page = 0;
    size_t _span = 0;
};

}   // namespace

UTest case_8472{"39.binary image reads a PE region", tag{"[binary]"}, [] {
                    auto bytes = make_pe();
                    BinaryImage image;
                    Text error;
                    expect(fatal(static_cast<bool>(parse_binary_image(bytes.data(), bytes.size(), image, error))));

                    expect(static_cast<bool>(image.format() == Format::PE));
                    expect(static_cast<bool>(image.os() == OperatingSystem::WINDOWS));
                    expect(static_cast<bool>(image.architecture() == Architecture::X86_64));
                    expect(static_cast<bool>(image.pointer_size() == 8));
                    expect(static_cast<bool>(image.image_base() == 0X140000000ULL));

                    expect(fatal(static_cast<bool>(image.sections().size() == 1)));
                    expect(static_cast<bool>(image.sections()[0].name == ".abix"));

                    const Section *region = image.find_region(".abix.metadata");
                    expect(fatal(static_cast<bool>(region != nullptr)));
                    expect(static_cast<bool>(region->file_offset == 0X200));
                    expect(static_cast<bool>(region->file_size == 8));

                    skl::mics::utils::vector<uint8_t> content{skl::mics::utils::vector_empty};
                    expect(fatal(static_cast<bool>(image.read_region(".abix.metadata", content, error))));
                    expect(fatal(static_cast<bool>(content.size() == 8)));
                    expect(static_cast<bool>(
                        std::string(reinterpret_cast<const char *>(content.data()), content.size()) == "ABIXDATA"));

                    // A missing region is reported, not silently empty.
                    expect(static_cast<bool>(!(image.read_region(".abix.names", content, error))));
                    expect(static_cast<bool>(error.contains("not found")));
                }};

UTest case_9626{"40.native section names map per format", tag{"[binary]"}, [] {
                    expect(static_cast<bool>(native_section_name(Format::ELF, ".abix.metadata") == ".abix.metadata"));
                    expect(
                        static_cast<bool>(native_section_name(Format::MACHO, ".abix.metadata") == "__abix_metadata"));
                    expect(static_cast<bool>(native_section_name(Format::MACHO, ".abix.names") == "__abix_names"));
                    expect(static_cast<bool>(native_section_name(Format::PE, ".abix.metadata") == ".abix"));
                    expect(static_cast<bool>(native_section_name(Format::PE, ".abix.names") == ".abix.n"));
                    expect(static_cast<bool>(native_section_name(Format::PE, ".text") == ".text"));
                }};

UTest case_10153{"41.binary image reads a PE export table", tag{"[binary]"}, [] {
                     auto bytes = make_pe_with_export();
                     BinaryImage image;
                     Text error;
                     expect(fatal(static_cast<bool>(parse_binary_image(bytes.data(), bytes.size(), image, error))));

                     expect(fatal(static_cast<bool>(image.exports().size() == 1)));
                     const auto *record = image.find_export("my_export");
                     expect(fatal(static_cast<bool>(record != nullptr)));
                     expect(static_cast<bool>(record->address == 0X140002000ULL));
                     expect(static_cast<bool>(record->ordinal == 1));
                     expect(static_cast<bool>(image.find_export("absent") == nullptr));
                 }};

UTest case_10639{"42.binary image reads a PE32 region", tag{"[binary]"}, [] {
                     auto bytes = make_pe32();
                     BinaryImage image;
                     Text error;
                     expect(fatal(static_cast<bool>(parse_binary_image(bytes.data(), bytes.size(), image, error))));

                     expect(static_cast<bool>(image.format() == Format::PE));
                     expect(static_cast<bool>(image.os() == OperatingSystem::WINDOWS));
                     expect(static_cast<bool>(image.architecture() == Architecture::X86));
                     expect(static_cast<bool>(image.pointer_size() == 4));
                     expect(static_cast<bool>(image.image_base() == 0X00400000ULL));

                     expect(fatal(static_cast<bool>(image.sections().size() == 1)));
                     expect(static_cast<bool>(image.sections()[0].name == ".abix"));

                     const Section *region = image.find_region(".abix.metadata");
                     expect(fatal(static_cast<bool>(region != nullptr)));
                     expect(static_cast<bool>(region->file_offset == 0X200));
                     expect(static_cast<bool>(region->file_size == 8));

                     skl::mics::utils::vector<uint8_t> content{skl::mics::utils::vector_empty};
                     expect(fatal(static_cast<bool>(image.read_region(".abix.metadata", content, error))));
                     expect(static_cast<bool>(
                         std::string(reinterpret_cast<const char *>(content.data()), content.size()) == "ABIXDATA"));
                 }};

UTest case_11594{"43.binary image rejects a truncated PE header", tag{"[binary]"}, [] {
                     auto bytes = make_truncated_pe();
                     // The signature is present, so detection succeeds...
                     expect(static_cast<bool>(skl::abix::binary::is_pe(bytes.data(), bytes.size())));

                     // ...but the COFF file header does not fit, so parsing must fail cleanly
                     // instead of reading past the end of the buffer.
                     BinaryImage image;
                     Text error;
                     expect(static_cast<bool>(!(parse_binary_image(bytes.data(), bytes.size(), image, error))));
                     expect(static_cast<bool>(error == "truncated PE header"));
                 }};

// Test 43 covers one shortfall value and checks the *result*. This one covers every
// shortfall of the 20-byte COFF file header and checks that the read does not happen
// at all: the image ends at an inaccessible page, so a parser that reads Machine /
// NumberOfSections / SizeOfOptionalHeader before bounds-checking them faults here
// rather than passing on whatever preceded the buffer (which is how the original
// heap-buffer-overflow stayed invisible in a normal build).
UTest case_12606{"44.binary image never reads past a truncated PE header", tag{"[binary]"}, [] {
                     constexpr size_t SIZE = 128;   // >= 0x40, the minimum is_pe() looks at
                     for (size_t tail = 0; tail < 20; ++tail) {
                         GuardedBuffer bytes(SIZE);
                         expect(fatal(static_cast<bool>(bytes.valid())));
                         memset(bytes.data(), 0, SIZE);
                         bytes.data()[0] = 'M';
                         bytes.data()[1] = 'Z';
                         // Put the `PE\0\0` signature so that exactly `tail` bytes remain, i.e. the
                         // signature fits but the COFF file header that follows is cut short.
                         const uint32_t e_lfanew = static_cast<uint32_t>(SIZE - 4 - tail);
                         for (int i = 0; i < 4; ++i)
                             bytes.data()[0X3C + i] = static_cast<uint8_t>(e_lfanew >> (8 * i));
                         bytes.data()[e_lfanew + 0] = 'P';
                         bytes.data()[e_lfanew + 1] = 'E';

                         (void)0 /* INFO: "bytes after the PE signature: " << tail */;
                         expect(static_cast<bool>(skl::abix::binary::is_pe(bytes.data(), SIZE)));

                         BinaryImage image;
                         Text error;
                         expect(static_cast<bool>(!(parse_binary_image(bytes.data(), SIZE, image, error))));
                         expect(static_cast<bool>(error == "truncated PE header"));
                     }
                 }};
