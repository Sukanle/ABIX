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
#include <cstddef>

export module abix.test.support;

import std.compat;
import skl.mics.utils;

// Plugin types are declared by their fixture modules. The test support only
// forward-declares them so the type tags below can be formed in any consumer.
export struct Resource;
export struct Config;
export struct Socket;
export struct CalcState;
export struct CalcConfig;
export struct SharedCounter;
export struct Player;

#define ABIX_TEST_TYPE_TAG(T, tag)                                                         \
    template<>                                                                             \
    struct skl::mics::utils::type_tag<T> {                                                 \
        static constexpr bool defined = true;                                              \
        static constexpr skl::mics::utils::hash64_t value = skl::mics::utils::cstr64(tag); \
    }

ABIX_TEST_TYPE_TAG(Resource, "dlltest::Resource");
ABIX_TEST_TYPE_TAG(Config, "dlltest::Config");
ABIX_TEST_TYPE_TAG(Socket, "dlltest::Socket");
ABIX_TEST_TYPE_TAG(CalcState, "math_dll::CalcState");
ABIX_TEST_TYPE_TAG(CalcConfig, "math_dll::CalcConfig");
ABIX_TEST_TYPE_TAG(SharedCounter, "math_dll::SharedCounter");
ABIX_TEST_TYPE_TAG(Player, "closed::Player");

#undef ABIX_TEST_TYPE_TAG

export namespace abix::test {

// A public projection of the closed_dll Player layout. The v1 and v2 fixtures
// must agree on these offsets; the tests compare them at runtime.
struct PlayerPublic {
    char reserved[16];
    int health;
    float x;
    float y;
};

static_assert(offsetof(PlayerPublic, health) == 16, "PlayerPublic::health offset must be 16");
static_assert(offsetof(PlayerPublic, x) == 20, "PlayerPublic::x offset must be 20");
static_assert(offsetof(PlayerPublic, y) == 24, "PlayerPublic::y offset must be 24");

bool file_exists(std::string_view path);
const char *hot_name(int index);
const char *cold_name(int index);
double ns();
std::string dll_path(std::string_view name);

// The object type is a template parameter so this header can stay free of the
// dll module and be used by any package's tests.
template<typename Object>
inline bool load_plugin(Object &lib, std::string_view name, std::string &reason) {
    const std::string path = dll_path(name);
    if (lib.load(path.c_str())) return true;
    reason = "cannot load plugin '" + path + "'";
    return false;
}

// A reader that stays inside the read side until released. Only the RCU tests
// use it, so it is defined in the RCU test source, not here.

}   // namespace abix::test
