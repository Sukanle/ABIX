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

export module skl.abix.dll:fn.sig;
import std.compat;
import skl.abix.runtime;
import skl.abix.utils;
import skl.mics.utils;
import :ptr.shared;
import :ptr.ref;
import :ptr.unique;

namespace skl::abix::runtime {

template<typename T>
struct TypeSig<dll::UniquePtr<T>> {
    static constexpr Sig value =
        skl::abix::utils::mix(skl::abix::utils::cstr64("skl::abix::dll::UniquePtr"), skl::mics::utils::type_hash<T>());
};

template<typename T>
struct TypeSig<dll::RefPtr<T>> {
    static constexpr Sig value =
        skl::abix::utils::mix(skl::abix::utils::cstr64("skl::abix::dll::RefPtr"), skl::mics::utils::type_hash<T>());
};

template<typename T>
struct TypeSig<dll::SharedPtr<T>> {
    static constexpr Sig value =
        skl::abix::utils::mix(skl::abix::utils::cstr64("skl::abix::dll::SharedPtr"), skl::mics::utils::type_hash<T>());
};

template<typename R, typename... Args>
struct TypeSig<runtime::Closure<R(Args...)>> {
    static constexpr Sig value = [] {
        Sig h = skl::abix::utils::cstr64("skl::abix::runtime::Closure");
        h = skl::abix::utils::mix(h, skl::mics::utils::type_hash<R>());
        Sig acc = 0;
        ((acc = skl::abix::utils::mix(acc, skl::mics::utils::type_hash<std::remove_cv_t<Args>>())), ...);
        return skl::abix::utils::mix(h, acc);
    }();
};

}   // namespace skl::abix::runtime

export namespace skl::abix {
template<typename T>
constexpr runtime::Sig type_sig() {
    using U = std::conditional_t<std::is_reference_v<T>, T, std::remove_cv_t<T>>;
    return runtime::type_sig<U>();
}

namespace dll {

template<typename Sig, skl::abix::cc::tag C = skl::abix::cc::tag::Cdecl>
struct FnSig;
template<skl::abix::cc::tag C, typename Sig>
struct FnSigCC;

namespace detail {
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigImpl {
    static constexpr runtime::Sig value = [] {
        auto h = static_cast<runtime::Sig>(skl::abix::utils::compute_fn_hash<type_sig<Ret>(), type_sig<Args>()...>());
        h = skl::abix::utils::mix(h, static_cast<runtime::Sig>(static_cast<uint8_t>(C)) * 0X10001ULL);
        return h;
    }();
};
}   // namespace detail

template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret (*)(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};

// A variadic function is a distinct ABI identity from the same fixed prefix:
// `int(int)` and `int(int, ...)` must not resolve to the same table entry, and a
// generated binding must not give both the same symbol name.
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(Args..., ...)> : detail::FnSigImpl<C, Ret, Args...> {
    static constexpr runtime::Sig value =
        skl::abix::utils::mix(detail::FnSigImpl<C, Ret, Args...>::value, skl::abix::utils::cstr64("variadic"));
};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret (*)(Args..., ...)> : FnSigCC<C, Ret(Args..., ...)> {};

#if defined(_MSC_VER) && !defined(_M_X64)
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__cdecl)(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__cdecl *)(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__stdcall)(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__stdcall *)(Args...)> : detail::FnSigImpl<C, Ret, Args...> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__cdecl)(Args..., ...)> : FnSigCC<C, Ret(Args..., ...)> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__cdecl *)(Args..., ...)> : FnSigCC<C, Ret(Args..., ...)> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__stdcall)(Args..., ...)> : FnSigCC<C, Ret(Args..., ...)> {};
template<skl::abix::cc::tag C, typename Ret, typename... Args>
struct FnSigCC<C, Ret(__stdcall *)(Args..., ...)> : FnSigCC<C, Ret(Args..., ...)> {};
#endif

template<typename Sig, skl::abix::cc::tag C>
struct FnSig : FnSigCC<C, Sig> {};

template<typename Sig, skl::abix::cc::tag C = skl::abix::cc::tag::Cdecl>
inline constexpr auto FnSigV = FnSig<Sig, C>::value;

template<skl::abix::cc::tag C, typename R, typename... Args>
struct FnSigCC<C, runtime::Closure<R(Args...)>> : detail::FnSigImpl<C, runtime::Closure<R(Args...)>> {};
}   // namespace dll
}   // namespace skl::abix
