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

#include "SKL/ABIX/CABI/STD/String.h"
#include "SKL/ABIX/STD/Layout.h"

// C++ views over the canonical C records in SKL/ABIX/CABI/STD/String.h.
// `abix_str8/16/32` are the C structs; `abix_std::abix_str<T>` is a
// separate layout template with the identical layout.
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

static_assert(sizeof(abix_str8) == sizeof(abix_std::abix_str<char>),
    "abix_str8 must stay layout-compatible with abix_std::abix_str<char>");
#endif

#endif /* SKL_ABIX_STD_STRING_H */
