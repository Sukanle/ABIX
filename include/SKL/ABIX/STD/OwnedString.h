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
#ifndef SKL_ABIX_STD_OWNED_STRING_H
#define SKL_ABIX_STD_OWNED_STRING_H

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/STD/String.h"
#include "SKL/ABIX/Interface/OwnerLeaseABI.h"

// An owned string is a borrowed view plus the owner that keeps its backing
// allocation alive.  The consumer can pass `view` to any abix_str parameter
// without a copy, and releases the allocation exactly once through
// `owner.destroy(owner.object)`.
//
// abix_owned_str8/16/32 are the dynamic owned views.  abix_owned_text_<enc>
// are the typed ones; `bytes` has no typed owned view, matching String.h.

#ifdef __cplusplus
extern "C" {
#endif

// Owner envelope: flags must be zero, an owned/copied handle must carry both
// an object and a destroy entry, and a borrowed handle must not claim
// ownership.  module_instance may be 0 (unavailable).
static inline int abix_owner_handle_envelope_valid(abix_owner_handle owner) {
    if (owner.flags != 0) return 0;
    switch (owner.mode) {
        case ABIX_OWNER_BORROWED: return 1;
        case ABIX_OWNER_OWNED:
        case ABIX_OWNER_COPIED:   return owner.object != NULL && owner.destroy != NULL;
        default:                  return 0;
    }
}

typedef struct abix_owned_str8 {
    abix_str8 view;
    abix_owner_handle owner;
} abix_owned_str8;

typedef struct abix_owned_str16 {
    abix_str16 view;
    abix_owner_handle owner;
} abix_owned_str16;

typedef struct abix_owned_str32 {
    abix_str32 view;
    abix_owner_handle owner;
} abix_owned_str32;

#define ABIX_STR_DEFINE_OWNED_TEXT(name, view_type) \
    typedef struct name {                           \
        view_type view;                             \
        abix_owner_handle owner;                    \
    } name

ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_utf8, abix_text_utf8);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_ascii, abix_text_ascii);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_cp1252, abix_text_cp1252);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_gbk, abix_text_gbk);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_big5, abix_text_big5);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_cp932, abix_text_cp932);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_euc_jp, abix_text_euc_jp);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_cp949, abix_text_cp949);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_utf16le, abix_text_utf16le);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_utf16be, abix_text_utf16be);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_utf32le, abix_text_utf32le);
ABIX_STR_DEFINE_OWNED_TEXT(abix_owned_text_utf32be, abix_text_utf32be);

// Transitional aliases.  abix_owned_str_utf8 names the dynamic owned view;
// new code uses abix_owned_text_utf8.
typedef abix_owned_str8 abix_owned_str;
typedef abix_owned_str8 abix_owned_str_utf8;

#define ABIX_STR_ASSERT_OWNED_LAYOUT(name, view_type)                                                                 \
    ABIX_STR_STATIC_ASSERT(offsetof(name, view) == 0, #name " view offset");                                          \
    ABIX_STR_STATIC_ASSERT(                                                                                           \
        offsetof(name, owner) == ABIX_STR_ALIGN_UP(sizeof(view_type), ABIX_STR_ALIGNOF(abix_owner_handle)),           \
        #name " owner offset");                                                                                       \
    ABIX_STR_STATIC_ASSERT(                                                                                           \
        sizeof(name) == ABIX_STR_ALIGN_UP(offsetof(name, owner) + sizeof(abix_owner_handle), ABIX_STR_ALIGNOF(name)), \
        #name " size")

ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_str8, abix_str8);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_str16, abix_str16);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_str32, abix_str32);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_utf8, abix_text_utf8);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_ascii, abix_text_ascii);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_cp1252, abix_text_cp1252);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_gbk, abix_text_gbk);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_big5, abix_text_big5);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_cp932, abix_text_cp932);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_euc_jp, abix_text_euc_jp);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_cp949, abix_text_cp949);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_utf16le, abix_text_utf16le);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_utf16be, abix_text_utf16be);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_utf32le, abix_text_utf32le);
ABIX_STR_ASSERT_OWNED_LAYOUT(abix_owned_text_utf32be, abix_text_utf32be);

#define ABIX_STR_DEFINE_OWNED_WIDTH_HELPERS(name, view_type)                                          \
    ABIX_STR_NODISCARD static inline int name##_envelope_valid(name value) {                          \
        return view_type##_is_canonical(value.view) && abix_owner_handle_envelope_valid(value.owner); \
    }

#define ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(name, view_type)                                             \
    ABIX_STR_NODISCARD static inline int name##_envelope_valid(name value) {                            \
        return view_type##_envelope_valid(value.view) && abix_owner_handle_envelope_valid(value.owner); \
    }

ABIX_STR_DEFINE_OWNED_WIDTH_HELPERS(abix_owned_str8, abix_str8)
ABIX_STR_DEFINE_OWNED_WIDTH_HELPERS(abix_owned_str16, abix_str16)
ABIX_STR_DEFINE_OWNED_WIDTH_HELPERS(abix_owned_str32, abix_str32)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_utf8, abix_text_utf8)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_ascii, abix_text_ascii)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_cp1252, abix_text_cp1252)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_gbk, abix_text_gbk)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_big5, abix_text_big5)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_cp932, abix_text_cp932)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_euc_jp, abix_text_euc_jp)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_cp949, abix_text_cp949)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_utf16le, abix_text_utf16le)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_utf16be, abix_text_utf16be)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_utf32le, abix_text_utf32le)
ABIX_STR_DEFINE_OWNED_TEXT_HELPERS(abix_owned_text_utf32be, abix_text_utf32be)

#ifdef __cplusplus
}   // extern "C"
#endif

#endif   // SKL_ABIX_STD_OWNED_STRING_H
