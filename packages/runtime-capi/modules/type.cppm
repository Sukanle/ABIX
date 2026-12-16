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

export module skl.abix.runtime.capi.types:type;
import std.compat;
import skl.abix.utils;
import skl.abix.conf;

export namespace skl::abix::runtime {

using Sig = skl::abix::utils::ABIHash;
using NameHash = uint32_t;
using sig_t = Sig;
using name_hash_t = NameHash;
using version_t = uint64_t;
using Index = uint32_t;
using index_t = Index;

// The ABI name+sig table's name hash. FNV-1a keeps its 64-bit accumulator and the
// result is folded to 32 bits with `h ^ (h >> 32)`: the 64-bit multiply chain is
// what produces the low-bit avalanche, and the fold spreads the high bits into
// the low bits that `HashIndex` probes with (`hash & mask`).
//
// Chosen by measuring average probe length offline over the real 1020-name
// hotcache population at the index's actual capacity (2048):
//   fold  h ^ (h >> 32)    1.298 avg / 7 worst / 304 insert collisions   <- this
//   low32 h & 0xffffffff   1.375 / 8 / 383
//   fnv1a32 native         1.749 / 18 / 764
//   high32 h >> 32        62.067 / 128 / 62288
// An extra finalizer (fmix32) makes it worse, and a native 32-bit FNV loses the
// 64-bit chain's mixing, so the fold is the optimum here. It costs one extra
// shift+xor per hash and no memory-layout change.
//
// This is the ABI table's name hash. The same FNV-1a engine is used by the
// function signature identity in Util/AbiHash.h.
inline constexpr NameHash name_hash(const char *s) noexcept {
    const skl::abix::utils::ABIHash h =
        s != nullptr ? skl::abix::utils::cstr64(s) : skl::abix::utils::ABI_FNV1A_OFFSET_BASIS;
    return static_cast<NameHash>(h ^ (h >> 32));
}

struct Entry {
    const char *name;
    Sig sig;
    version_t version;
    uintptr_t fnptr;
    NameHash name_hash;
    uint32_t flags;
};
struct Table {
    uint32_t count;
    uint32_t magic;
    uint32_t format_version;
    uint32_t reserved;
    const Entry *entries;
};

template<size_t N>
inline const Table *make_table(const Entry (&arr)[N]) noexcept {
    static const Table t{static_cast<uint32_t>(N), TABLE_MAGIC, TABLE_FORMAT_VERSION, 0U, arr};
    return &t;
}

}   // namespace skl::abix::runtime
