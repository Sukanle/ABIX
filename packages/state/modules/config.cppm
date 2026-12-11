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
 *
 * An upper bound on how long a grace-period wait may take.
 *
 * `Deadline` says how long to wait, never what to do when the wait runs out: a
 * timeout means "the grace period was not proven", and acting on it is the
 * caller's decision (see `Domain::synchronize_until`). Callers that measured a
 * frame budget should convert it to milliseconds themselves; ABIX takes no frame
 * or wall-clock input from the host.
 */

module;

export module skl.abix.rcu.core:config;
import std.compat;

export namespace skl::abix::rcu::core {

enum class State : uint32_t {
    ACTIVE = 0,
    RETIRING = 1,
    ZOMBIE = 2,
};

}   // namespace skl::abix::rcu::core
