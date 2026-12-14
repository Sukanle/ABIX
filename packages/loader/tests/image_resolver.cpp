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
#include "SKL/ABIX/CABI/Loader.h"

export module skl.abix.test.loader_tests_image_resolver;

import std.compat;
import skl.abix.loader;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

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

void put_text(Bytes &bytes, size_t offset, const char *text) {
    for (size_t i = 0; text[i] != '\0'; ++i)
        bytes[offset + i] = static_cast<uint8_t>(text[i]);
}

void put_dynamic(Bytes &bytes, size_t offset, int64_t tag, uint64_t value) {
    put64(bytes, offset, static_cast<uint64_t>(tag));
    put64(bytes, offset + 8, value);
}

Bytes make_elf() {
    Bytes bytes(0X2000, 0);
    bytes[0] = 0X7F;
    bytes[1] = 'E';
    bytes[2] = 'L';
    bytes[3] = 'F';
    bytes[4] = 2;             // ELFCLASS64
    bytes[5] = 1;             // ELFDATA2LSB
    bytes[6] = 1;             // EV_CURRENT
    put16(bytes, 16, 3);      // ET_DYN
    put16(bytes, 18, 0X3E);   // EM_X86_64
    put32(bytes, 20, 1);      // EV_CURRENT
    put64(bytes, 32, 0X40);   // e_phoff
    put16(bytes, 54, 56);     // e_phentsize
    put16(bytes, 56, 2);      // e_phnum

    // PT_LOAD at 0, PT_DYNAMIC at 0x78.
    put32(bytes, 0X40, 1);
    put32(bytes, 0X44, 5);
    put64(bytes, 0X48, 0);
    put64(bytes, 0X50, 0);
    put64(bytes, 0X58, 0X1000);
    put64(bytes, 0X60, 0X1000);

    put32(bytes, 0X78, 2);
    put32(bytes, 0X7C, 6);
    put64(bytes, 0X80, 0X200);
    put64(bytes, 0X88, 0X200);
    put64(bytes, 0X90, 0X50);
    put64(bytes, 0X98, 0X50);

    put_dynamic(bytes, 0X200, 4, 0X300);    // DT_HASH
    put_dynamic(bytes, 0X210, 5, 0X400);    // DT_STRTAB
    put_dynamic(bytes, 0X220, 6, 0X500);    // DT_SYMTAB
    put_dynamic(bytes, 0X230, 10, 0X100);   // DT_STRSZ
    put_dynamic(bytes, 0X240, 0, 0);        // DT_NULL

    // DT_HASH: nbucket=1, nchain=2.
    put32(bytes, 0X300, 1);
    put32(bytes, 0X304, 2);
    put32(bytes, 0X308, 1);   // bucket[0]
    put32(bytes, 0X30C, 0);   // chain[0]
    put32(bytes, 0X310, 0);   // chain[1]

    put_text(bytes, 0X401, "target");

    // Elf64_Sym[1]: st_name=1, st_info=GLOBAL|FUNC, st_shndx=1, st_value=0x600.
    put32(bytes, 0X500 + 24, 1);
    bytes[0X500 + 24 + 4] = 0X12;
    put16(bytes, 0X500 + 24 + 6, 1);
    put64(bytes, 0X500 + 24 + 8, 0X600);
    return bytes;
}

Bytes make_pe() {
    Bytes bytes(0X2000, 0);
    put16(bytes, 0, 0X5A4D);            // MZ
    put32(bytes, 0X3C, 0X80);           // e_lfanew
    put32(bytes, 0X80, 0X00004550U);    // PE\0\0
    put16(bytes, 0X84, 0X8664);         // machine
    put16(bytes, 0X86, 1);              // number of sections
    put16(bytes, 0X94, 0XF0);           // size of optional header
    put16(bytes, 0X98, 0X20B);          // PE32+
    put32(bytes, 0X98 + 112, 0X1000);   // export directory RVA

    put32(bytes, 0X1000 + 24, 1);        // NumberOfNames
    put32(bytes, 0X1000 + 28, 0X1040);   // AddressOfFunctions
    put32(bytes, 0X1000 + 32, 0X1050);   // AddressOfNames
    put32(bytes, 0X1000 + 36, 0X1060);   // AddressOfNameOrdinals
    put32(bytes, 0X1040, 0X1100);        // function RVA
    put32(bytes, 0X1050, 0X1070);        // name RVA
    put16(bytes, 0X1060, 0);             // ordinal
    put_text(bytes, 0X1070, "target");
    return bytes;
}

Bytes make_macho() {
    Bytes bytes(0X2000, 0);
    put32(bytes, 0, 0XFEEDFACFU);   // MH_MAGIC_64
    put32(bytes, 16, 2);            // ncmds
    put32(bytes, 20, 96);           // sizeofcmds

    put32(bytes, 0X20, 0X19);   // LC_SEGMENT_64
    put32(bytes, 0X24, 72);
    put_text(bytes, 0X28, "__TEXT");
    put64(bytes, 0X38, 0);        // vmaddr
    put64(bytes, 0X40, 0X1000);   // vmsize
    put64(bytes, 0X48, 0);        // fileoff
    put64(bytes, 0X50, 0X1000);   // filesize

    put32(bytes, 0X68, 2);   // LC_SYMTAB
    put32(bytes, 0X6C, 24);
    put32(bytes, 0X70, 0X200);   // symoff
    put32(bytes, 0X74, 2);       // nsyms
    put32(bytes, 0X78, 0X300);   // stroff
    put32(bytes, 0X7C, 0X20);    // strsize

    put32(bytes, 0X200 + 16, 1);    // n_strx of symbol 1
    bytes[0X200 + 16 + 4] = 0X0F;   // N_SECT | N_EXT
    bytes[0X200 + 16 + 5] = 1;      // n_sect
    put64(bytes, 0X200 + 16 + 8, 0X400);

    put_text(bytes, 0X301, "target");
    return bytes;
}

}   // namespace

UTest image_resolver_elf{"ImageResolver reads an ELF dynsym table", tag{"[loader][image]"}, [] {
                             const Bytes image = make_elf();
                             const skl::abix::loader::ImageResolver resolver(image.data(), image.size());
                             expect(fatal(static_cast<bool>(resolver.valid())));
                             expect(static_cast<bool>(resolver.resolve("target") == image.data() + 0X600));
                             expect(static_cast<bool>(resolver.resolve("missing") == nullptr));

                             const abix_symbol_resolver *c_abi = resolver.as_c_abi();
                             expect(fatal(static_cast<bool>(c_abi != nullptr)));
                             void *fn = nullptr;
                             expect(
                                 static_cast<bool>(c_abi->resolve(c_abi->ctx, nullptr, "target", &fn) == ABIX_SUCCESS));
                             expect(static_cast<bool>(fn == image.data() + 0X600));
                         }};

UTest image_resolver_pe{"ImageResolver reads a PE export directory", tag{"[loader][image]"}, [] {
                            const Bytes image = make_pe();
                            const skl::abix::loader::ImageResolver resolver(image.data(), image.size());
                            expect(fatal(static_cast<bool>(resolver.valid())));
                            expect(static_cast<bool>(resolver.resolve("target") == image.data() + 0X1100));
                            expect(static_cast<bool>(resolver.resolve("missing") == nullptr));
                        }};

UTest image_resolver_macho{"ImageResolver reads a Mach-O symbol table", tag{"[loader][image]"}, [] {
                               const Bytes image = make_macho();
                               const skl::abix::loader::ImageResolver resolver(image.data(), image.size());
                               expect(fatal(static_cast<bool>(resolver.valid())));
                               expect(static_cast<bool>(resolver.resolve("target") == image.data() + 0X400));
                               expect(static_cast<bool>(resolver.resolve("missing") == nullptr));
                           }};

UTest image_resolver_bounds{"ImageResolver rejects truncated or foreign images", tag{"[loader][image]"}, [] {
                                const Bytes image = make_elf();
                                const skl::abix::loader::ImageResolver truncated(image.data(), 16);
                                expect(static_cast<bool>(!truncated.valid() || truncated.resolve("target") == nullptr));

                                Bytes foreign(0X100, 0);
                                const skl::abix::loader::ImageResolver unknown(foreign.data(), foreign.size());
                                expect(static_cast<bool>(unknown.resolve("target") == nullptr));
                            }};
