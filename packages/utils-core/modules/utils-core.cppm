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

// Stateless utilities: atomics, hashing, logging and synchronization. This
// package must not depend on the allocator or any process-wide state, so state
// owners (notably abix.state) can depend on it without a cycle.

export module skl.abix.utils.core;

export import :atomic;
export import :hash;
export import :log;
export import :sync;

export namespace skl::abix::utils {
void abix_utils_core_anchor() noexcept {}
}   // namespace skl::abix::utils
