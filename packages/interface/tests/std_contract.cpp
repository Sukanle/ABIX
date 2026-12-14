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
#include "SKL/ABIX/CABI/STD/Callback.h"
#include "SKL/ABIX/CABI/STD/OwnedString.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include "SKL/ABIX/Macros.h"
#include <cstdio>

export module skl.abix.test.interface_tests_std_contract;

import std.compat;

import skl.abix.interface;
import skl.abix.std;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

using skl::abix::std::align_up;

template<class T>
constexpr std::size_t optional_offset() noexcept {
    return skl::abix::std::align_up(8, alignof(T));
}

template<class T>
constexpr std::size_t optional_align() noexcept {
    return skl::abix::std::max_align(4, alignof(T));
}

template<class T>
constexpr std::size_t optional_size() noexcept {
    return align_up(optional_offset<T>() + sizeof(T), optional_align<T>());
}

template<class T>
constexpr std::size_t result_offset() noexcept {
    return skl::abix::std::align_up(8, alignof(T));
}

template<class T>
constexpr std::size_t result_align() noexcept {
    return skl::abix::std::max_align(4, alignof(T));
}

template<class T>
constexpr std::size_t result_size() noexcept {
    return align_up(result_offset<T>() + sizeof(T), result_align<T>());
}

constexpr std::size_t string_len_offset() noexcept { return align_up(sizeof(void *), alignof(std::uint64_t)); }

constexpr std::size_t string_encoding_offset() noexcept {
    return align_up(string_len_offset() + sizeof(std::uint64_t), alignof(std::uint32_t));
}

constexpr std::size_t string_flags_offset() noexcept { return string_encoding_offset() + sizeof(std::uint32_t); }

constexpr std::size_t string_align() noexcept {
    const std::size_t pointer = alignof(void *);
    const std::size_t wide = alignof(std::uint64_t);
    return skl::abix::std::max_align(skl::abix::std::max_align(pointer, wide), alignof(std::uint32_t));
}

constexpr std::size_t string_size() noexcept {
    return align_up(string_flags_offset() + sizeof(std::uint32_t), string_align());
}

template<class T>
constexpr bool optional_header_valid(const skl::abix::std::abix_optional<T> &value) noexcept {
    return value.reserved == 0 && value.discriminant <= 1;
}

template<class T>
constexpr bool result_header_valid(const skl::abix::std::abix_result<T> &value) noexcept {
    return value.reserved == 0;
}

constexpr bool string_header_valid(const abix_str8 &value) noexcept { return value.flags == 0; }

// The v0.3.x optional bytes: one-byte discriminant, then an int32 payload at
// offset 4 (with implicit padding). Keeping the exact layout here makes the
// old/new reader boundary executable rather than a comment.
struct old_optional_i32 {
    std::uint8_t has_value;
    std::int32_t value;
};

// The v0.3.x result bytes: status then an int32 payload at offset 4.
struct old_result_i32 {
    std::int32_t status;
    std::int32_t value;
};

}   // namespace

UTest case_2479{"std_contract.optional_layout_audit", tag{"[std][contract]"}, [] {
                    using optional_i32 = skl::abix::std::abix_optional<std::int32_t>;
                    using optional_i64 = skl::abix::std::abix_optional<std::int64_t>;
                    using optional_ptr = skl::abix::std::abix_optional<void *>;

                    static_assert(offsetof(optional_i32, discriminant) == 0);
                    static_assert(offsetof(optional_i32, reserved) == 4);
                    static_assert(offsetof(optional_i32, value) == optional_offset<std::int32_t>());
                    static_assert(sizeof(optional_i32) == optional_size<std::int32_t>());
                    static_assert(alignof(optional_i32) == optional_align<std::int32_t>());

                    static_assert(offsetof(optional_i64, value) == optional_offset<std::int64_t>());
                    static_assert(sizeof(optional_i64) == optional_size<std::int64_t>());
                    static_assert(alignof(optional_i64) == optional_align<std::int64_t>());

                    static_assert(offsetof(optional_ptr, value) == optional_offset<void *>());
                    static_assert(sizeof(optional_ptr) == optional_size<void *>());
                    static_assert(alignof(optional_ptr) == optional_align<void *>());

                    expect(static_cast<bool>(sizeof(optional_i32) == 12));
                    expect(static_cast<bool>(offsetof(optional_i32, value) == 8));
                    expect(static_cast<bool>(alignof(optional_i32) == 4));

                    // The formula is driven by the target ABI, not by a hard-coded width.
                    expect(static_cast<bool>(offsetof(optional_i64, value) == align_up(8, alignof(std::int64_t))));
                    expect(static_cast<bool>(sizeof(optional_i64) == optional_size<std::int64_t>()));
                    expect(static_cast<bool>(offsetof(optional_ptr, value) == align_up(8, alignof(void *))));
                    expect(static_cast<bool>(sizeof(optional_ptr) == optional_size<void *>()));
                }};

UTest case_4029{"std_contract.result_layout_audit", tag{"[std][contract]"}, [] {
                    using result_i32 = skl::abix::std::abix_result<std::int32_t>;
                    using result_i64 = skl::abix::std::abix_result<std::int64_t>;
                    using result_ptr = skl::abix::std::abix_result<void *>;

                    static_assert(offsetof(result_i32, status) == 0);
                    static_assert(offsetof(result_i32, reserved) == 4);
                    static_assert(offsetof(result_i32, value) == result_offset<std::int32_t>());
                    static_assert(sizeof(result_i32) == result_size<std::int32_t>());
                    static_assert(alignof(result_i32) == result_align<std::int32_t>());

                    static_assert(offsetof(result_i64, value) == result_offset<std::int64_t>());
                    static_assert(sizeof(result_i64) == result_size<std::int64_t>());
                    static_assert(alignof(result_i64) == result_align<std::int64_t>());

                    static_assert(offsetof(result_ptr, value) == result_offset<void *>());
                    static_assert(sizeof(result_ptr) == result_size<void *>());
                    static_assert(alignof(result_ptr) == result_align<void *>());

                    expect(static_cast<bool>(sizeof(result_i32) == 12));
                    expect(static_cast<bool>(offsetof(result_i32, value) == 8));
                    expect(static_cast<bool>(alignof(result_i32) == 4));

                    expect(static_cast<bool>(offsetof(result_i64, value) == align_up(8, alignof(std::int64_t))));
                    expect(static_cast<bool>(sizeof(result_i64) == result_size<std::int64_t>()));
                    expect(static_cast<bool>(offsetof(result_ptr, value) == align_up(8, alignof(void *))));
                    expect(static_cast<bool>(sizeof(result_ptr) == result_size<void *>()));
                }};

UTest case_5426{"std_contract.string_and_span_layout_audit", tag{"[std][contract]"}, [] {
                    using string_utf8 = skl::abix::std::abix_str<char>;
                    using span_i32 = skl::abix::std::abix_span<std::int32_t>;

                    static_assert(offsetof(string_utf8, data) == 0);
                    static_assert(offsetof(string_utf8, len) == string_len_offset());
                    static_assert(offsetof(string_utf8, encoding) == string_encoding_offset());
                    static_assert(offsetof(string_utf8, flags) == string_flags_offset());
                    static_assert(sizeof(string_utf8) == string_size());
                    static_assert(alignof(string_utf8) == string_align());

                    static_assert(offsetof(span_i32, data) == 0);
                    static_assert(offsetof(span_i32, len) == string_len_offset());
                    static_assert(
                        sizeof(span_i32) == align_up(string_len_offset() + sizeof(std::uint64_t), string_align()));

                    expect(static_cast<bool>(sizeof(string_utf8) == string_size()));
                    expect(static_cast<bool>(offsetof(string_utf8, flags) == string_encoding_offset() + 4));
                    expect(static_cast<bool>(sizeof(span_i32) == 16));
                }};

UTest case_6391{"std_contract.callback_layout_audit", tag{"[std][contract]"}, [] {
                    static_assert(offsetof(abix_callback, invoke) == 0);
                    static_assert(offsetof(abix_callback, context) == sizeof(void *));
                    static_assert(sizeof(abix_callback) == 2 * sizeof(void *));

                    static_assert(offsetof(abix_callback_owned, invoke) == 0);
                    static_assert(offsetof(abix_callback_owned, context) == sizeof(void *));
                    static_assert(offsetof(abix_callback_owned, release) == 2 * sizeof(void *));
                    static_assert(offsetof(abix_callback_owned, flags) == 3 * sizeof(void *));
                    static_assert(offsetof(abix_callback_owned, reserved) == 3 * sizeof(void *) + 4);
                    static_assert(sizeof(abix_callback_owned) == 3 * sizeof(void *) + 8);

                    abix_callback_owned owned{};
                    expect(static_cast<bool>(owned.invoke == nullptr));
                    expect(static_cast<bool>(owned.context == nullptr));
                    expect(static_cast<bool>(owned.release == nullptr));
                    expect(static_cast<bool>(owned.flags == 0));
                    expect(static_cast<bool>(owned.reserved == 0));
                }};

UTest case_7321{
    "std_contract.owner_handle_is_canonical", tag{"[std][contract]"}, [] {
        using canonical = skl::abix::owner::Handle;

        static_assert(std::is_same<canonical, abix_owner_handle>::value, "owner::handle must be the C ABI type");
        static_assert(sizeof(canonical) == sizeof(abix_owner_handle), "owner::handle must not change the layout");
        static_assert(alignof(canonical) == alignof(abix_owner_handle), "owner::handle must not change the alignment");

        expect(static_cast<bool>(sizeof(canonical) == sizeof(abix_owner_handle)));
        expect(static_cast<bool>(alignof(canonical) == alignof(abix_owner_handle)));
    }};

UTest case_7904{"std_contract.owner_handle_layout_audit", tag{"[std][contract]"}, [] {
                    static_assert(offsetof(abix_owner_handle, object) == 0);
                    static_assert(offsetof(abix_owner_handle, mode) == sizeof(void *));
                    static_assert(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4);
                    static_assert(offsetof(abix_owner_handle, destroy) >= sizeof(void *) + 8);
                    static_assert(offsetof(abix_owner_handle, module_instance) > offsetof(abix_owner_handle, destroy));
                    static_assert(sizeof(void *) != 8 || offsetof(abix_owner_handle, destroy) == 16);
                    static_assert(sizeof(void *) != 8 || offsetof(abix_owner_handle, module_instance) == 24);
                    static_assert(sizeof(void *) != 8 || sizeof(abix_owner_handle) == 32);
                    static_assert(sizeof(void *) != 8 || alignof(abix_owner_handle) == 8);

                    if (sizeof(void *) == 8) {
                        expect(static_cast<bool>(sizeof(abix_owner_handle) == 32));
                    } else {
                        expect(static_cast<bool>(
                            sizeof(abix_owner_handle) == sizeof(void *) + 8 + sizeof(void *) + sizeof(uint64_t)));
                    }

                    expect(static_cast<bool>(offsetof(abix_owner_handle, object) == 0));
                    expect(static_cast<bool>(offsetof(abix_owner_handle, mode) == sizeof(void *)));
                    expect(static_cast<bool>(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4));
                    expect(static_cast<bool>(abix_owner_handle{}.flags == 0));

                    int object = 0;
                    const auto borrowed = skl::abix::owner::make_borrowed(&object);
                    const auto owned = skl::abix::owner::make_owned(&object, [](void *) {});
                    const auto copied = skl::abix::owner::make_copied(&object, [](void *) {});
                    expect(static_cast<bool>(borrowed.mode == ABIX_OWNER_BORROWED));
                    expect(static_cast<bool>(owned.mode == ABIX_OWNER_OWNED));
                    expect(static_cast<bool>(copied.mode == ABIX_OWNER_COPIED));
                    expect(static_cast<bool>(borrowed.destroy == nullptr));
                    expect(static_cast<bool>(owned.destroy != nullptr));
                    expect(static_cast<bool>(copied.destroy != nullptr));
                    expect(static_cast<bool>(skl::abix::owner::valid(owned)));
                }};

UTest case_9672{"std_contract.owned_view_layout_audit", tag{"[std][contract]"}, [] {
                    using owned_str = abix_owned_str;
                    using owned_span = skl::abix::std::abix_owned_span<std::int32_t>;

                    static_assert(offsetof(owned_str, view) == 0);
                    static_assert(offsetof(owned_str, owner) == sizeof(abix_str8));
                    static_assert(sizeof(owned_str) == sizeof(abix_str8) + sizeof(abix_owner_handle));
                    static_assert(std::is_same<abix_owned_str8, abix_owned_str>::value);

                    static_assert(offsetof(owned_span, view) == 0);
                    static_assert(offsetof(owned_span, owner) == sizeof(abix_span_i32));
                    static_assert(sizeof(owned_span) == sizeof(abix_span_i32) + sizeof(abix_owner_handle));
                    static_assert(std::is_same<abix_owned_span_i32, owned_span>::value);

                    expect(static_cast<bool>(sizeof(owned_str) == sizeof(abix_str8) + sizeof(abix_owner_handle)));
                    expect(static_cast<bool>(sizeof(owned_span) == sizeof(abix_span_i32) + sizeof(abix_owner_handle)));

                    // The view and the owner refer to the same allocation; the owner is the only
                    // release path.
                    char buffer[] = "owned";
                    owned_str value{
                        {buffer, 5, 0, 0},
                        {buffer, ABIX_OWNER_OWNED, 0, nullptr, 0}
                    };
                    expect(static_cast<bool>(value.view.data == value.owner.object));
                    expect(static_cast<bool>(value.view.len == 5));
                    expect(static_cast<bool>(value.owner.mode == ABIX_OWNER_OWNED));
                }};

UTest case_10953{"std_contract.result_status_roundtrip", tag{"[std][contract]"}, [] {
                     using result_i32 = skl::abix::std::abix_result<std::int32_t>;

                     const std::int32_t statuses[] = {
                         0,
                         1,
                         -1,
                         std::numeric_limits<std::int32_t>::min(),
                         std::numeric_limits<std::int32_t>::max(),
                     };
                     for (std::int32_t status : statuses) {
                         const result_i32 value{status, 0, 7};
                         expect(static_cast<bool>(value.status == status));
                         expect(static_cast<bool>(value.reserved == 0));
                         expect(static_cast<bool>(value.value == 7));
                         expect(static_cast<bool>(result_header_valid(value)));
                     }

                     // An unknown status is carried through; the [[error]] contract decides its meaning.
                     const result_i32 unknown{123'456'789, 0, -42};
                     expect(static_cast<bool>(unknown.status == 123'456'789));
                     expect(static_cast<bool>(unknown.value == -42));
                     expect(static_cast<bool>(result_header_valid(unknown)));
                 }};

UTest case_11770{
    "std_contract.optional_discriminant_contract", tag{"[std][contract]"}, [] {
        using optional_i32 = skl::abix::std::abix_optional<std::int32_t>;
        using discriminant = decltype(optional_i32::discriminant);

        static_assert(std::is_same<discriminant, std::uint32_t>::value, "abix_optional discriminant must stay 32 bits");
        static_assert(sizeof(optional_i32{}.discriminant) == 4);

        const optional_i32 absent{0, 0, 0};
        const optional_i32 present{1, 0, 42};
        expect(static_cast<bool>(absent.discriminant == 0));
        expect(static_cast<bool>(present.discriminant == 1));
        expect(static_cast<bool>(present.value == 42));
        expect(static_cast<bool>(optional_header_valid(absent)));
        expect(static_cast<bool>(optional_header_valid(present)));
    }};

UTest case_12432{"std_contract.optional_invalid_header_is_rejected", tag{"[std][contract]"}, [] {
                     using optional_i32 = skl::abix::std::abix_optional<std::int32_t>;

                     // A consumer rejects every discriminant other than 0 or 1. The ABI stores
                     // the value as-is; the runtime does not silently normalize it.
                     const optional_i32 invalid_discriminant{2, 0, 7};
                     expect(static_cast<bool>(invalid_discriminant.discriminant == 2));
                     expect(static_cast<bool>(!(optional_header_valid(invalid_discriminant))));

                     // A non-zero reserved word is a layout error, not an ignorable field.
                     const optional_i32 invalid_reserved{1, 1, 7};
                     expect(static_cast<bool>(invalid_reserved.reserved == 1));
                     expect(static_cast<bool>(!(optional_header_valid(invalid_reserved))));

                     // None must never expose the payload: the bytes may be anything.
                     const optional_i32 none_with_garbage{0, 0, 99};
                     expect(static_cast<bool>(optional_header_valid(none_with_garbage)));
                     expect(static_cast<bool>(none_with_garbage.discriminant == 0));
                 }};

UTest case_13348{"std_contract.result_invalid_reserved_is_rejected", tag{"[std][contract]"}, [] {
                     using result_i32 = skl::abix::std::abix_result<std::int32_t>;

                     const result_i32 invalid_reserved{0, 1, 7};
                     expect(static_cast<bool>(invalid_reserved.reserved == 1));
                     expect(static_cast<bool>(!(result_header_valid(invalid_reserved))));

                     const result_i32 unknown_status{99, 0, 7};
                     expect(static_cast<bool>(result_header_valid(unknown_status)));
                 }};

UTest case_13738{"std_contract.string_flags_is_rejected", tag{"[std][contract]"}, [] {
                     const char text[] = "hi";
                     const abix_str8 valid{text, 2, static_cast<std::uint32_t>(skl::abix::std::Encoding::UTF8), 0};
                     expect(static_cast<bool>(string_header_valid(valid)));

                     const abix_str8 invalid{text, 2, static_cast<std::uint32_t>(skl::abix::std::Encoding::UTF8), 1};
                     expect(static_cast<bool>(!(string_header_valid(invalid))));
                 }};

UTest case_14118{"std_contract.v0_3_optional_bytes_are_not_a_v0_4_value", tag{"[std][contract]"}, [] {
                     static_assert(sizeof(old_optional_i32) == 8);

                     const old_optional_i32 old{1, 42};
                     skl::abix::std::abix_optional<std::int32_t> current{};
                     std::memcpy(&current, &old, sizeof(old));

                     // The old payload sits in the new reserved word, so a conforming reader
                     // fails closed instead of reading a partially overlapped value.
                     expect(static_cast<bool>(current.reserved == 42));
                     expect(static_cast<bool>(!(optional_header_valid(current))));
                 }};

UTest case_14629{"std_contract.v0_3_result_bytes_are_not_a_v0_4_value", tag{"[std][contract]"}, [] {
                     static_assert(sizeof(old_result_i32) == 8);

                     const old_result_i32 old{7, 42};
                     skl::abix::std::abix_result<std::int32_t> current{};
                     std::memcpy(&current, &old, sizeof(old));

                     expect(static_cast<bool>(current.status == 7));
                     expect(static_cast<bool>(current.reserved == 42));
                     expect(static_cast<bool>(!(result_header_valid(current))));

                     // The old record is also 8 bytes while the v0.4 record is 12: a reader
                     // must not read the payload from a short v0.3 record at all.
                     expect(static_cast<bool>(sizeof(old_result_i32) < sizeof(current)));
                 }};

UTest case_15212{"std_contract.callback_owned_incomplete_entry_is_kept_for_validation", tag{"[std][contract]"}, [] {
                     abix_callback_owned incomplete{};
                     incomplete.invoke = [](void *) -> std::int32_t { return 0; };

                     expect(static_cast<bool>(incomplete.invoke != nullptr));
                     expect(static_cast<bool>(incomplete.context == nullptr));
                     expect(static_cast<bool>(incomplete.release == nullptr));

                     // An owned callback is valid only when invoke and release are both set.
                     // The consumer must reject an incomplete entry instead of invoking it.
                 }};
