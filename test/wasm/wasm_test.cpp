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
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "SKL/ABIX/CABI/WASM/ABI.h"
#include "SKL/ABIX/CABI/WASM/Codec.h"
#include "SKL/ABIX/CABI/WASM/Contract.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

uint8_t hex_nibble(char c) {
    if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
    return static_cast<uint8_t>(c - 'A' + 10);
}

void expect_hex(const uint8_t *bytes, size_t size, const char *hex, const char *what) {
    const size_t expected_size = strlen(hex) / 2;
    if (size != expected_size) {
        fprintf(stderr, "FAIL: %s length %zu != %zu\n", what, size, expected_size);
        ++failures;
        return;
    }
    for (size_t i = 0; i < size; ++i) {
        const uint8_t expected = static_cast<uint8_t>((hex_nibble(hex[i * 2]) << 4) | hex_nibble(hex[i * 2 + 1]));
        if (bytes[i] != expected) {
            fprintf(stderr, "FAIL: %s byte %zu is %02x, expected %02x\n", what, i, bytes[i], expected);
            ++failures;
            return;
        }
    }
}

size_t parse_hex(const char *hex, uint8_t *out, size_t capacity) {
    const size_t size = strlen(hex) / 2;
    if (size > capacity) return 0;
    for (size_t i = 0; i < size; ++i)
        out[i] = static_cast<uint8_t>((hex_nibble(hex[i * 2]) << 4) | hex_nibble(hex[i * 2 + 1]));
    return size;
}

struct Writer {
    uint8_t fixed[256] = {};
    uint8_t data[256] = {};
    uint8_t out[512] = {};
    abix_wasm_writer writer{};
    uint32_t size = 0;

    Writer() { abix_wasm_writer_init(&writer, fixed, sizeof(fixed), data, sizeof(data)); }

    bool finish() { return abix_wasm_finish(&writer, out, sizeof(out), &size) == ABIX_WASM_OK; }
};

void test_scalars() {
    Writer scalar;
    check(abix_wasm_write_i32(&scalar.writer, 42), "write i32");
    check(scalar.finish(), "finish i32");
    expect_hex(scalar.out, scalar.size, "2a000000", "i32 42");

    Writer negative;
    check(abix_wasm_write_i32(&negative.writer, -1), "write i32 -1");
    check(negative.finish(), "finish i32 -1");
    expect_hex(negative.out, negative.size, "ffffffff", "i32 -1");

    Writer wide;
    check(abix_wasm_write_i64(&wide.writer, -1), "write i64 -1");
    check(wide.finish(), "finish i64 -1");
    expect_hex(wide.out, wide.size, "ffffffffffffffff", "i64 -1");

    Writer boolean;
    check(abix_wasm_write_bool(&boolean.writer, 1), "write bool");
    check(boolean.finish(), "finish bool");
    expect_hex(boolean.out, boolean.size, "01000000", "bool true");

    Writer f32;
    check(abix_wasm_write_f32(&f32.writer, 1.5F), "write f32");
    check(f32.finish(), "finish f32");
    expect_hex(f32.out, f32.size, "0000c03f", "f32 1.5");

    Writer f64;
    check(abix_wasm_write_f64(&f64.writer, 1.5), "write f64");
    check(f64.finish(), "finish f64");
    expect_hex(f64.out, f64.size, "000000000000f83f", "f64 1.5");
}

void test_record_and_aggregate() {
    Writer record;
    check(abix_wasm_write_i32(&record.writer, 42), "record x");
    check(abix_wasm_write_i32(&record.writer, 7), "record y");
    check(record.finish(), "finish record");
    expect_hex(record.out, record.size, "2a00000007000000", "AbixWasmPoint");

    Writer tuple;
    check(abix_wasm_write_i32(&tuple.writer, 42), "tuple i32");
    const uint8_t hi[] = {'h', 'i'};
    check(abix_wasm_write_string(&tuple.writer, hi, 2), "tuple string");
    check(tuple.finish(), "finish tuple");
    expect_hex(tuple.out, tuple.size, "2a000000140000000200000000000000000000006869", "tuple i32 + string");
}

void test_string_span() {
    Writer string;
    const uint8_t hello[] = {'h', 'e', 'l', 'l', 'o'};
    check(abix_wasm_write_string(&string.writer, hello, 5), "write string");
    check(string.finish(), "finish string");
    expect_hex(string.out, string.size, "1000000005000000000000000000000068656c6c6f", "string hello");

    Writer empty;
    check(abix_wasm_write_string(&empty.writer, nullptr, 0), "write empty string");
    check(empty.finish(), "finish empty string");
    expect_hex(empty.out, empty.size, "00000000000000000000000000000000", "empty string");

    Writer span;
    const int32_t values[] = {1, 2, 3};
    check(abix_wasm_write_span(&span.writer, values, 3, sizeof(int32_t)), "write span");
    check(span.finish(), "finish span");
    expect_hex(span.out, span.size, "0800000003000000010000000200000003000000", "span i32 [1,2,3]");

    Writer empty_span;
    check(abix_wasm_write_span(&empty_span.writer, nullptr, 0, sizeof(int32_t)), "write empty span");
    check(empty_span.finish(), "finish empty span");
    expect_hex(empty_span.out, empty_span.size, "0000000000000000", "empty span");
}

void test_fixed_values() {
    Writer handle;
    abix_wasm_handle h{1};
    check(abix_wasm_write_handle(&handle.writer, h), "write handle");
    check(handle.finish(), "finish handle");
    expect_hex(handle.out, handle.size, "0100000000000000", "handle 1");

    Writer error;
    abix_wasm_error e{2, 29, 0};
    check(abix_wasm_write_error(&error.writer, e), "write error");
    check(error.finish(), "finish error");
    expect_hex(error.out, error.size, "02000000000000001d00000000000000", "error");

    Writer interface;
    abix_wasm_interface i{0x0123456789abcdefULL, 0xfedcba9876543210ULL, 1, 3};
    check(abix_wasm_write_interface(&interface.writer, i), "write interface");
    check(interface.finish(), "finish interface");
    expect_hex(interface.out, interface.size, "efcdab89674523011032547698badcfe0100000003000000", "interface");
}

void test_decode() {
    const uint8_t bool_ok[] = {1, 0, 0, 0};
    abix_wasm_reader reader;
    abix_wasm_reader_init(&reader, bool_ok, sizeof(bool_ok));
    int value = 0;
    check(abix_wasm_read_bool(&reader, &value) && value == 1, "decode bool true");

    const uint8_t bool_bad[] = {2, 0, 0, 0};
    abix_wasm_reader_init(&reader, bool_bad, sizeof(bool_bad));
    check(!abix_wasm_read_bool(&reader, &value) && reader.status == ABIX_WASM_INVALID_VALUE, "reject bool 2");

    const uint8_t tuple[] = {42, 0, 0, 0, 20, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'h', 'i'};
    abix_wasm_reader_init(&reader, tuple, sizeof(tuple));
    int32_t first = 0;
    abix_wasm_str text{};
    check(abix_wasm_read_i32(&reader, &first) && first == 42, "decode tuple i32");
    check(abix_wasm_read_string(&reader, &text), "decode tuple string");
    check(text.offset == 20 && text.len == 2 && memcmp(tuple + text.offset, "hi", 2) == 0, "tuple string value");

    const uint8_t bad_utf8[] = {16, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xC0};
    abix_wasm_reader_init(&reader, bad_utf8, sizeof(bad_utf8));
    check(!abix_wasm_read_string(&reader, &text) && reader.status == ABIX_WASM_INVALID_UTF8, "reject bad utf8");

    const uint8_t bad_offset[] = {32, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    abix_wasm_reader_init(&reader, bad_offset, sizeof(bad_offset));
    check(!abix_wasm_read_string(&reader, &text) && reader.status == ABIX_WASM_INVALID_OFFSET, "reject bad offset");

    const uint8_t handle_zero[] = {0, 0, 0, 0, 0, 0, 0, 0};
    abix_wasm_reader_init(&reader, handle_zero, sizeof(handle_zero));
    abix_wasm_handle handle{};
    check(!abix_wasm_read_handle(&reader, &handle) && reader.status == ABIX_WASM_INVALID_HANDLE, "reject handle 0");
}

void test_contract() {
    uint8_t body[256];
    const size_t empty_size = parse_hex("00000000000000000000000000000000", body, sizeof(body));
    const abix_wasm_hash128 empty =
        abix_wasm_contract_id(ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, body, empty_size);
    check(empty.lo == 0x0cfa9fe2f83f9f20ULL && empty.hi == 0x7ac68e909199c140ULL, "empty contract id");

    const size_t function_size = parse_hex(
        "000000000000000100000003616464111111111111111122222222222222220000000200000000000000010000000000000000"
        "00000000000000010000000000000000000000000000000100000000000000000000000000000000",
        body, sizeof(body));
    const abix_wasm_hash128 function_id =
        abix_wasm_contract_id(ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, body, function_size);
    check(function_id.lo == 0xd9423ba9c01c8a64ULL && function_id.hi == 0x33e9e73b3a754663ULL, "function contract id");

    abix_wasm_identity expected{ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, empty};
    abix_wasm_identity actual{ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, empty};
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_OK, "contract ok");
    actual.profile_version = ABIX_WASM_PROFILE_VERSION + 1;
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_UNSUPPORTED_PROFILE, "profile reject");
    actual = {ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION + 1, empty};
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_UNSUPPORTED_CONTRACT, "contract version reject");
    actual = {ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, function_id};
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_CONTRACT_MISMATCH, "contract id reject");
}

void test_utf8() {
    const uint8_t two[] = {0xC2, 0xA2};
    const uint8_t three[] = {0xE2, 0x82, 0xAC};
    const uint8_t four[] = {0xF0, 0x9F, 0x98, 0x80};
    const uint8_t overlong[] = {0xC0, 0x80};
    const uint8_t surrogate[] = {0xED, 0xA0, 0x80};
    const uint8_t truncated[] = {0xE2, 0x82};
    check(abix_wasm_utf8_valid(two, sizeof(two)), "utf8 two");
    check(abix_wasm_utf8_valid(three, sizeof(three)), "utf8 three");
    check(abix_wasm_utf8_valid(four, sizeof(four)), "utf8 four");
    check(!abix_wasm_utf8_valid(overlong, sizeof(overlong)), "utf8 overlong");
    check(!abix_wasm_utf8_valid(surrogate, sizeof(surrogate)), "utf8 surrogate");
    check(!abix_wasm_utf8_valid(truncated, sizeof(truncated)), "utf8 truncated");
}

}   // namespace

int main() {
    test_scalars();
    test_record_and_aggregate();
    test_string_span();
    test_fixed_values();
    test_decode();
    test_contract();
    test_utf8();

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("abix wasm codec: ok\n");
    return 0;
}
