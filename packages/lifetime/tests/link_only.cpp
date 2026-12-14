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
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.lifetime_tests_link_only;

import skl.abix.lifetime;
import std.compat;

namespace {

using skl::abix::lifetime::Outcome;

struct Probe {
    int id = 0;
};

void reclaim(void *object) noexcept { delete static_cast<Probe *>(object); }

template<typename Slot>
int exercise(Slot &slot) {
    if (slot.publish(new Probe{3}) != Outcome::OK) return 1;
    {
        auto handle = slot.acquire();
        if (!handle || handle->id != 3) return 1;
    }
    if (slot.unload() != Outcome::OK) return 1;
    if (slot.unload() != Outcome::NOT_LOADED) return 1;
    return 0;
}

}   // namespace

int main() {
    skl::abix::lifetime::RwLockSlot<Probe> rwlock(reclaim);
    if (exercise(rwlock) != 0) return 1;

    skl::abix::lifetime::RefCountSlot<Probe> refcount(reclaim);
    if (exercise(refcount) != 0) return 1;

    skl::abix::lifetime::UnsafeSlot<Probe> unsafe(reclaim);
    if (exercise(unsafe) != 0) return 1;

    return 0;
}
