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
#include <catch2/catch_test_macros.hpp>

#include "SKL/ABIX/Contract/AbixTable.h"
#include "SKL/ABIX/Contract/Null.h"
#include "SKL/ABIX/Contract/View.h"
#include "SKL/ABIX/DLL/Object.h"
#include "SKL/ABIX/Runtime/Search.h"
#include "dlls/plugin_path.h"

namespace {

using skl::abix::contract::LookupResult;
using skl::abix::contract::NullContract;
using skl::abix::contract::View;
using skl::abix::runtime::index_t;
using skl::abix::runtime::Table;

}   // namespace

TEST_CASE("contract::View agrees with the runtime linear lookup", "[contract]") {
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()).ok());
    const Table *table = lib.get_table();
    REQUIRE(table != nullptr);
    REQUIRE(table->count > 0);

    const View view = View::from_table(table);
    CHECK(view.count() == table->count);

    // A zeroed index forces find_index onto its linear path, which is exactly
    // what View implements.
    skl::abix::runtime::HashIndex no_index;
    for (index_t i = 0; i < table->count; ++i) {
        const auto &entry = table->entries[i];

        index_t expected = ~index_t{0};
        index_t actual = ~index_t{0};
        const LookupResult runtime_result = skl::abix::runtime::find_index(
            *table, no_index, entry.name, entry.name_hash, entry.sig, entry.version, expected);
        const LookupResult view_result = view.find(entry.name, entry.name_hash, entry.sig, entry.version, actual);

        CHECK(view_result == runtime_result);
        CHECK(actual == expected);
        if (view_result == LookupResult::ok) {
            CHECK(view.entry(actual) == &entry);
        }
    }

    index_t out = ~index_t{0};
    CHECK(view.find("abix_definitely_missing_symbol", 0, 0, out) == LookupResult::not_found);
    CHECK(view.entry(table->count) == nullptr);
}

TEST_CASE("contract::View reports signature and version mismatches", "[contract]") {
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("version_dll").c_str()).ok());
    const Table *table = lib.get_table();
    REQUIRE(table != nullptr);
    REQUIRE(table->count > 0);

    const View view = View::from_table(table);
    const auto &entry = table->entries[0];

    index_t out = ~index_t{0};
    CHECK(view.find(entry.name, entry.name_hash, entry.sig ^ 1U, entry.version, out) == LookupResult::sig_mismatch);

    if (entry.version != 0) {
        out = ~index_t{0};
        CHECK(view.find(entry.name, entry.name_hash, entry.sig, entry.version + 1U, out)
              == LookupResult::version_mismatch);
    }
}

TEST_CASE("contract::View null and malformed tables are explicit", "[contract]") {
    static const skl::abix::runtime::Entry entries[] = {
        {"add", 0x1234U, 0, 0, skl::abix::runtime::name_hash("add"), 0},
    };
    static const Table malformed{1U, 0U, SKL_ABIX_TABLE_FORMAT_VERSION, 0U, entries};

    index_t out = ~index_t{0};
    const View null_view = View::null();
    CHECK(null_view.find("add", 0, 0, out) == LookupResult::not_found);
    CHECK(null_view.entry(0) == nullptr);
    CHECK(null_view.count() == 0U);

    const View bad = View::from_table(&malformed);
    CHECK(bad.find("add", 0, 0, out) == LookupResult::bad_Table);
    CHECK(bad.find(nullptr, 0, 0, out) == LookupResult::bad_Table);
}

TEST_CASE("contract::View continues past an incompatible version", "[contract]") {
    constexpr skl::abix::runtime::sig_t sig_v1 = 0x10U;
    constexpr skl::abix::runtime::sig_t sig_v2 = 0x20U;
    const auto v1 = skl::abix::util::version("1.0");
    const auto v2 = skl::abix::util::version("2.0");
    const auto v3 = skl::abix::util::version("3.0");
    static const skl::abix::runtime::Entry entries[] = {
        {"log", sig_v1, v1, 0, skl::abix::runtime::name_hash("log"), 0},
        {"log", sig_v2, v2, 0, skl::abix::runtime::name_hash("log"), 0},
    };
    static const Table table{2U, SKL_ABIX_TABLE_MAGIC, SKL_ABIX_TABLE_FORMAT_VERSION, 0U, entries};

    const View view = View::from_table(&table);
    index_t out = ~index_t{0};
    CHECK(view.find("log", sig_v2, v2, out) == LookupResult::ok);
    CHECK(out == 1U);

    out = ~index_t{0};
    CHECK(view.find("log", sig_v2, v3, out) == LookupResult::version_mismatch);
}

TEST_CASE("contract::NullContract never resolves", "[contract]") {
    const NullContract null_contract = NullContract::instance();
    index_t out = ~index_t{0};
    CHECK(null_contract.find("add", 0, 0, out) == LookupResult::not_found);
    CHECK(out == ~index_t{0});
    CHECK(null_contract.entry(0) == nullptr);
    CHECK(null_contract.count() == 0U);

    const View view = null_contract;
    CHECK(view.find("add", 0, 0, out) == LookupResult::not_found);
}
