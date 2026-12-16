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
#include <stddef.h>
#include "SKL/ABIX/CABI/OwnerLease.h"

export module skl.abix.std:owned.span;
import std.compat;
import :span;

// An owned span is a borrowed view plus the owner that keeps its backing
// allocation alive. `view` can be passed to any `abix_span<T>` parameter without
// a copy; release the allocation exactly once through
// `owner.destroy(owner.object)`.
//
// The concrete instance, not the template, is the ABI entity:
// `abix_owned_span_i32` is the exported name for a span of int32_t.
export namespace skl::abix::std {

template<class T>
struct abix_owned_span {
    abix_span<T> view;
    abix_owner_handle owner;
};

}   // namespace skl::abix::std

static_assert(offsetof(skl::abix::std::abix_owned_span<int32_t>, view) == 0, "abix_owned_span layout changed");
static_assert(offsetof(skl::abix::std::abix_owned_span<int32_t>, owner) == sizeof(abix_span_i32),
    "abix_owned_span layout changed");
static_assert(sizeof(skl::abix::std::abix_owned_span<int32_t>) == sizeof(abix_span_i32) + sizeof(abix_owner_handle),
    "abix_owned_span layout changed");
static_assert(alignof(skl::abix::std::abix_owned_span<int32_t>) >= alignof(abix_owner_handle),
    "abix_owned_span alignment changed");
export using abix_owned_span_i32 = skl::abix::std::abix_owned_span<int32_t>;
