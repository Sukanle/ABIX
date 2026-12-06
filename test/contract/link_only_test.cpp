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

#include "SKL/ABIX/Contract/AbixTable.h"
#include "SKL/ABIX/Contract/Null.h"
#include "SKL/ABIX/Contract/View.h"

namespace {

using skl::abix::contract::LookupResult;
using skl::abix::contract::NullContract;
using skl::abix::contract::View;
using skl::abix::runtime::Entry;
using skl::abix::runtime::index_t;
using skl::abix::runtime::Table;

constexpr skl::abix::runtime::sig_t probe_sig = 0x1234U;
constexpr const Entry kEntries[] = {
    {"add", probe_sig, 0, 0, skl::abix::runtime::name_hash("add"), 0},
};
const Table kTable{1U, SKL_ABIX_TABLE_MAGIC, SKL_ABIX_TABLE_FORMAT_VERSION, 0U, kEntries};

}   // namespace

int main() {
    const View view = View::from_table(&kTable);
    if (view.count() != 1U) return 1;

    index_t out = ~index_t{0};
    if (view.find("add", probe_sig, 0, out) != LookupResult::ok || out != 0U) return 1;
    if (view.entry(out) == nullptr) return 1;

    out = ~index_t{0};
    if (view.find("add", probe_sig ^ 1U, 0, out) != LookupResult::sig_mismatch) return 1;

    out = ~index_t{0};
    if (view.find("missing", probe_sig, 0, out) != LookupResult::not_found) return 1;

    const View null_view = View::null();
    if (null_view.find("add", probe_sig, 0, out) != LookupResult::not_found) return 1;
    if (null_view.entry(0) != nullptr || null_view.count() != 0U) return 1;

    const NullContract null_contract = NullContract::instance();
    if (null_contract.find("add", probe_sig, 0, out) != LookupResult::not_found) return 1;

    const Table malformed{1U, 0U, SKL_ABIX_TABLE_FORMAT_VERSION, 0U, kEntries};
    const View bad = View::from_table(&malformed);
    if (bad.find("add", probe_sig, 0, out) != LookupResult::bad_Table) return 1;

    return 0;
}
