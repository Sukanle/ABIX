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

// abix-runtime-pool: the process-wide hash-index slot-buffer recycle bin.
//
// It is a cache, not a correctness primitive, but a per-DSO copy would fragment
// the recycle pool and quietly remove the reload-path benefit it exists for, so
// it is one shared owner rather than header-local storage.

#include "SKL/ABIX/Runtime/RuntimeABI.h"

#include "SKL/ABIX/Runtime/Search.h"

namespace skl::abix::runtime {

struct RuntimeAccess {
    static SlotPool &process_instance() noexcept {
        static SlotPool pool;
        return pool;
    }
};

}   // namespace skl::abix::runtime

extern "C" {

ABIX_RUNTIME_API void *abix_runtime_slot_pool(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    return &skl::abix::runtime::RuntimeAccess::process_instance();
}

}   // extern "C"
