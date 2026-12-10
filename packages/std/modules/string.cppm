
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
#include <assert.h>
#include "SKL/ABIX/CABI/STD/String.h"

export module skl.abix.std:string;
import std.compat;
import :layout;

// C++ views over the canonical C records in SKL/ABIX/CABI/STD/String.h.
// `abix_str8/16/32` are the C structs; `skl::abix::std::abix_str<T>` is a
// separate layout template with the identical layout.
export namespace skl::abix::std {

enum class Encoding : uint32_t {
    UTF8 = 0,
    UTF16LE = 1,
    UTF16BE = 2,
    UTF32LE = 3,
    UTF32BE = 4,
    ASCII = 5,
    CP1252 = 6,
    GBK = 7,       // cp936; not GB18030
    BIG5 = 8,      // cp950; not Big5-HKSCS
    CP932 = 9,     // Windows-31J
    EUC_JP = 10,   // EUC-JP; not cp51932
    CP949 = 11,    // UHC
    BYTES = 12,    // opaque, no typed view
};

constexpr uint32_t encoding_unit_width(Encoding encoding) noexcept {
    switch (encoding) {
        case Encoding::UTF16LE:
        case Encoding::UTF16BE: return 2;
        case Encoding::UTF32LE:
        case Encoding::UTF32BE: return 4;
        case Encoding::UTF8:
        case Encoding::ASCII:
        case Encoding::CP1252:
        case Encoding::GBK:
        case Encoding::BIG5:
        case Encoding::CP932:
        case Encoding::EUC_JP:
        case Encoding::CP949:
        case Encoding::BYTES:   return 1;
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
constexpr size_t abix_str_len_offset() noexcept {
    return skl::abix::std::align_up(sizeof(CodeUnit *), alignof(uint64_t));
}

template<class CodeUnit>
constexpr size_t abix_str_encoding_offset() noexcept {
    return skl::abix::std::align_up(abix_str_len_offset<CodeUnit>() + sizeof(uint64_t), alignof(uint32_t));
}

template<class CodeUnit>
constexpr size_t abix_str_flags_offset() noexcept {
    return abix_str_encoding_offset<CodeUnit>() + sizeof(uint32_t);
}

template<class CodeUnit>
constexpr size_t abix_str_alignment() noexcept {
    return skl::abix::std::max_align(
        skl::abix::std::max_align(alignof(CodeUnit *), alignof(uint64_t)), alignof(uint32_t));
}

template<class CodeUnit>
constexpr size_t abix_str_size() noexcept {
    return skl::abix::std::align_up(
        abix_str_flags_offset<CodeUnit>() + sizeof(uint32_t), abix_str_alignment<CodeUnit>());
}

}   // namespace skl::abix::std

namespace skl::abix::std::detail {

using skl::abix::std::Encoding;

template<Encoding E>
struct encoding_traits;

#define ABIX_STR_ENCODING_TRAITS(enc, unit, view_t, storage_t) \
    template<>                                                 \
    struct encoding_traits<Encoding::enc> {                    \
        using code_unit = unit;                                \
        using view_type = view_t;                              \
        using storage_type = storage_t;                        \
    }

ABIX_STR_ENCODING_TRAITS(UTF8, char, abix_str8, abix_text_utf8);
ABIX_STR_ENCODING_TRAITS(UTF16LE, uint16_t, abix_str16, abix_text_utf16le);
ABIX_STR_ENCODING_TRAITS(UTF16BE, uint16_t, abix_str16, abix_text_utf16be);
ABIX_STR_ENCODING_TRAITS(UTF32LE, uint32_t, abix_str32, abix_text_utf32le);
ABIX_STR_ENCODING_TRAITS(UTF32BE, uint32_t, abix_str32, abix_text_utf32be);
ABIX_STR_ENCODING_TRAITS(ASCII, char, abix_str8, abix_text_ascii);
ABIX_STR_ENCODING_TRAITS(CP1252, char, abix_str8, abix_text_cp1252);
ABIX_STR_ENCODING_TRAITS(GBK, char, abix_str8, abix_text_gbk);
ABIX_STR_ENCODING_TRAITS(BIG5, char, abix_str8, abix_text_big5);
ABIX_STR_ENCODING_TRAITS(CP932, char, abix_str8, abix_text_cp932);
ABIX_STR_ENCODING_TRAITS(EUC_JP, char, abix_str8, abix_text_euc_jp);
ABIX_STR_ENCODING_TRAITS(CP949, char, abix_str8, abix_text_cp949);
// Encoding::bytes intentionally has no trait: bytes is not text.

#undef ABIX_STR_ENCODING_TRAITS

template<class View>
constexpr bool string_view_valid(const View &value, uint32_t expected_encoding) noexcept {
    if (expected_encoding > static_cast<uint32_t>(Encoding::BYTES)) return false;
    if (value.encoding != expected_encoding) return false;
    if (value.flags & ~static_cast<uint32_t>(ABIX_STR_FLAG_NUL_TERMINATED)) return false;
    if (value.len == 0) return value.data == nullptr && value.flags == 0;
    return value.data != nullptr;
}

}   // namespace skl::abix::std::detail

export namespace skl::abix::std {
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
    [[nodiscard]] static bool try_from(view_type value, text &out) noexcept {
        if (!detail::string_view_valid(value, static_cast<uint32_t>(E))) return false;
        out.value_ = value;
        return true;
    }

    // Unchecked bridge for generated code that has already checked the value.
    // The name is the contract: this is not a validating constructor.
    [[nodiscard]] static text from_checked(view_type value) noexcept {
        text out;
        out.value_ = value;
        return out;
    }

    [[nodiscard]] bool valid() const noexcept { return detail::string_view_valid(value_, static_cast<uint32_t>(E)); }
    [[nodiscard]] view_type view() const noexcept { return value_; }

    [[nodiscard]] storage_type to_abi() const noexcept {
        assert(valid());
        storage_type out;
        out.data = value_.data;
        out.len = value_.len;
        out.encoding = value_.encoding;
        out.flags = value_.flags;
        return out;
    }

    [[nodiscard]] const code_unit *data() const noexcept { return value_.data; }
    [[nodiscard]] uint64_t size() const noexcept { return value_.len; }
    [[nodiscard]] bool empty() const noexcept { return value_.len == 0; }
    [[nodiscard]] bool nul_terminated() const noexcept { return (value_.flags & ABIX_STR_FLAG_NUL_TERMINATED) != 0; }

private:
    view_type value_{};
};

}   // namespace skl::abix::std


static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::UTF8) == ABIX_ENCODING_UTF8, "encoding value drift");
static_assert(
    static_cast<uint32_t>(skl::abix::std::Encoding::UTF16LE) == ABIX_ENCODING_UTF16LE, "encoding value drift");
static_assert(
    static_cast<uint32_t>(skl::abix::std::Encoding::UTF16BE) == ABIX_ENCODING_UTF16BE, "encoding value drift");
static_assert(
    static_cast<uint32_t>(skl::abix::std::Encoding::UTF32LE) == ABIX_ENCODING_UTF32LE, "encoding value drift");
static_assert(
    static_cast<uint32_t>(skl::abix::std::Encoding::UTF32BE) == ABIX_ENCODING_UTF32BE, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::ASCII) == ABIX_ENCODING_ASCII, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::CP1252) == ABIX_ENCODING_CP1252, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::GBK) == ABIX_ENCODING_GBK, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::BIG5) == ABIX_ENCODING_BIG5, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::CP932) == ABIX_ENCODING_CP932, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::EUC_JP) == ABIX_ENCODING_EUC_JP, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::CP949) == ABIX_ENCODING_CP949, "encoding value drift");
static_assert(static_cast<uint32_t>(skl::abix::std::Encoding::BYTES) == ABIX_ENCODING_BYTES, "encoding value drift");

static_assert(sizeof(abix_str8) == sizeof(skl::abix::std::abix_str<char>),
    "abix_str8 must stay layout-compatible with skl::abix::std::abix_str<char>");
