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

export module skl.abix.bridge:reflect;
import skl.mics.comptime;
import skl.mics.runtime;
import skl.abix.runtime;
import skl.abix.dll;
import std.compat;

export namespace skl::abix::bridge {

template<runtime::Sig SigValue, runtime::NameHash NameHashValue>
struct FnEntryTag {
    static constexpr auto sig = SigValue;
    static constexpr auto name_hash = NameHashValue;
};

template<typename TypeList>
struct HasUniqueSigs;
template<>
struct HasUniqueSigs<skl::mics::ct::type_list<>> : std::true_type {};
template<typename T>
struct HasUniqueSigs<skl::mics::ct::type_list<T>> : std::true_type {};
template<typename T, typename U, typename... Rest>
struct HasUniqueSigs<skl::mics::ct::type_list<T, U, Rest...>> {
    template<typename V>
    struct SameSig {
        static constexpr bool value = (V::sig == T::sig);
    };
    static constexpr bool value = (skl::mics::ct::fp::count<skl::mics::ct::type_list<U, Rest...>, SameSig> == 0)
                               && HasUniqueSigs<skl::mics::ct::type_list<U, Rest...>>::value;
};

template<typename TypeList, runtime::Sig TargetSig>
struct FindBySig;
template<runtime::Sig TargetSig>
struct FindBySig<skl::mics::ct::type_list<>, TargetSig> {
    static constexpr int32_t index = -1;
};
template<typename T, typename... Rest, runtime::Sig TargetSig>
struct FindBySig<skl::mics::ct::type_list<T, Rest...>, TargetSig> {
    static constexpr int32_t index = (T::sig == TargetSig)
                                       ? 0
                                       : (FindBySig<skl::mics::ct::type_list<Rest...>, TargetSig>::index == -1
                                                 ? -1
                                                 : 1 + FindBySig<skl::mics::ct::type_list<Rest...>, TargetSig>::index);
};

using DynamicAny = skl::mics::rt::Any;

template<typename R, typename... Args>
inline DynamicAny dll_func_call_any(dll::Function<R(Args...)> &fn, Args... args) {
    if constexpr (std::is_void_v<R>) {
        (void)fn.call(args...);
        return DynamicAny{};
    } else {
        auto result = fn.call(args...);
        return result ? DynamicAny{static_cast<R &&>(*result)} : DynamicAny{};
    }
}

template<typename T>
inline T any_cast_val(const DynamicAny &a) {
    const T *p = a.try_cast<T>();
    return p ? *p : T{};
}

using DynamicRegistry = skl::mics::rt::Registry;

// Kept as a deprecated no-op.  A runtime::Table entry carries name/sig/version
// and an untyped function pointer, not enough information to build a typed
// MethodInvoker.  Reflected C++ types should register through SKL_RFD_AUTO or
// an explicit TypeInfo; untyped table entries need a caller-provided signature
// registry.
[[deprecated(
    "register_dll_table is not implemented; use SKL_RFD_AUTO for reflected types "
    "or register a typed TypeInfo explicitly")]]
inline void register_dll_table(const runtime::Table *t, const char *dll_name) {
    (void)t;
    (void)dll_name;
}

using DynamicTypeInfo = skl::mics::rt::TypeInfo;
using DynamicFieldAccessor = skl::mics::rt::FieldAccessor;
using DynamicFieldInfo = skl::mics::rt::FieldInfo;

template<typename T>
inline DynamicTypeInfo make_pod_type_info(const char *name) {
    static_assert(std::is_trivial_v<T>, "make_pod_type_info requires trivial types");
    DynamicTypeInfo ti;
    ti.name = name;
    ti.type_id = skl::mics::rt::type_id_of<T>();
    ti.kind = skl::mics::rt::Kind::Struct;
    ti.size = sizeof(T);
    return ti;
}

template<typename T, typename MemberT, size_t Offset>
inline DynamicFieldAccessor make_offset_field(const char *name) {
    DynamicFieldAccessor acc;
    acc.info = DynamicFieldInfo(name, skl::mics::rt::type_id_of<T>(), static_cast<uint32_t>(Offset),
        skl::mics::rt::FieldKind::MemberVar, skl::mics::rt::Visibility::Public);
    acc.info.size = sizeof(MemberT);
    acc.info.alignment = alignof(MemberT);
    acc.info.bit_width = sizeof(MemberT) * 8U;
    acc.getter = [](void *obj) -> void * { return static_cast<char *>(obj) + Offset; };
    acc.setter = [](void *obj, void *value) {
        *reinterpret_cast<MemberT *>(static_cast<char *>(obj) + Offset) = *static_cast<MemberT *>(value);
    };
    return acc;
}

}   // namespace skl::abix::bridge
