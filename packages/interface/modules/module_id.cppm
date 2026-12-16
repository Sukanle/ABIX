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

export module skl.abix.interface:module.id;
import std.compat;
import :module;

export namespace skl::abix::poly {

// A fresh instance id for every load. Monotonic; never reused. The counter is
// process-wide in libabix-runtime, not a header-local static: two hidden DSOs
// must not both hand out id 1.
//
// This helper belongs to the loader layer. The contract layer (`Contract.h`
// through `Owner.h`) carries a `ModuleInstanceId` in `ModuleControl` but never
// allocates one, so it stays free of a compile-time Runtime dependency. A loader
// assigns the id before registration; `ModuleCatalog` rejects an id-less control
// with `ModuleStatus::invalid_id`.
inline ModuleInstanceId next_module_instance_id() noexcept {
    return ::abix_runtime_next_module_id(::abix_runtime_process());
}

}   // namespace skl::abix::poly
