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

export module skl.abix.proxy:interface.declaration;
import :interface.proxy;
import std.compat;

export namespace skl::abix::poly {

// Adapters for existing C++ member functions. The generated function has the
// interface adapter shape: the object handle first, then the member's own
// parameters. A non-const member receives a const handle and removes const
// internally; a const member keeps it. This matches the `const void*` first
// parameter used by the declaration macros' generated proxies.
template<auto Member>
struct member_adapter;

// A single `noexcept(Noex)` parameter covers both throwing and non-throwing
// members. Separate `const` and `const noexcept` specializations are ambiguous
// under Clang's partial-ordering rules.
template<typename R, typename C, typename... Args, bool Noex, R (C::*Member)(Args...) noexcept(Noex)>
struct member_adapter<Member> {
    using function_type = R (*)(const void *, Args...);

    static R invoke(const void *self, Args... args) {
        auto *object = const_cast<C *>(static_cast<const C *>(self));
        return (object->*Member)(std::forward<Args>(args)...);
    }
};

template<typename R, typename C, typename... Args, bool Noex, R (C::*Member)(Args...) const noexcept(Noex)>
struct member_adapter<Member> {
    using function_type = R (*)(const void *, Args...);

    static R invoke(const void *self, Args... args) {
        return (static_cast<const C *>(self)->*Member)(std::forward<Args>(args)...);
    }
};

// Static member functions (and ordinary function pointers) have no implicit
// object. The interface adapter still accepts the object handle for a uniform
// calling convention, then ignores it and forwards the contract parameters.
// If the function itself already expects the handle, use interface_entry()
// directly instead of this adapter.
template<typename R, typename... Args, bool Noex, R (*Member)(Args...) noexcept(Noex)>
struct member_adapter<Member> {
    using function_type = R (*)(const void *, Args...);

    static R invoke(const void *self, Args... args) {
        (void)self;
        return Member(std::forward<Args>(args)...);
    }
};

}   // namespace skl::abix::poly
