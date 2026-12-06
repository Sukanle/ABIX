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
    const abix_wasm_hash128 empty = abix_wasm_contract_id(ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION,
        ABIX_WASM_FEATURES_COPY_IN_OUT, ABIX_WASM_GUEST_POINTER_BITS, body, empty_size);
    check(empty.lo == 0x43e082fdee4e3fe3ULL && empty.hi == 0xec4cb122b68ced31ULL, "empty contract id");

    const size_t function_size = parse_hex(
        "000000000000000100000003616464111111111111111122222222222222220000000200000000000000010000000000000000"
        "00000000000000010000000000000000000000000000000100000000000000000000000000000000",
        body, sizeof(body));
    const abix_wasm_hash128 function_id = abix_wasm_contract_id(ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION,
        ABIX_WASM_FEATURES_COPY_IN_OUT, ABIX_WASM_GUEST_POINTER_BITS, body, function_size);
    check(function_id.lo == 0x028d80c004739011ULL && function_id.hi == 0xe257ee970e10e190ULL, "function contract id");

    abix_wasm_identity expected{ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, ABIX_WASM_FEATURES_COPY_IN_OUT,
        ABIX_WASM_GUEST_POINTER_BITS, empty};
    abix_wasm_identity actual = expected;
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_OK, "contract ok");
    actual.profile_version = ABIX_WASM_PROFILE_VERSION + 1;
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_UNSUPPORTED_PROFILE, "profile reject");
    actual = expected;
    actual.contract_version = ABIX_WASM_CONTRACT_VERSION + 1;
    check(abix_wasm_check_contract(expected, actual) == ABIX_WASM_UNSUPPORTED_CONTRACT, "contract version reject");
    actual = expected;
    actual.contract_id = function_id;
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


void test_features() {
    uint8_t body[64];
    const size_t empty_size = parse_hex("00000000000000000000000000000000", body, sizeof(body));

    const abix_wasm_hash128 copy_in_out = abix_wasm_contract_id(
        ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, ABIX_WASM_FEATURES_COPY_IN_OUT, 32U, body, empty_size);
    const abix_wasm_hash128 all32 = abix_wasm_contract_id(
        ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, ABIX_WASM_FEATURES_ALL, 32U, body, empty_size);
    const abix_wasm_hash128 all64 = abix_wasm_contract_id(
        ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, ABIX_WASM_FEATURES_ALL, 64U, body, empty_size);
    check(copy_in_out.lo == 0x43e082fdee4e3fe3ULL && copy_in_out.hi == 0xec4cb122b68ced31ULL, "feature copy-in-out id");
    check(all32.lo == 0x606aa7b40a130dfdULL && all32.hi == 0x1acba3d54fc53597ULL, "feature all wasm32 id");
    check(all64.lo == 0x858228a66f0c3f9dULL && all64.hi == 0xd3a0b5299b4a2bb7ULL, "feature all wasm64 id");

    check(abix_wasm_check_features(ABIX_WASM_FEATURES_ALL, ABIX_WASM_FEATURES_COPY_IN_OUT) == ABIX_WASM_OK,
        "host supports base features");
    check(abix_wasm_check_features(ABIX_WASM_FEATURES_COPY_IN_OUT, ABIX_WASM_FEATURES_ALL)
              == ABIX_WASM_UNSUPPORTED_FEATURE,
        "host rejects unknown features");

    const uint32_t guest32_features = ABIX_WASM_FEATURES_ALL & ~ABIX_WASM_FEATURE_WASM64;
    const abix_wasm_hash128 no_wasm64 = abix_wasm_contract_id(
        ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, guest32_features, 32U, body, empty_size);
    check(no_wasm64.lo == 0x7e7a8129dbfbf88dULL && no_wasm64.hi == 0x29273d46ab274e47ULL, "feature no-wasm64 id");

    abix_wasm_identity host{
        ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, ABIX_WASM_FEATURES_ALL, 32U, no_wasm64};
    abix_wasm_identity guest{ABIX_WASM_PROFILE_VERSION, ABIX_WASM_CONTRACT_VERSION, guest32_features, 32U, no_wasm64};
    check(abix_wasm_check_contract(host, guest) == ABIX_WASM_OK, "feature contract ok");
    host.contract_id = copy_in_out;
    guest = host;
    guest.features = ABIX_WASM_FEATURE_COPY_IN_OUT;
    check(abix_wasm_check_contract(host, guest) == ABIX_WASM_OK, "host accepts fewer guest features");
    guest = host;
    guest.features = ABIX_WASM_FEATURES_ALL;
    guest.guest_pointer_bits = 32U;
    check(abix_wasm_check_contract(host, guest) == ABIX_WASM_UNSUPPORTED_FEATURE,
        "wasm64 feature must match pointer width");
    guest = host;
    guest.features = guest32_features;
    guest.guest_pointer_bits = 32U;
    guest.contract_id = all64;
    check(abix_wasm_check_contract(host, guest) == ABIX_WASM_CONTRACT_MISMATCH, "feature id reject");
}

void test_extra_records() {
    Writer shared;
    const abix_wasm_shared_span span{0U, 16U, ABIX_WASM_SHARED_SPAN_FLAG_SHARED, 7U};
    check(abix_wasm_write_shared_span(&shared.writer, span), "write shared span");
    check(shared.finish(), "finish shared span");
    expect_hex(shared.out, shared.size, "00000000100000000100000007000000", "shared span bytes");

    abix_wasm_reader reader;
    abix_wasm_shared_span decoded_span{};
    abix_wasm_reader_init(&reader, shared.out, shared.size);
    check(abix_wasm_read_shared_span(&reader, &decoded_span), "read shared span");
    check(decoded_span.len == 16U
              && decoded_span.flags == ABIX_WASM_SHARED_SPAN_FLAG_SHARED
              && decoded_span.generation == 7U,
        "shared span roundtrip");
    Writer bad_span;
    abix_wasm_shared_span invalid_span = span;
    invalid_span.flags = 0x80U;
    check(!abix_wasm_write_shared_span(&bad_span.writer, invalid_span)
              && bad_span.writer.status == ABIX_WASM_INVALID_FLAGS,
        "reject unknown shared span flags");

    Writer event;
    const abix_wasm_event_ex event_ex{
        ABIX_WASM_EVENT_ASYNC_COMPLETE, 0U, 7U, (uint32_t)ABIX_WASM_ASYNC_READY, 100U, 0U, 0U};
    check(abix_wasm_write_event_ex(&event.writer, event_ex), "write event_ex");
    check(event.finish(), "finish event_ex");
    expect_hex(
        event.out, event.size, "0100000000000000070000000000000001000000640000000000000000000000", "event_ex bytes");
    abix_wasm_event_ex decoded_event{};
    abix_wasm_reader_init(&reader, event.out, event.size);
    check(abix_wasm_read_event_ex(&reader, &decoded_event), "read event_ex");
    check(decoded_event.task_id == 7U && decoded_event.timeout_ms == 100U, "event_ex roundtrip");

    Writer record;
    const abix_wasm_record_desc record_desc{ABIX_WASM_RECORD_NESTED, 0U, 2U, 0U};
    check(abix_wasm_write_record_desc(&record.writer, record_desc), "write record_desc");
    check(record.finish(), "finish record_desc");
    expect_hex(record.out, record.size, "01000000000000000200000000000000", "record_desc bytes");
    abix_wasm_record_desc decoded_record{};
    abix_wasm_reader_init(&reader, record.out, record.size);
    check(abix_wasm_read_record_desc(&reader, &decoded_record), "read record_desc");
    check(decoded_record.kind == ABIX_WASM_RECORD_NESTED && decoded_record.field_count == 2U, "record_desc roundtrip");
    Writer bad_record;
    abix_wasm_record_desc invalid_record = record_desc;
    invalid_record.kind = 9U;
    check(!abix_wasm_write_record_desc(&bad_record.writer, invalid_record)
              && bad_record.writer.status == ABIX_WASM_INVALID_VALUE,
        "reject unknown record kind");
}

}   // namespace

int main() {
    test_scalars();
    test_record_and_aggregate();
    test_string_span();
    test_fixed_values();
    test_decode();
    test_contract();
    test_features();
    test_extra_records();
    test_utf8();

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("abix wasm codec: ok\n");
    return 0;
}
