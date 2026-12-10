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

import std.compat;

import skl.abix.dll;
import skl.abix.conf;
import skl.abix.utils;
import skl.abix.runtime;
import skl.abix.contract;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::TABLE_FORMAT_VERSION;
using skl::abix::TABLE_MAGIC;

using skl::abix::contract::LookupResult;
using skl::abix::contract::NullContract;
using skl::abix::contract::View;
using skl::abix::dll::Object;
using skl::abix::runtime::Entry;
using skl::abix::runtime::HashIndex;
using skl::abix::runtime::Index;
using skl::abix::runtime::Sig;
using skl::abix::runtime::Table;

using skl::abix::runtime::find_index;
using skl::abix::runtime::name_hash;
using skl::abix::utils::version;

UTest case_836{
    "contract::View agrees with the runtime linear lookup", tag{"[contract]"}, [] {
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()).ok())));
        const Table *table = lib.get_table();
        expect(fatal(static_cast<bool>(table != nullptr)));
        expect(fatal(static_cast<bool>(table->count > 0)));

        const View view = View::from_table(table);
        expect(static_cast<bool>(view.count() == table->count));

        // A zeroed index forces find_index onto its linear path, which is exactly
        // what View implements.
        HashIndex no_index;
        for (Index i = 0; i < table->count; ++i) {
            const auto &entry = table->entries[i];

            Index expected = ~Index{0};
            Index actual = ~Index{0};
            const LookupResult runtime_result =
                find_index(*table, no_index, entry.name, entry.name_hash, entry.sig, entry.version, expected);
            const LookupResult view_result = view.find(entry.name, entry.name_hash, entry.sig, entry.version, actual);

            expect(static_cast<bool>(view_result == runtime_result));
            expect(static_cast<bool>(actual == expected));
            if (view_result == LookupResult::OK) {
                expect(static_cast<bool>(view.entry(actual) == &entry));
            }
        }

        Index out = ~Index{0};
        expect(static_cast<bool>(view.find("abix_definitely_missing_symbol", 0, 0, out) == LookupResult::NOT_FOUND));
        expect(static_cast<bool>(view.entry(table->count) == nullptr));
    }};

UTest case_2187{
    "contract::View reports signature and version mismatches", tag{"[contract]"}, [] {
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("version_dll").c_str()).ok())));
        const Table *table = lib.get_table();
        expect(fatal(static_cast<bool>(table != nullptr)));
        expect(fatal(static_cast<bool>(table->count > 0)));

        const View view = View::from_table(table);
        const auto &entry = table->entries[0];

        Index out = ~Index{0};
        expect(static_cast<bool>(
            view.find(entry.name, entry.name_hash, entry.sig ^ 1U, entry.version, out) == LookupResult::SIG_MISMATCH));

        if (entry.version != 0) {
            out = ~Index{0};
            expect(static_cast<bool>(view.find(entry.name, entry.name_hash, entry.sig, entry.version + 1U, out)
                                     == LookupResult::VERSION_MISMATCH));
        }
    }};

UTest case_2915{"contract::View null and malformed tables are explicit", tag{"[contract]"}, [] {
                    static const Entry entries[] = {
                        {"add", 0x1234U, 0, 0, name_hash("add"), 0},
                    };
                    static const Table malformed{1U, 0U, TABLE_FORMAT_VERSION, 0U, entries};

                    Index out = ~Index{0};
                    const View null_view = View::null();
                    expect(static_cast<bool>(null_view.find("add", 0, 0, out) == LookupResult::NOT_FOUND));
                    expect(static_cast<bool>(null_view.entry(0) == nullptr));
                    expect(static_cast<bool>(null_view.count() == 0U));

                    const View bad = View::from_table(&malformed);
                    expect(static_cast<bool>(bad.find("add", 0, 0, out) == LookupResult::BAD_TABLE));
                    expect(static_cast<bool>(bad.find(nullptr, 0, 0, out) == LookupResult::BAD_TABLE));
                }};

UTest case_3633{"contract::View continues past an incompatible version", tag{"[contract]"}, [] {
                    constexpr Sig sig_v1 = 0X10U;
                    constexpr Sig sig_v2 = 0X20U;
                    const auto v1 = version("1.0");
                    const auto v2 = version("2.0");
                    const auto v3 = version("3.0");
                    static const Entry entries[] = {
                        {"log", sig_v1, v1, 0, name_hash("log"), 0},
                        {"log", sig_v2, v2, 0, name_hash("log"), 0},
                    };
                    static const Table table{2U, TABLE_MAGIC, TABLE_FORMAT_VERSION, 0U, entries};

                    const View view = View::from_table(&table);
                    Index out = ~Index{0};
                    expect(static_cast<bool>(view.find("log", sig_v2, v2, out) == LookupResult::OK));
                    expect(static_cast<bool>(out == 1U));

                    out = ~Index{0};
                    expect(static_cast<bool>(view.find("log", sig_v2, v3, out) == LookupResult::VERSION_MISMATCH));
                }};

UTest case_4572{"contract::NullContract never resolves", tag{"[contract]"}, [] {
                    const NullContract null_contract = NullContract::instance();
                    Index out = ~Index{0};
                    expect(static_cast<bool>(null_contract.find("add", 0, 0, out) == LookupResult::NOT_FOUND));
                    expect(static_cast<bool>(out == ~Index{0}));
                    expect(static_cast<bool>(null_contract.entry(0) == nullptr));
                    expect(static_cast<bool>(null_contract.count() == 0U));

                    const View view = null_contract;
                    expect(static_cast<bool>(view.find("add", 0, 0, out) == LookupResult::NOT_FOUND));
                }};
