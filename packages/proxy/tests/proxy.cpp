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
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.proxy_tests_proxy;

import std.compat;

import skl.abix.conf;
import skl.abix.proxy;
import skl.abix.proxy;
import skl.abix.runtime;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::UTest;

using skl::abix::contract::View;
using skl::abix::proxy::DomainGuard;
using skl::abix::proxy::DomainProxy;
using skl::abix::proxy::find_expected;
using skl::abix::runtime::Entry;
using skl::abix::runtime::Table;

namespace {

constexpr skl::abix::runtime::Sig kSig = 0X1234U;
constexpr const Entry kEntries[] = {
    {"add", kSig, 0, 0, skl::abix::runtime::name_hash("add"), 0},
};
const Table kTable{1U, skl::abix::TABLE_MAGIC, skl::abix::TABLE_FORMAT_VERSION, 0U, kEntries};

}   // namespace

UTest proxy_find_expected{"find_expected turns lookup outcomes into values", [] {
                              const View view = View::from_table(&kTable);

                              const auto found = find_expected(view, "add", kSig, 0);
                              expect(found.has_value());
                              expect(*found == 0U);

                              const auto missing = find_expected(view, "missing", kSig, 0);
                              expect(!missing.has_value());
                              expect(missing.error() == skl::abix::contract::LookupResult::NOT_FOUND);

                              const auto mismatch = find_expected(view, "add", kSig ^ 1U, 0);
                              expect(!mismatch.has_value());
                              expect(mismatch.error() == skl::abix::contract::LookupResult::SIG_MISMATCH);
                          }};

UTest proxy_domain_handle{
    "DomainProxy names the same process-wide domain", [] {
        expect(DomainProxy::process().native_domain() == ::abix_runtime_domain_handle(::abix_runtime_process()));

        DomainGuard guard(DomainProxy::process());
        expect(guard.valid());
        expect(DomainProxy::process().thread_epoch() != 0);
    }};
