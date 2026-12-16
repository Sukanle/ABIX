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
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Search.h"

export module skl.abix.runtime:search;
import std.compat;
import skl.abix.utils;
import skl.abix.runtime.types;

export namespace skl::abix::runtime {

// ============================================================
// Linear scan (baseline)
// ============================================================

// `nh` is the name hash (`runtime::name_hash`). Callers that already know it
// (e.g. Function::resolve, which caches it) use this overload; the convenience
// overload below hashes `name` first.
inline LookupResult find_linear(
    const Table &t, const char *name, NameHash nh, Sig sig, version_t ver, Index &out) noexcept {
    return static_cast<LookupResult>(::abix_lookup_find_index(
        ::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t), nullptr, name, nh, sig, ver, &out));
}

inline LookupResult find_linear(const Table &t, const char *name, Sig sig, version_t ver, Index &out) noexcept {
    if (!name) {
        out = ~Index{0};
        return LookupResult::BAD_TABLE;
    }
    return find_linear(t, name, name_hash(name), sig, ver, out);
}

inline const Entry *lookup_linear(const Table &t, const char *name, NameHash nh, Sig sig) noexcept {
    return reinterpret_cast<const Entry *>(::abix_lookup_find_entry(
        ::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t), nullptr, name, nh, sig));
}

// ============================================================
// Hash index lookup
// ============================================================

inline LookupResult find_hash(
    const Table &t, const HashIndex &idx, const char *name, NameHash nh, Sig sig, version_t ver, Index &out) noexcept {
    if (!idx.valid()) {
        out = ~Index{0};
        return LookupResult::BAD_TABLE;
    }
    return static_cast<LookupResult>(
        ::abix_lookup_find_index(::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t),
            reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig, ver, &out));
}

inline LookupResult find_hash(
    const Table &t, const HashIndex &idx, const char *name, Sig sig, version_t ver, Index &out) noexcept {
    if (!name) {
        out = ~Index{0};
        return LookupResult::BAD_TABLE;
    }
    return find_hash(t, idx, name, name_hash(name), sig, ver, out);
}

inline const Entry *lookup_hash(const Table &t, const HashIndex &idx, const char *name, NameHash nh, Sig sig) noexcept {
    if (!idx.valid()) return nullptr;
    return reinterpret_cast<const Entry *>(::abix_lookup_find_entry(::abix_runtime_process(),
        reinterpret_cast<const ::abix_table *>(&t), reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig));
}

// ============================================================
// Auto-select: Linear for small Tables, HashIndex for large Tables
// ============================================================

inline LookupResult find_index(
    const Table &t, const HashIndex &idx, const char *name, NameHash nh, Sig sig, version_t ver, Index &out) noexcept {
    return static_cast<LookupResult>(
        ::abix_lookup_find_index(::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t),
            reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig, ver, &out));
}

inline LookupResult find_index(
    const Table &t, const HashIndex &idx, const char *name, Sig sig, version_t ver, Index &out) noexcept {
    if (!name) {
        out = ~Index{0};
        return LookupResult::BAD_TABLE;
    }
    return find_index(t, idx, name, name_hash(name), sig, ver, out);
}


}   // namespace skl::abix::runtime
