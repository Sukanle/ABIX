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
#ifndef SKL_ABIX_STD_STRING_H
#define SKL_ABIX_STD_STRING_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/STD/Layout.h"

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

#ifdef __cplusplus
namespace abix_std {

enum class Encoding : uint32_t {
    utf8 = 0,
    utf16le = 1,
    utf16be = 2,
    utf32le = 3,
    utf32be = 4,
    ascii = 5,
    cp1252 = 6,
    gbk = 7,       // cp936; not GB18030
    big5 = 8,      // cp950; not Big5-HKSCS
    cp932 = 9,     // Windows-31J
    euc_jp = 10,   // EUC-JP; not cp51932
    cp949 = 11,    // UHC
    bytes = 12,    // opaque, no typed view
};

constexpr uint32_t encoding_unit_width(Encoding encoding) noexcept {
    switch (encoding) {
        case Encoding::utf16le:
        case Encoding::utf16be: return 2;
        case Encoding::utf32le:
        case Encoding::utf32be: return 4;
        case Encoding::utf8:
        case Encoding::ascii:
        case Encoding::cp1252:
        case Encoding::gbk:
        case Encoding::big5:
        case Encoding::cp932:
        case Encoding::euc_jp:
        case Encoding::cp949:
        case Encoding::bytes:   return 1;
    }
    return 0;   // unknown value: fail closed at the caller
}

template<class CodeUnit>
struct abix_str {
    const CodeUnit *data;
    uint64_t len;        // code units
    uint32_t encoding;   // abix_encoding value
    uint32_t flags;      // bit 0: nul_terminated; bits 1..31 must be 0
};

template<class CodeUnit>
constexpr std::size_t abix_str_len_offset() noexcept {
    return abix_std::detail::align_up(sizeof(CodeUnit *), alignof(uint64_t));
}

template<class CodeUnit>
constexpr std::size_t abix_str_encoding_offset() noexcept {
    return abix_std::detail::align_up(abix_str_len_offset<CodeUnit>() + sizeof(uint64_t), alignof(uint32_t));
}

template<class CodeUnit>
constexpr std::size_t abix_str_flags_offset() noexcept {
    return abix_str_encoding_offset<CodeUnit>() + sizeof(uint32_t);
}

template<class CodeUnit>
constexpr std::size_t abix_str_alignment() noexcept {
    return abix_std::detail::max_align(
        abix_std::detail::max_align(alignof(CodeUnit *), alignof(uint64_t)), alignof(uint32_t));
}

template<class CodeUnit>
constexpr std::size_t abix_str_size() noexcept {
    return abix_std::detail::align_up(
        abix_str_flags_offset<CodeUnit>() + sizeof(uint32_t), abix_str_alignment<CodeUnit>());
}

}   // namespace abix_std
#endif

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

#ifdef __cplusplus
static_assert(static_cast<uint32_t>(abix_std::Encoding::utf8) == ABIX_ENCODING_UTF8, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::utf16le) == ABIX_ENCODING_UTF16LE, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::utf16be) == ABIX_ENCODING_UTF16BE, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::utf32le) == ABIX_ENCODING_UTF32LE, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::utf32be) == ABIX_ENCODING_UTF32BE, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::ascii) == ABIX_ENCODING_ASCII, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::cp1252) == ABIX_ENCODING_CP1252, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::gbk) == ABIX_ENCODING_GBK, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::big5) == ABIX_ENCODING_BIG5, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::cp932) == ABIX_ENCODING_CP932, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::euc_jp) == ABIX_ENCODING_EUC_JP, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::cp949) == ABIX_ENCODING_CP949, "encoding value drift");
static_assert(static_cast<uint32_t>(abix_std::Encoding::bytes) == ABIX_ENCODING_BYTES, "encoding value drift");
#endif

// Dynamic width types.  In C++ they reuse the template; in C they are distinct
// structs with the identical layout.
#ifdef __cplusplus
typedef abix_std::abix_str<char> abix_str8;
typedef abix_std::abix_str<uint16_t> abix_str16;
typedef abix_std::abix_str<uint32_t> abix_str32;
#else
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
#endif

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

// Transitional alias.  It names the dynamic view, not the typed view: old code
// keeps compiling with a runtime encoding field.  New code uses
// abix_text_utf8 or abix_std::text<Encoding::utf8>.
typedef abix_str8 abix_str_utf8;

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

namespace abix_std {
namespace detail {

template<Encoding E>
struct encoding_traits;

#  define ABIX_STR_ENCODING_TRAITS(enc, unit, view_t, storage_t) \
      template<>                                                 \
      struct encoding_traits<Encoding::enc> {                    \
          using code_unit = unit;                                \
          using view_type = view_t;                              \
          using storage_type = storage_t;                        \
      }

ABIX_STR_ENCODING_TRAITS(utf8, char, abix_str8, abix_text_utf8);
ABIX_STR_ENCODING_TRAITS(utf16le, uint16_t, abix_str16, abix_text_utf16le);
ABIX_STR_ENCODING_TRAITS(utf16be, uint16_t, abix_str16, abix_text_utf16be);
ABIX_STR_ENCODING_TRAITS(utf32le, uint32_t, abix_str32, abix_text_utf32le);
ABIX_STR_ENCODING_TRAITS(utf32be, uint32_t, abix_str32, abix_text_utf32be);
ABIX_STR_ENCODING_TRAITS(ascii, char, abix_str8, abix_text_ascii);
ABIX_STR_ENCODING_TRAITS(cp1252, char, abix_str8, abix_text_cp1252);
ABIX_STR_ENCODING_TRAITS(gbk, char, abix_str8, abix_text_gbk);
ABIX_STR_ENCODING_TRAITS(big5, char, abix_str8, abix_text_big5);
ABIX_STR_ENCODING_TRAITS(cp932, char, abix_str8, abix_text_cp932);
ABIX_STR_ENCODING_TRAITS(euc_jp, char, abix_str8, abix_text_euc_jp);
ABIX_STR_ENCODING_TRAITS(cp949, char, abix_str8, abix_text_cp949);
// Encoding::bytes intentionally has no trait: bytes is not text.

#  undef ABIX_STR_ENCODING_TRAITS

template<class View>
constexpr bool string_view_valid(const View &value, uint32_t expected_encoding) noexcept {
    if (expected_encoding > static_cast<uint32_t>(Encoding::bytes)) return false;
    if (value.encoding != expected_encoding) return false;
    if (value.flags & ~static_cast<uint32_t>(ABIX_STR_FLAG_NUL_TERMINATED)) return false;
    if (value.len == 0) return value.data == nullptr && value.flags == 0;
    return value.data != nullptr;
}

}   // namespace detail

// C++ typed view.  There is deliberately no constructor from view_type: a
// view is either checked through try_from or explicitly trusted through
// from_checked.  The default constructor writes the correct encoding tag, so a
// default text<gbk> is a valid empty GBK value, not an UTF-8-tagged GBK.
template<Encoding E>
class text {
    using traits = detail::encoding_traits<E>;

public:
    using code_unit = typename traits::code_unit;
    using view_type = typename traits::view_type;
    using storage_type = typename traits::storage_type;

    static constexpr Encoding encoding = E;
    static constexpr uint32_t unit_width = encoding_unit_width(E);

    static_assert(sizeof(code_unit) == unit_width, "text<E> code unit width mismatch");
    static_assert(sizeof(view_type) == sizeof(storage_type), "text<E> storage layout mismatch");
    static_assert(
        offsetof(view_type, encoding) == offsetof(storage_type, encoding), "text<E> encoding offset mismatch");

    text() noexcept {
        value_.data = nullptr;
        value_.len = 0;
        value_.encoding = static_cast<uint32_t>(E);
        value_.flags = 0;
    }

    // Checked construction from an untrusted view.  The view must be in the
    // canonical form; normalise a non-null/zero-length view first.
    ABIX_STR_NODISCARD static bool try_from(view_type value, text &out) noexcept {
        if (!detail::string_view_valid(value, static_cast<uint32_t>(E))) return false;
        out.value_ = value;
        return true;
    }

    // Unchecked bridge for generated code that has already checked the value.
    // The name is the contract: this is not a validating constructor.
    ABIX_STR_NODISCARD static text from_checked(view_type value) noexcept {
        text out;
        out.value_ = value;
        return out;
    }

    ABIX_STR_NODISCARD bool valid() const noexcept {
        return detail::string_view_valid(value_, static_cast<uint32_t>(E));
    }
    ABIX_STR_NODISCARD view_type view() const noexcept { return value_; }

    ABIX_STR_NODISCARD storage_type to_abi() const noexcept {
        assert(valid());
        storage_type out;
        out.data = value_.data;
        out.len = value_.len;
        out.encoding = value_.encoding;
        out.flags = value_.flags;
        return out;
    }

    ABIX_STR_NODISCARD const code_unit *data() const noexcept { return value_.data; }
    ABIX_STR_NODISCARD uint64_t size() const noexcept { return value_.len; }
    ABIX_STR_NODISCARD bool empty() const noexcept { return value_.len == 0; }
    ABIX_STR_NODISCARD bool nul_terminated() const noexcept {
        return (value_.flags & ABIX_STR_FLAG_NUL_TERMINATED) != 0;
    }

private:
    view_type value_{};
};

}   // namespace abix_std
#endif

#endif
