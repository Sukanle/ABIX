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
#ifndef SKL_ABIX_CONTRACT_RESULT_H
#define SKL_ABIX_CONTRACT_RESULT_H

#include <stdint.h>

namespace skl::abix::contract {

// The outcome of a metadata lookup. This lives in the contract layer rather
// than Runtime/Search.h: a contract consumer must be able to inspect a table
// without pulling in the hash index, the process allocator or the runtime
// support library.
//
// The enumerator values are the historical runtime spelling and are part of
// the in-process compatibility surface; keep them stable.
enum class LookupResult : uint8_t {
    ok = 0,
    not_found = 1,
    sig_mismatch = 2,
    version_mismatch = 3,
    bad_Table = 4,
};

}   // namespace skl::abix::contract

#endif   // SKL_ABIX_CONTRACT_RESULT_H
