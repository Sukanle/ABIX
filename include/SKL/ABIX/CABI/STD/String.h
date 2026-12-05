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
#ifndef SKL_ABIX_CABI_STD_STRING_H
#define SKL_ABIX_CABI_STD_STRING_H

#include <stddef.h>
#include <stdint.h>

/*
 * ABIX-STD string encoding freeze (0.4.0)
 *
 * Guarantee ladder:
 *   Rust / Zig generated bindings   unrepresentable (unsafe only)
 *   C++ abix_std::text<E>           checked construction and checked to_abi()
 *   C abix_text_<enc>               distinct pointer type + envelope check
 *   wire (abix_str8.encoding)       fail-closed
 *
 * 1. Encoding values 0..12:
 *      0 utf8       1 utf16le   2 utf16be   3 utf32le   4 utf32be
 *      5 ascii      6 cp1252    7 gbk       8 big5      9 cp932
 *     10 euc_jp    11 cp949    12 bytes
 *    Append only, never renumber.  The next value is 13.
 *    `gbk` is cp936, not GB18030.  `big5` is cp950, not Big5-HKSCS.
 *    `cp932` is Windows-31J.  `cp949` is UHC.  `cp1252` is Windows-1252.
 *    `euc_jp` is EUC-JP (JIS X 0208), not cp51932.
 *    `path` and OEM code pages are not encodings.
 *    `bytes` is a valid wire encoding but has no typed view: it is not text.
 *
 * 2. Width and encoding are separate dimensions:
 *      abix_str8/16/32       dynamic width view; encoding is a runtime value
 *      abix_text_<enc>       typed C view; distinct struct, same layout
 *      abix_std::text<E>     C++ typed view over abix_str8/16/32
 *
 * 3. len is measured in code units, never bytes.  It excludes the optional
 *    nul terminator.  For utf8/gbk/bytes the code unit is 8 bits.
 *
 * 4. Canonical empty value is { NULL, 0, encoding, 0 }.  `len == 0` requires
 *    `flags == 0`; a reader must not read `data[0]` for an empty value.
 *    try_from / _from_view require the canonical form.  Normalise first when
 *    accepting an untrusted non-null/zero-length view.
 *
 * 5. flags bit 0 is nul_terminated: data[len] == 0.  It may be set only when
 *    len > 0.  Bits 1..31 must be 0.  flags never participates in TypeID or
 *    LayoutHash.
 *
 * 6. Encoding participates in TypeID/signature identity; it does not
 *    participate in LayoutHash or CALL_ABI.
 *
 * Unknown encoding values are rejected by every envelope check.  A future
 * value (for example gb18030 = 13) must never be silently treated as 8-bit
 * text by an old reader.
 */

// C-visible encoding codes.  The C++ enum above uses the same values.
typedef enum abix_encoding {
    ABIX_ENCODING_UTF8 = 0,
    ABIX_ENCODING_UTF16LE = 1,
    ABIX_ENCODING_UTF16BE = 2,
    ABIX_ENCODING_UTF32LE = 3,
    ABIX_ENCODING_UTF32BE = 4,
    ABIX_ENCODING_ASCII = 5,
    ABIX_ENCODING_CP1252 = 6,
    ABIX_ENCODING_GBK = 7,
    ABIX_ENCODING_BIG5 = 8,
    ABIX_ENCODING_CP932 = 9,
    ABIX_ENCODING_EUC_JP = 10,
    ABIX_ENCODING_CP949 = 11,
    ABIX_ENCODING_BYTES = 12,
} abix_encoding;

// Canonical C records. The C++ layout template and the typed view
// class live in `SKL/ABIX/STD/String.h`, which includes this file.
typedef struct abix_str8 {
    const char *data;
    uint64_t len;
    uint32_t encoding;
    uint32_t flags;
} abix_str8;

typedef struct abix_str16 {
    const uint16_t *data;
    uint64_t len;
    uint32_t encoding;
    uint32_t flags;
} abix_str16;

typedef struct abix_str32 {
    const uint32_t *data;
    uint64_t len;
    uint32_t encoding;
    uint32_t flags;
} abix_str32;

#define ABIX_STR_FLAG_NUL_TERMINATED 1u

#ifdef __cplusplus
#  define ABIX_STR_STATIC_ASSERT(condition, message) static_assert(condition, message)
#  define ABIX_STR_ALIGNOF(type) alignof(type)
#  define ABIX_STR_NODISCARD [[nodiscard]]
#else
#  define ABIX_STR_STATIC_ASSERT(condition, message) _Static_assert(condition, message)
#  define ABIX_STR_ALIGNOF(type) _Alignof(type)
#  define ABIX_STR_NODISCARD
#endif

#define ABIX_STR_ALIGN_UP(value, alignment) (((value) + (alignment) - 1u) / (alignment) * (alignment))

// Typed C views.  `bytes` is intentionally absent: an opaque byte view has no
// text encoding and uses abix_str8 with encoding = bytes.
#define ABIX_STR_DEFINE_TEXT_8(name) \
    typedef struct name {            \
        const char *data;            \
        uint64_t len;                \
        uint32_t encoding;           \
        uint32_t flags;              \
    } name

#define ABIX_STR_DEFINE_TEXT_16(name) \
    typedef struct name {             \
        const uint16_t *data;         \
        uint64_t len;                 \
        uint32_t encoding;            \
        uint32_t flags;               \
    } name

#define ABIX_STR_DEFINE_TEXT_32(name) \
    typedef struct name {             \
        const uint32_t *data;         \
        uint64_t len;                 \
        uint32_t encoding;            \
        uint32_t flags;               \
    } name

ABIX_STR_DEFINE_TEXT_8(abix_text_utf8);
ABIX_STR_DEFINE_TEXT_8(abix_text_ascii);
ABIX_STR_DEFINE_TEXT_8(abix_text_cp1252);
ABIX_STR_DEFINE_TEXT_8(abix_text_gbk);
ABIX_STR_DEFINE_TEXT_8(abix_text_big5);
ABIX_STR_DEFINE_TEXT_8(abix_text_cp932);
ABIX_STR_DEFINE_TEXT_8(abix_text_euc_jp);
ABIX_STR_DEFINE_TEXT_8(abix_text_cp949);
ABIX_STR_DEFINE_TEXT_16(abix_text_utf16le);
ABIX_STR_DEFINE_TEXT_16(abix_text_utf16be);
ABIX_STR_DEFINE_TEXT_32(abix_text_utf32le);
ABIX_STR_DEFINE_TEXT_32(abix_text_utf32be);

// --- layout assertions -----------------------------------------------------

#define ABIX_STR_ASSERT_WIDTH_LAYOUT(name, unit)                                                                    \
    ABIX_STR_STATIC_ASSERT(offsetof(name, data) == 0, #name " data offset");                                        \
    ABIX_STR_STATIC_ASSERT(                                                                                         \
        offsetof(name, len) == ABIX_STR_ALIGN_UP(sizeof(void *), ABIX_STR_ALIGNOF(uint64_t)), #name " len offset"); \
    ABIX_STR_STATIC_ASSERT(                                                                                         \
        offsetof(name, encoding)                                                                                    \
            == ABIX_STR_ALIGN_UP(offsetof(name, len) + sizeof(uint64_t), ABIX_STR_ALIGNOF(uint32_t)),               \
        #name " encoding offset");                                                                                  \
    ABIX_STR_STATIC_ASSERT(                                                                                         \
        offsetof(name, flags) == offsetof(name, encoding) + sizeof(uint32_t), #name " flags offset");               \
    ABIX_STR_STATIC_ASSERT(                                                                                         \
        sizeof(name) == ABIX_STR_ALIGN_UP(offsetof(name, flags) + sizeof(uint32_t), ABIX_STR_ALIGNOF(name)),        \
        #name " size");                                                                                             \
    ABIX_STR_STATIC_ASSERT(sizeof(((name *)0)->data[0]) == sizeof(unit), #name " code unit width")

ABIX_STR_ASSERT_WIDTH_LAYOUT(abix_str8, char);
ABIX_STR_ASSERT_WIDTH_LAYOUT(abix_str16, uint16_t);
ABIX_STR_ASSERT_WIDTH_LAYOUT(abix_str32, uint32_t);

#if UINTPTR_MAX == UINT64_MAX
ABIX_STR_STATIC_ASSERT(sizeof(abix_str8) == 24, "64-bit abix_str8 must be 24 bytes");
ABIX_STR_STATIC_ASSERT(offsetof(abix_str8, encoding) == 16, "64-bit abix_str8.encoding must be at offset 16");
ABIX_STR_STATIC_ASSERT(sizeof(abix_str16) == 24, "64-bit abix_str16 must be 24 bytes");
ABIX_STR_STATIC_ASSERT(offsetof(abix_str16, encoding) == 16, "64-bit abix_str16.encoding must be at offset 16");
ABIX_STR_STATIC_ASSERT(sizeof(abix_str32) == 24, "64-bit abix_str32 must be 24 bytes");
ABIX_STR_STATIC_ASSERT(offsetof(abix_str32, encoding) == 16, "64-bit abix_str32.encoding must be at offset 16");
#endif

#define ABIX_STR_ASSERT_TEXT_LAYOUT(name, view)                                                            \
    ABIX_STR_STATIC_ASSERT(sizeof(name) == sizeof(view), #name " layout changed");                         \
    ABIX_STR_STATIC_ASSERT(offsetof(name, data) == offsetof(view, data), #name " layout changed");         \
    ABIX_STR_STATIC_ASSERT(offsetof(name, len) == offsetof(view, len), #name " layout changed");           \
    ABIX_STR_STATIC_ASSERT(offsetof(name, encoding) == offsetof(view, encoding), #name " layout changed"); \
    ABIX_STR_STATIC_ASSERT(offsetof(name, flags) == offsetof(view, flags), #name " layout changed")

ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_utf8, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_ascii, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_cp1252, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_gbk, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_big5, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_cp932, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_euc_jp, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_cp949, abix_str8);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_utf16le, abix_str16);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_utf16be, abix_str16);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_utf32le, abix_str32);
ABIX_STR_ASSERT_TEXT_LAYOUT(abix_text_utf32be, abix_str32);

// --- C envelope helpers ----------------------------------------------------

#ifdef __cplusplus
extern "C" {
#endif

static inline int abix_encoding_is_known(abix_encoding encoding) {
    return (uint32_t)encoding <= (uint32_t)ABIX_ENCODING_BYTES;
}

static inline uint32_t abix_encoding_unit_width(abix_encoding encoding) {
    switch (encoding) {
        case ABIX_ENCODING_UTF16LE:
        case ABIX_ENCODING_UTF16BE: return 2;
        case ABIX_ENCODING_UTF32LE:
        case ABIX_ENCODING_UTF32BE: return 4;
        case ABIX_ENCODING_UTF8:
        case ABIX_ENCODING_ASCII:
        case ABIX_ENCODING_CP1252:
        case ABIX_ENCODING_GBK:
        case ABIX_ENCODING_BIG5:
        case ABIX_ENCODING_CP932:
        case ABIX_ENCODING_EUC_JP:
        case ABIX_ENCODING_CP949:
        case ABIX_ENCODING_BYTES:   return 1;
    }
    return 0;   // unknown value: the caller must reject it
}

static inline int abix_str_fields_valid(
    const void *data, uint64_t len, uint32_t encoding, uint32_t flags, uint32_t expected_encoding) {
    if (!abix_encoding_is_known((abix_encoding)expected_encoding)) return 0;
    if (encoding != expected_encoding) return 0;
    if (flags & ~((uint32_t)ABIX_STR_FLAG_NUL_TERMINATED)) return 0;
    if (len == 0) return data == NULL && flags == 0;
    return data != NULL;
}

#define ABIX_STR_DEFINE_DYNAMIC_HELPERS(name)                                                             \
    static inline name name##_normalize(name value) {                                                     \
        if (value.len == 0) {                                                                             \
            value.data = NULL;                                                                            \
            value.flags = 0;                                                                              \
        }                                                                                                 \
        return value;                                                                                     \
    }                                                                                                     \
    ABIX_STR_NODISCARD static inline int name##_is_canonical(name value) {                                \
        return abix_str_fields_valid(value.data, value.len, value.encoding, value.flags, value.encoding); \
    }

ABIX_STR_DEFINE_DYNAMIC_HELPERS(abix_str8)
ABIX_STR_DEFINE_DYNAMIC_HELPERS(abix_str16)
ABIX_STR_DEFINE_DYNAMIC_HELPERS(abix_str32)

#define ABIX_STR_DEFINE_TEXT_HELPERS(name, expected, view_type)                                               \
    ABIX_STR_NODISCARD static inline int name##_envelope_valid(name value) {                                  \
        return abix_str_fields_valid(value.data, value.len, value.encoding, value.flags, (expected));         \
    }                                                                                                         \
    static inline view_type name##_to_view(name value) {                                                      \
        view_type out;                                                                                        \
        out.data = value.data;                                                                                \
        out.len = value.len;                                                                                  \
        out.encoding = value.encoding;                                                                        \
        out.flags = value.flags;                                                                              \
        return out;                                                                                           \
    }                                                                                                         \
    ABIX_STR_NODISCARD static inline int name##_from_view(view_type value, name *out) {                       \
        if (out == NULL) return 0;                                                                            \
        if (!abix_str_fields_valid(value.data, value.len, value.encoding, value.flags, (expected))) return 0; \
        out->data = value.data;                                                                               \
        out->len = value.len;                                                                                 \
        out->encoding = value.encoding;                                                                       \
        out->flags = value.flags;                                                                             \
        return 1;                                                                                             \
    }

#define ABIX_STR_DEFINE_TEXT_OPAQUE(name)                  \
    static inline abix_str8 name##_to_opaque(name value) { \
        abix_str8 out = name##_to_view(value);             \
        out.encoding = ABIX_ENCODING_BYTES;                \
        return out;                                        \
    }

ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_utf8, ABIX_ENCODING_UTF8, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_ascii, ABIX_ENCODING_ASCII, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_cp1252, ABIX_ENCODING_CP1252, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_gbk, ABIX_ENCODING_GBK, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_big5, ABIX_ENCODING_BIG5, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_cp932, ABIX_ENCODING_CP932, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_euc_jp, ABIX_ENCODING_EUC_JP, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_cp949, ABIX_ENCODING_CP949, abix_str8)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_utf16le, ABIX_ENCODING_UTF16LE, abix_str16)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_utf16be, ABIX_ENCODING_UTF16BE, abix_str16)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_utf32le, ABIX_ENCODING_UTF32LE, abix_str32)
ABIX_STR_DEFINE_TEXT_HELPERS(abix_text_utf32be, ABIX_ENCODING_UTF32BE, abix_str32)

ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_utf8)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_ascii)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_cp1252)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_gbk)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_big5)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_cp932)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_euc_jp)
ABIX_STR_DEFINE_TEXT_OPAQUE(abix_text_cp949)

#ifdef __cplusplus
}   // extern "C"
#endif

#endif /* SKL_ABIX_CABI_STD_STRING_H */
