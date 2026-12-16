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

// The stateless C++ projection layer. Everything here is compiled by the
// consumer's toolchain and calls the C ABI for state; no type in this module
// owns a process-wide singleton or crosses a DLL boundary with STL storage.

export module skl.abix.proxy;

import std.compat;

export import :result;
export import :view;
export import :null;
export import :interface.contract;
export import :interface.catalog;
export import :interface.ref;
export import :interface.proxy;
export import :interface.declaration;

import skl.abix.rcu;
import skl.abix.runtime;

export namespace skl::abix::proxy {

// Explicit environment names. `process()` is the pre-created default handle;
// a host that creates another runtime can pass that handle instead.
using DomainProxy = rcu::DomainProxy;
using DomainGuard = rcu::LockGuard;

using View = contract::View;
using NullContract = contract::NullContract;
using LookupResult = contract::LookupResult;

// Additive value-based lookup. The out-parameter form stays the ABI-stable hot
// path; this overload is for call sites that want to compose the result.
inline std::expected<runtime::Index, LookupResult> find_expected(const contract::View &view, const char *name,
    runtime::NameHash name_hash, runtime::Sig sig, runtime::version_t version) noexcept {
    runtime::Index index{};
    const LookupResult result = view.find(name, name_hash, sig, version, index);
    if (result == LookupResult::OK) return index;
    return std::unexpected(result);
}

inline std::expected<runtime::Index, LookupResult> find_expected(
    const contract::View &view, const char *name, runtime::Sig sig, runtime::version_t version) noexcept {
    return find_expected(view, name, runtime::name_hash(name), sig, version);
}

}   // namespace skl::abix::proxy
