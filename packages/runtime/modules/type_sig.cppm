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

export module skl.abix.runtime:type.sig;
import std.compat;
import skl.abix.utils;
import skl.mics.utils;
import skl.abix.runtime.types;

export namespace skl::abix::runtime {

// Public customization point for a function-signature component. A layer that
// owns a type (the dll layer owns RefPtr/SharedPtr/Closure) specializes this
// trait; the runtime does not need to know those types.
template<typename T>
struct TypeSig {
    static constexpr Sig value = skl::mics::utils::type_hash<T>();
};

template<typename T>
constexpr Sig type_sig() noexcept {
    using U = std::conditional_t<std::is_reference_v<T>, T, std::remove_cv_t<T>>;
    return TypeSig<U>::value;
}

}   // namespace skl::abix::runtime
