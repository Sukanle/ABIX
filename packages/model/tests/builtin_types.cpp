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
#include <float.h>
#include <limits>
#include <wchar.h>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.model_tests_builtin_types;

import std.compat;

import skl.abix.model;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::model::canonical_type_id;
using skl::abix::model::TypeId;

using skl::abix::model::b8;
using skl::abix::model::bf16;
using skl::abix::model::c16;
using skl::abix::model::c32;
using skl::abix::model::c8;
using skl::abix::model::f128;
using skl::abix::model::f128ppc;
using skl::abix::model::f128x87;
using skl::abix::model::f16;
using skl::abix::model::f32;
using skl::abix::model::f64;
using skl::abix::model::i128;
using skl::abix::model::i16;
using skl::abix::model::i32;
using skl::abix::model::i64;
using skl::abix::model::i8;
using skl::abix::model::isize;
using skl::abix::model::ldouble;
using skl::abix::model::nchar;
using skl::abix::model::schar;
using skl::abix::model::u128;
using skl::abix::model::u16;
using skl::abix::model::u32;
using skl::abix::model::u64;
using skl::abix::model::u8;
using skl::abix::model::uchar;
using skl::abix::model::usize;
using skl::abix::model::v0;
using skl::abix::model::wchar;
using skl::abix::model::wint;

UTest case_2{
    "model.predefined_builtin_type_ids", tag{"[model][types]"}, [] {
        expect(static_cast<bool>(v0 == canonical_type_id("prim:void")));
        expect(static_cast<bool>(b8 == canonical_type_id("prim:bool")));

        expect(static_cast<bool>(i8 == canonical_type_id("prim:i8")));
        expect(static_cast<bool>(i16 == canonical_type_id("prim:i16")));
        expect(static_cast<bool>(i32 == canonical_type_id("prim:i32")));
        expect(static_cast<bool>(i64 == canonical_type_id("prim:i64")));
        expect(static_cast<bool>(i128 == canonical_type_id("prim:i128")));
        expect(static_cast<bool>(isize == (sizeof(void *) == 4 ? i32 : i64)));

        expect(static_cast<bool>(u8 == canonical_type_id("prim:u8")));
        expect(static_cast<bool>(u16 == canonical_type_id("prim:u16")));
        expect(static_cast<bool>(u32 == canonical_type_id("prim:u32")));
        expect(static_cast<bool>(u64 == canonical_type_id("prim:u64")));
        expect(static_cast<bool>(u128 == canonical_type_id("prim:u128")));
        expect(static_cast<bool>(usize == (sizeof(void *) == 4 ? u32 : u64)));

        const bool wint_signed = std::numeric_limits<wint_t>::is_signed;
        TypeId expected_wint = wint_signed ? i64 : u64;
        if (sizeof(wint_t) == 1)
            expected_wint = wint_signed ? i8 : u8;
        else if (sizeof(wint_t) == 2)
            expected_wint = wint_signed ? i16 : u16;
        else if (sizeof(wint_t) == 4)
            expected_wint = wint_signed ? i32 : u32;
        expect(static_cast<bool>(wint == expected_wint));

        expect(static_cast<bool>(f32 == canonical_type_id("prim:fieee32")));
        expect(static_cast<bool>(f64 == canonical_type_id("prim:fieee64")));
        expect(static_cast<bool>(f128 == canonical_type_id("prim:fieee128")));
        expect(static_cast<bool>(f128x87 == canonical_type_id("prim:fx87_80")));
        expect(static_cast<bool>(f128ppc == canonical_type_id("prim:fppc_double_double")));

        expect(static_cast<bool>(f16 == canonical_type_id("prim:fieee16")));
        expect(static_cast<bool>(bf16 == canonical_type_id("prim:fbf16")));

#if LDBL_MANT_DIG == 53
        expect(static_cast<bool>(ldouble == f64));
#elif LDBL_MANT_DIG == 64
    expect(static_cast<bool>(ldouble == f128x87));
#elif LDBL_MANT_DIG == 106
    expect(static_cast<bool>(ldouble == f128ppc));
#elif LDBL_MANT_DIG == 113
    expect(static_cast<bool>(ldouble == f128));
#else
#  error "unsupported long double ABI"
#endif

        expect(static_cast<bool>(
            nchar == canonical_type_id(std::numeric_limits<char>::is_signed ? "prim:char_s" : "prim:char_u")));
        expect(static_cast<bool>(schar == canonical_type_id("prim:schar")));
        expect(static_cast<bool>(uchar == canonical_type_id("prim:uchar")));
        expect(static_cast<bool>(
            wchar == canonical_type_id(std::numeric_limits<wchar_t>::is_signed ? "prim:wchar_s" : "prim:wchar_u")));

        expect(static_cast<bool>(c8 == canonical_type_id("prim:char8")));
        expect(static_cast<bool>(c16 == canonical_type_id("prim:char16")));
        expect(static_cast<bool>(c32 == canonical_type_id("prim:char32")));
    }};
