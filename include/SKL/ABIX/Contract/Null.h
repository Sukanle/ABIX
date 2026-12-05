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
#ifndef SKL_ABIX_CONTRACT_NULL_H
#define SKL_ABIX_CONTRACT_NULL_H

#include "SKL/ABIX/Contract/Result.h"
#include "SKL/ABIX/Contract/View.h"

namespace skl::abix::contract {

// Raw-only contract. Every lookup is `not_found`, and there is no table to
// inspect. This lets a raw resolution path share the contract interface
// without fabricating an empty exported table.
class NullContract {
public:
    static constexpr NullContract instance() noexcept { return NullContract{}; }

    constexpr LookupResult find(
        const char *, runtime::name_hash_t, runtime::sig_t, runtime::version_t, runtime::index_t &out) const noexcept {
        out = ~runtime::index_t{0};
        return LookupResult::not_found;
    }

    constexpr LookupResult find(
        const char *, runtime::sig_t, runtime::version_t, runtime::index_t &out) const noexcept {
        out = ~runtime::index_t{0};
        return LookupResult::not_found;
    }

    constexpr const runtime::Entry *entry(runtime::index_t) const noexcept { return nullptr; }
    constexpr uint32_t count() const noexcept { return 0U; }
    constexpr const runtime::Table *table() const noexcept { return nullptr; }
    constexpr bool is_null() const noexcept { return true; }

    constexpr View view() const noexcept { return View::null(); }
    constexpr operator View() const noexcept { return View::null(); }
};

}   // namespace skl::abix::contract

#endif   // SKL_ABIX_CONTRACT_NULL_H
