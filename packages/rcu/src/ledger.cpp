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

module skl.abix.rcu;

#ifndef NDEBUG
namespace skl::abix::rcu::detail {

// Kept out of the module interface so the TLS object has internal linkage. An
// exported weak TLS definition on Mach-O goes through __thread_ptrs, whose
// weak-def coalescing is not reliable across images.
GuardLedger &guard_ledger() noexcept {
    static thread_local GuardLedger ledger;
    return ledger;
}

}   // namespace skl::abix::rcu::detail
#endif
