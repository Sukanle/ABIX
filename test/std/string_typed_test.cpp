/*
 * M0 C++ typed-view probes.  The wire-lie cases are in the C test; these
 * cases cover the three holes found in the first draft:
 *   1. default text<gbk> must carry encoding = gbk;
 *   2. there must be no constructor from an untrusted view;
 *   3. an unknown encoding must be rejected by try_from.
 */
#include "SKL/ABIX/STD/String.h"

#include <cstdlib>
#include <cstdint>
#include <type_traits>

#define CHECK(condition)                \
    do {                                \
        if (!(condition)) std::abort(); \
    } while (0)

using text_gbk = abix_std::text<abix_std::Encoding::gbk>;
using text_utf16 = abix_std::text<abix_std::Encoding::utf16le>;
using text_utf32 = abix_std::text<abix_std::Encoding::utf32be>;

static_assert(sizeof(text_gbk) == sizeof(abix_str8), "text<gbk> layout");
static_assert(sizeof(text_utf16) == sizeof(abix_str16), "text<utf16le> layout");
static_assert(sizeof(text_utf32) == sizeof(abix_str32), "text<utf32be> layout");
static_assert(sizeof(text_utf16::code_unit) == 2, "utf16 code unit");
static_assert(sizeof(text_utf32::code_unit) == 4, "utf32 code unit");

/* Hole 2: no unchecked view constructor.  A caller must choose try_from or
 * the explicitly named from_checked. */
static_assert(!std::is_constructible<text_gbk, abix_str8>::value, "text must not be constructible from a view");
static_assert(!std::is_convertible<abix_str8, text_gbk>::value, "text must not be convertible from a view");

int main() {
    /* Hole 1: a default-constructed typed value is a valid empty value with
     * the right encoding tag, not an UTF-8-tagged GBK. */
    text_gbk empty;
    CHECK(empty.view().encoding == ABIX_ENCODING_GBK);
    CHECK(empty.valid());
    CHECK(empty.to_abi().encoding == ABIX_ENCODING_GBK);

    const char bytes[3] = {(char)0xD6, (char)0xD0, 0};

    abix_str8 utf8_view{bytes, 2, ABIX_ENCODING_UTF8, 0};
    text_gbk out;
    CHECK(!text_gbk::try_from(utf8_view, out));
    /* try_from leaves `out` unchanged on failure. */
    CHECK(out.view().encoding == ABIX_ENCODING_GBK);
    CHECK(out.empty());

    abix_str8 gbk_view{bytes, 2, ABIX_ENCODING_GBK, 0};
    CHECK(text_gbk::try_from(gbk_view, out));
    CHECK(out.valid());
    CHECK(out.to_abi().encoding == ABIX_ENCODING_GBK);

    /* Hole 3: unknown encoding is rejected by try_from, not treated as 8-bit
     * text. */
    abix_str8 unknown{bytes, 2, 999u, 0};
    CHECK(!text_gbk::try_from(unknown, out));

    /* Non-canonical empty is rejected by try_from; normalise first. */
    abix_str8 non_canonical_empty{bytes, 0, ABIX_ENCODING_GBK, 0};
    CHECK(!text_gbk::try_from(non_canonical_empty, out));
    CHECK(text_gbk::try_from(abix_str8_normalize(non_canonical_empty), out));

    return 0;
}
