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

export module skl.abix.contract:null;
import std.compat;
import skl.abix.contract.result;
import :view;

export namespace skl::abix::contract {

// Raw-only contract. Every lookup is `not_found`, and there is no table to
// inspect. This lets a raw resolution path share the contract interface
// without fabricating an empty exported table.
class NullContract {
public:
    static constexpr NullContract instance() noexcept { return NullContract{}; }

    constexpr LookupResult find(
        const char *, runtime::NameHash, runtime::Sig, runtime::version_t, runtime::Index &out) const noexcept {
        out = ~runtime::Index{0};
        return LookupResult::NOT_FOUND;
    }

    constexpr LookupResult find(const char *, runtime::Sig, runtime::version_t, runtime::Index &out) const noexcept {
        out = ~runtime::Index{0};
        return LookupResult::NOT_FOUND;
    }

    constexpr const runtime::Entry *entry(runtime::Index) const noexcept { return nullptr; }
    constexpr uint32_t count() const noexcept { return 0U; }
    constexpr const runtime::Table *table() const noexcept { return nullptr; }
    constexpr bool is_null() const noexcept { return true; }

    constexpr View view() const noexcept { return View::null(); }
    constexpr operator View() const noexcept { return View::null(); }
};

}   // namespace skl::abix::contract
