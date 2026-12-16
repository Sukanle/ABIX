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

/*
 * M0 negative and canonical-form tests, written in C on purpose.
 *
 * The threat model is "a C producer lies about the encoding".  Constructing
 * the value from a C++ text<E> only proves the C++ wrapper.  These cases
 * build the struct by hand and call the C boundary.
 */
#include "SKL/ABIX/CABI/STD/OwnedString.h"
#include "SKL/ABIX/CABI/STD/String.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if (!(condition)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            abort();                                                                      \
        }                                                                                 \
    } while (0)

/* Exact formula: the size follows the target's uint64_t / pointer alignment.
 * No 20-or-24 shortcut: a change from 20 to 24 on the same target must fail. */
_Static_assert(
    sizeof(abix_str8) == ABIX_STR_ALIGN_UP(offsetof(abix_str8, flags) + sizeof(uint32_t), _Alignof(abix_str8)),
    "abix_str8 size");
_Static_assert(
    sizeof(abix_str16) == ABIX_STR_ALIGN_UP(offsetof(abix_str16, flags) + sizeof(uint32_t), _Alignof(abix_str16)),
    "abix_str16 size");
_Static_assert(
    sizeof(abix_str32) == ABIX_STR_ALIGN_UP(offsetof(abix_str32, flags) + sizeof(uint32_t), _Alignof(abix_str32)),
    "abix_str32 size");

#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(abix_str8) == 24, "abix_str8 must be 24 bytes on 64-bit");
_Static_assert(offsetof(abix_str8, data) == 0, "abix_str8.data");
_Static_assert(offsetof(abix_str8, len) == 8, "abix_str8.len");
_Static_assert(offsetof(abix_str8, encoding) == 16, "abix_str8.encoding");
_Static_assert(offsetof(abix_str8, flags) == 20, "abix_str8.flags");
_Static_assert(sizeof(abix_str16) == 24, "abix_str16 must be 24 bytes on 64-bit");
_Static_assert(offsetof(abix_str16, encoding) == 16, "abix_str16.encoding");
_Static_assert(sizeof(abix_str32) == 24, "abix_str32 must be 24 bytes on 64-bit");
_Static_assert(offsetof(abix_str32, encoding) == 16, "abix_str32.encoding");
#endif

_Static_assert(sizeof(abix_text_utf8) == sizeof(abix_str8), "typed view layout");
_Static_assert(sizeof(abix_text_gbk) == sizeof(abix_str8), "typed view layout");
_Static_assert(sizeof(abix_text_utf16le) == sizeof(abix_str16), "typed view layout");
_Static_assert(sizeof(abix_text_utf32le) == sizeof(abix_str32), "typed view layout");

static void test_empty_canonical_form(void) {
    const char dummy = 'x';
    abix_str8 non_canonical = {&dummy, 0, ABIX_ENCODING_UTF8, ABIX_STR_FLAG_NUL_TERMINATED};
    CHECK(!abix_str8_is_canonical(non_canonical));

    abix_str8 normalized = abix_str8_normalize(non_canonical);
    CHECK(normalized.data == NULL);
    CHECK(normalized.len == 0);
    CHECK(normalized.encoding == ABIX_ENCODING_UTF8);
    CHECK(normalized.flags == 0);
    CHECK(abix_str8_is_canonical(normalized));

    abix_str8 canonical = {NULL, 0, ABIX_ENCODING_GBK, 0};
    CHECK(abix_str8_is_canonical(canonical));
}

static void test_utf16_tagged_utf8_is_rejected(void) {
    const uint16_t units[2] = {0X0041, 0X0000};

    /* A C producer can write encoding = 0 into an abix_text_utf16le.  The
     * type name stops a pointer of the wrong type, not a lying field. */
    abix_text_utf16le lying = {units, 1, ABIX_ENCODING_UTF8, 0};
    CHECK(!abix_text_utf16le_envelope_valid(lying));

    abix_text_utf16le good = {units, 1, ABIX_ENCODING_UTF16LE, 0};
    CHECK(abix_text_utf16le_envelope_valid(good));
}

static void test_gbk_tagged_utf8_is_rejected(void) {
    /* "中" in GBK is D6 D0; the bytes are irrelevant to the tag check. */
    const char bytes[3] = {(char)0XD6, (char)0XD0, 0};

    abix_text_gbk lying = {bytes, 2, ABIX_ENCODING_UTF8, 0};
    CHECK(!abix_text_gbk_envelope_valid(lying));

    abix_text_gbk good = {bytes, 2, ABIX_ENCODING_GBK, 0};
    CHECK(abix_text_gbk_envelope_valid(good));
}

static void test_unknown_encoding_is_rejected(void) {
    const char text[] = "a";

    abix_str8 unknown = {text, 1, 999U, 0};
    CHECK(!abix_str8_is_canonical(unknown));
    CHECK(!abix_encoding_is_known((abix_encoding)999U));
    CHECK(abix_encoding_unit_width((abix_encoding)999U) == 0);

    abix_text_gbk typed_unknown = {text, 1, 999U, 0};
    CHECK(!abix_text_gbk_envelope_valid(typed_unknown));
}

static void test_nul_terminated_rules(void) {
    /* len == 0 cannot claim a terminator: data[0] is not readable. */
    abix_str8 empty_with_flag = {NULL, 0, ABIX_ENCODING_UTF8, ABIX_STR_FLAG_NUL_TERMINATED};
    CHECK(!abix_str8_is_canonical(empty_with_flag));

    const char text[] = "a";
    abix_str8 terminated = {text, 1, ABIX_ENCODING_UTF8, ABIX_STR_FLAG_NUL_TERMINATED};
    CHECK(abix_str8_is_canonical(terminated));

    abix_str8 not_terminated = {text, 1, ABIX_ENCODING_UTF8, 0};
    CHECK(abix_str8_is_canonical(not_terminated));
}

static void test_unknown_flag_bit_is_rejected(void) {
    const char text[] = "a";
    abix_str8 value = {text, 1, ABIX_ENCODING_UTF8, 2};
    CHECK(!abix_str8_is_canonical(value));
}

static void test_non_empty_with_null_data_is_rejected(void) {
    abix_str8 value = {NULL, 1, ABIX_ENCODING_UTF8, 0};
    CHECK(!abix_str8_is_canonical(value));
}

static void test_to_view_preserves_and_to_opaque_erases(void) {
    const char bytes[3] = {(char)0XD6, (char)0XD0, 0};
    abix_text_gbk value = {bytes, 2, ABIX_ENCODING_GBK, 0};

    abix_str8 view = abix_text_gbk_to_view(value);
    CHECK(view.encoding == ABIX_ENCODING_GBK);
    CHECK(view.len == 2);
    CHECK(view.data == bytes);

    abix_str8 opaque = abix_text_gbk_to_opaque(value);
    CHECK(opaque.encoding == ABIX_ENCODING_BYTES);
    CHECK(opaque.len == 2);
}

static void test_from_view_is_checked(void) {
    const char bytes[3] = {(char)0XD6, (char)0XD0, 0};
    abix_text_gbk out;

    abix_str8 gbk_view = {bytes, 2, ABIX_ENCODING_GBK, 0};
    CHECK(abix_text_gbk_from_view(gbk_view, &out));
    CHECK(out.encoding == ABIX_ENCODING_GBK);
    CHECK(out.len == 2);

    abix_str8 utf8_view = {bytes, 2, ABIX_ENCODING_UTF8, 0};
    CHECK(!abix_text_gbk_from_view(utf8_view, &out));
    CHECK(!abix_text_gbk_from_view(gbk_view, NULL));
}

static void destroy_noop(void *object) { (void)object; }

static void test_owned_envelope(void) {
    abix_owner_handle owner = {0};
    owner.mode = ABIX_OWNER_BORROWED;
    CHECK(abix_owner_handle_envelope_valid(owner));

    owner.mode = ABIX_OWNER_OWNED;
    CHECK(!abix_owner_handle_envelope_valid(owner)); /* no object or destroy */

    owner.object = (void *)1;
    owner.destroy = destroy_noop;
    CHECK(abix_owner_handle_envelope_valid(owner));

    const char bytes[3] = {(char)0XD6, (char)0XD0, 0};
    abix_owned_text_gbk good = {
        {bytes, 2, ABIX_ENCODING_GBK, 0},
        owner
    };
    CHECK(abix_owned_text_gbk_envelope_valid(good));

    abix_owned_text_gbk lying = {
        {bytes, 2, ABIX_ENCODING_UTF8, 0},
        owner
    };
    CHECK(!abix_owned_text_gbk_envelope_valid(lying));

    abix_owner_handle bad_flags = owner;
    bad_flags.flags = 1;
    CHECK(!abix_owner_handle_envelope_valid(bad_flags));

    abix_owner_handle bad_mode = owner;
    bad_mode.mode = 9;
    CHECK(!abix_owner_handle_envelope_valid(bad_mode));
}

static void test_unit_widths(void) {
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_UTF8) == 1);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_GBK) == 1);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_BYTES) == 1);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_UTF16LE) == 2);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_UTF16BE) == 2);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_UTF32LE) == 4);
    CHECK(abix_encoding_unit_width(ABIX_ENCODING_UTF32BE) == 4);
}

int main(void) {
    test_empty_canonical_form();
    test_utf16_tagged_utf8_is_rejected();
    test_gbk_tagged_utf8_is_rejected();
    test_unknown_encoding_is_rejected();
    test_nul_terminated_rules();
    test_unknown_flag_bit_is_rejected();
    test_non_empty_with_null_data_is_rejected();
    test_to_view_preserves_and_to_opaque_erases();
    test_from_view_is_checked();
    test_unit_widths();
    test_owned_envelope();
    return 0;
}
