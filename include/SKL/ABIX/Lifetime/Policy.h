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
#ifndef SKL_ABIX_LIFETIME_POLICY_H
#define SKL_ABIX_LIFETIME_POLICY_H

#include <stdint.h>

namespace skl::abix::lifetime {

// The lifetime policy selected for one published object.
enum class Policy : uint8_t {
    rcu = 0,        // ABIX::rcu grace period; full reload safety
    rwlock = 1,     // shared/exclusive lock; writer blocks, readers do not serialize
    refcount = 2,   // active-call count; reload/unload fails while a call is active
    none = 3,       // caller-managed; no reload safety (UnsafeSlot)
};

// Result of a slot acquire or publish. `busy` means the policy refused the
// operation because the object cannot be retired safely right now.
enum class Outcome : uint8_t {
    ok = 0,
    not_loaded = 1,
    busy = 2,
    unavailable = 3,
};

// The slot owns the published object and calls this exactly once when it is no
// longer reachable. The callback is a plain function pointer (no context), the
// same shape RCU reclamation uses.
using ReclaimFn = void (*)(void *object) noexcept;

constexpr bool is_ok(Outcome outcome) noexcept { return outcome == Outcome::ok; }

}   // namespace skl::abix::lifetime

#endif   // SKL_ABIX_LIFETIME_POLICY_H
