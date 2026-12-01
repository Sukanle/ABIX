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

// abix-runtime-diagnostics: process-wide diagnostic state.
//
// `dll::last_error()` used to be a header-local thread_local, so every DSO had
// its own slot and an error reported by a plugin was invisible to the host. The
// slot now lives here, once per thread for the process, while the accessor in
// DLL/Object.h stays inline.

#include "SKL/ABIX/Runtime/RuntimeABI.h"

#include <stdint.h>

#include "SKL/ABIX/DLL/CallError.h"

namespace {

struct ErrorSlot {
    skl::abix::dll::CallError value = skl::abix::dll::CallError::none;
};

}   // namespace

extern "C" {

ABIX_RUNTIME_API uint8_t *abix_runtime_last_error(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    thread_local ErrorSlot slot;
    return reinterpret_cast<uint8_t *>(&slot.value);
}

}   // extern "C"
