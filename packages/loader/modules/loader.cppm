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

export module skl.abix.loader;

import std.compat;

export import :allocator;
export import :options;
export import :module;
export import :resolver;
export import :image.resolver;

export namespace skl::abix::loader {

// Stable `loader_id` for a backend name from a plugin policy. Empty names and
// the historical built-in spellings map to 0 (the OS loader). Everything else
// uses FNV-1a 32 over the UTF-8 bytes; a zero digest is remapped to 1 so it can
// never alias the built-in id. Registration still rejects collisions with BUSY.
[[nodiscard]] inline uint32_t id_from_name(const char *name) noexcept {
    if (name == nullptr || name[0] == '\0') return 0U;
    const auto equals = [](const char *lhs, const char *rhs) noexcept {
        while (*lhs != '\0' && *lhs == *rhs) {
            ++lhs;
            ++rhs;
        }
        return *lhs == *rhs;
    };
    if (equals(name, "builtin") || equals(name, "os") || equals(name, "dlopen")) return 0U;
    uint32_t hash = 0X811C9DC5U;
    for (const auto *p = reinterpret_cast<const unsigned char *>(name); *p != 0; ++p) {
        hash ^= static_cast<uint32_t>(*p);
        hash *= 0X01000193U;
    }
    return hash == 0U ? 1U : hash;
}

}   // namespace skl::abix::loader
