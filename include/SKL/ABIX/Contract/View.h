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
#ifndef SKL_ABIX_CONTRACT_VIEW_H
#define SKL_ABIX_CONTRACT_VIEW_H

#include <string.h>

#include "SKL/ABIX/Contract/Result.h"
#include "SKL/ABIX/Runtime/Type.h"

namespace skl::abix::contract {

// A non-owning view over an ABIX name+sig table.
//
// `View` deliberately does not include Runtime/Search.h: that header owns the
// hash index, pulls Util/Mem.h and therefore the process-wide allocator and
// `libabix-runtime`. A contract consumer only needs the table layout
// (Runtime/Type.h) and a linear lookup. Hosts that want the index keep using
// `runtime::HashIndex` / `runtime::find_index` from the dll layer.
//
// Lifetime: the table and its entries must outlive the view. `View` neither
// loads nor unloads a module.
class View {
public:
    constexpr View() noexcept = default;

    // Non-owning view of `table`. A null table produces the null contract.
    static constexpr View from_table(const runtime::Table *table) noexcept { return View(table); }

    // Always reports `not_found`, even for a null name. This is the raw-only
    // contract: there is deliberately no table to validate.
    static constexpr View null() noexcept { return View(nullptr); }

    LookupResult find(const char *name, runtime::name_hash_t name_hash, runtime::sig_t sig, runtime::version_t version,
        runtime::index_t &out) const noexcept {
        if (_table == nullptr) {
            out = invalid_index();
            return LookupResult::not_found;
        }
        if (name == nullptr || _table->magic != SKL_ABIX_TABLE_MAGIC) {
            out = invalid_index();
            return LookupResult::bad_Table;
        }
        bool version_seen = false;
        for (runtime::index_t i = 0; i < _table->count; ++i) {
            const runtime::Entry &entry = _table->entries[i];
            if (entry.name_hash != name_hash) continue;
            if (strcmp(entry.name, name) != 0) continue;
            if (version != 0 && entry.version != 0 && entry.version != version) {
                // Another version of the same name may follow; keep scanning and
                // report the mismatch only if no compatible entry exists.
                out = i;
                version_seen = true;
                continue;
            }
            if (entry.sig != sig) {
                out = i;
                return LookupResult::sig_mismatch;
            }
            out = i;
            return LookupResult::ok;
        }
        out = invalid_index();
        return version_seen ? LookupResult::version_mismatch : LookupResult::not_found;
    }

    LookupResult find(
        const char *name, runtime::sig_t sig, runtime::version_t version, runtime::index_t &out) const noexcept {
        return find(name, runtime::name_hash(name), sig, version, out);
    }

    const runtime::Entry *entry(runtime::index_t index) const noexcept {
        if (_table == nullptr || index >= _table->count) return nullptr;
        return &_table->entries[index];
    }

    uint32_t count() const noexcept { return _table != nullptr ? _table->count : 0U; }
    const runtime::Table *table() const noexcept { return _table; }
    bool is_null() const noexcept { return _table == nullptr; }

private:
    static constexpr runtime::index_t invalid_index() noexcept { return ~runtime::index_t{0}; }

    explicit constexpr View(const runtime::Table *table) noexcept
        : _table(table) {}

    const runtime::Table *_table = nullptr;
};

}   // namespace skl::abix::contract

#endif   // SKL_ABIX_CONTRACT_VIEW_H
