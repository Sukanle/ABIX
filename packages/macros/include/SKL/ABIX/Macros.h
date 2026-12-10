#ifndef SKL_ABIX_MACROS_H
#define SKL_ABIX_MACROS_H

/* ABIX macro surface: C/C++ compatible. No declarations belong here. */

/* ---- include/SKL/ABIX/Util/Config.h ---- */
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

// ABIX's runtime is header-only: there is no ABIX shared library whose public
// symbols need import/export decoration. What does need an export annotation is
// the provider side of the module ABI: the fixed C entry points
// (`abi_get_table`, `abix_module_query`) and provider handles that a consumer
// resolves through `dlsym` / `GetProcAddress`.
//
// ABIX uses one macro for those definitions. On Windows every use in this
// codebase is a definition inside a provider DLL, so `dllexport` is
// unconditional; consumers never link these symbols directly. On ELF/Mach-O the
// attribute keeps the entry visible even when the provider builds with
// `-fvisibility=hidden` (as the plugin targets do).
#if defined(SKL_ABIX_WINDOWS)
#  define SKL_ABIX_DLL_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#  define SKL_ABIX_DLL_EXPORT __attribute__((visibility("default")))
#else
#  define SKL_ABIX_DLL_EXPORT
#endif

#ifndef SKL_NO_DEPRECATED
#  define SKL_DEPRECATED(msg) [[deprecated(msg)]]
#endif

#define SKL_ABIX_MAGIC64 0XFDFDFDFDFDFDFDFDULL   // FD -> Failed

#include <stdint.h>   // IWYU pragma: keep

// Compile-time logging switches (zero overhead when disabled):
// #define ABIX_DISABLE_LOGGING               // Completely disable all logging
// #define ABIX_DISABLE_LOG_LEVEL_DEBUG      // Disable Debug-level logs
// #define ABIX_DISABLE_LOG_LEVEL_INFO       // Disable Info-level logs
// #define ABIX_DISABLE_LOG_LEVEL_WARNING    // Disable Warning-level logs
// #define ABIX_DISABLE_LOG_LEVEL_ERROR      // Disable Error-level logs
//
// Runtime threshold and sink: skl::abix::utils::set_log_level() /
// set_log_record_sink(). Logging is diagnostic only; errors are returned independently.
// The convenience LogState is always thread-safe. A fixed-sink/single-threaded
// host uses the explicit SingleThreadedLogState type instead of a global macro.

/* ---- include/SKL/ABIX/Util/Version.h ---- */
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

// ABIX version system.
//
// Every ABIX version is one unsigned integer, packed as
//
//   major * 10'000'000 + minor * 100'000 + patch
//
// `major` and `minor` are reduced to two decimal digits, `patch` to five, so
// the value fits a `uint32_t` and still orders correctly across releases:
//
//   SKL_ABIX_VERSION_NUMBER(0, 4, 0) == 400000
//
// `SKL_ABIX_PROJECT_VERSION` is the release version and
// `SKL_ABIX_FORMAT_VERSION` is the `.abix` container generation. They are
// independent: the container restarts its numbering at 0.4.0 and only moves
// when the wire layout changes.
//
// `SKL_ABIX_VERSION(x)` is a different, older macro: it hashes a version
// string into a DLL entry token (see `SKL/ABIX/DLL/Export.h`). The release
// version is spelled `SKL_ABIX_PROJECT_VERSION` to keep the two apart.
//
// This header is the single source of truth. CMake reads the three
// `*_VERSION_MAJOR/MINOR/PATCH` triples from here (see CMakeLists.txt), so the
// numeric macros, `ABIX_VERSION` in the installed package and the version
// string cannot drift apart.

// Pack a semantic version into one unsigned integer. `major` and `minor` are
// reduced to two decimal digits, `patch` to five.
// clang-format off
// The literals are spelled without C++14 digit separators so this header also
// compiles as C11 (the C ABI headers include it). clang-format would otherwise
// insert them.
#define SKL_ABIX_VERSION_NUMBER(major, minor, patch) \
    ((((major) % 100U) * 10000000U) + (((minor) % 100U) * 100000U) + ((patch) % 100000U))
// clang-format on

// clang-format off
// Plain literals keep this header valid C11; see the note in Version.h.
#define SKL_ABIX_STRINGIFY_DETAIL(value) #value
#define SKL_ABIX_STRINGIFY(value) SKL_ABIX_STRINGIFY_DETAIL(value)

// Build a "MAJOR.MINOR.PATCH" string from a component's triple. The triple
// must be plain decimal macro values so the stringification stays valid in C11.
#define SKL_ABIX_VERSION_STRING_TRIPLE(major, minor, patch) \
    SKL_ABIX_STRINGIFY(major) "." SKL_ABIX_STRINGIFY(minor) "." SKL_ABIX_STRINGIFY(patch)

// Project version. Bump the triple and re-run the build; the CMake project
// version, `ABIX_VERSION` and `SKL_ABIX_PROJECT_VERSION_STRING` follow
// automatically.
// The digits carry no `U` suffix: the stringification below turns them into the
// version string verbatim.
#define SKL_ABIX_VERSION_MAJOR 0
#define SKL_ABIX_VERSION_MINOR 6
#define SKL_ABIX_VERSION_PATCH 0

#define SKL_ABIX_PROJECT_VERSION \
    SKL_ABIX_VERSION_NUMBER(SKL_ABIX_VERSION_MAJOR, SKL_ABIX_VERSION_MINOR, SKL_ABIX_VERSION_PATCH)

#define SKL_ABIX_PROJECT_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(SKL_ABIX_VERSION_MAJOR, SKL_ABIX_VERSION_MINOR, SKL_ABIX_VERSION_PATCH)

// `.abix` container format generation. Restarted at 0.4.0; the previous
// `u16` counter is no longer read or written. Bump the patch when the container
// layout changes without breaking the project version contract.
#define SKL_ABIX_FORMAT_VERSION_MAJOR 0
#define SKL_ABIX_FORMAT_VERSION_MINOR 4
#define SKL_ABIX_FORMAT_VERSION_PATCH 0

#define SKL_ABIX_FORMAT_VERSION \
    SKL_ABIX_VERSION_NUMBER(SKL_ABIX_FORMAT_VERSION_MAJOR, SKL_ABIX_FORMAT_VERSION_MINOR, SKL_ABIX_FORMAT_VERSION_PATCH)

/* ---- include/SKL/ABIX/Util/Tsan.h ---- */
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

// Minimal ThreadSanitizer lock annotations.
//
// ABIX's locks are plain integers driven by `__atomic` builtins (see
// Util/Atomic.h), not `pthread_mutex_t`/`std::mutex`. TSAN cannot infer a
// happens-before edge from a custom spinlock, so it reports the plain fields the
// lock protects as racy even when the algorithm is correct. Telling TSAN about
// the acquire/release points keeps the signal useful without changing the lock
// implementation or its cross-CRT layout.
//
// The hooks are no-ops outside a TSAN build. GCC defines __SANITIZE_THREAD__;
// Clang exposes __has_feature(thread_sanitizer).

#if defined(__SANITIZE_THREAD__)
#  define SKL_ABIX_TSAN_ENABLED 1
#elif defined(__has_feature)
#  if __has_feature(thread_sanitizer)
#    define SKL_ABIX_TSAN_ENABLED 1
#  endif
#endif

#ifdef SKL_ABIX_TSAN_ENABLED
extern "C" void __tsan_acquire(void *);
extern "C" void __tsan_release(void *);
#  define SKL_ABIX_TSAN_ACQUIRE(lock) __tsan_acquire(static_cast<void *>(lock))
#  define SKL_ABIX_TSAN_RELEASE(lock) __tsan_release(static_cast<void *>(lock))
#else
#  define SKL_ABIX_TSAN_ACQUIRE(lock) ((void)0)
#  define SKL_ABIX_TSAN_RELEASE(lock) ((void)0)
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  define SKL_ABIX_CALL_CDECL __cdecl
#  define SKL_ABIX_CALL_STDCALL __stdcall
#else
#  define SKL_ABIX_CALL_CDECL
#  define SKL_ABIX_CALL_STDCALL
#endif

#define SKL_ABIX_ENTRY_HOT 0X1U
#ifndef STATIC_TYPE_TAG
#  define STATIC_TYPE_TAG(T, tag)                                                              \
      template<>                                                                               \
      struct skl::mics::utils::type_tag<T> {                                                   \
          static constexpr bool defined = true;                                                \
          static constexpr skl::mics::utils::hash64_t value = skl::mics::utils::cstr64(tag);   \
      }
#endif
#define SKL_ABIX_TYPE_TAG(T, tag) STATIC_TYPE_TAG(T, tag)

/* ---- DLL calling-convention macros ---- */
#define SKL_ABIX_CCPICK_Cdecl ::skl::abix::cc::tag::Cdecl
#define SKL_ABIX_CCPICK_Stdcall ::skl::abix::cc::tag::Stdcall
#define SKL_ABIX_CCPICK2(C) SKL_ABIX_CCPICK_##C
#define SKL_ABIX_CCPICK(C) SKL_ABIX_CCPICK2(C)

#define SKL_ABIX_TABLE_GETTER "abi_get_table"

#if defined(_MSC_VER) && !defined(__clang__)
#  define ABIX_OFFSETOF(type, member) offsetof(type, member)
#else
#  define ABIX_OFFSETOF(type, member) __builtin_offsetof(type, member)
#endif

/* ---- Interface declaration macros ---- */
#define SKL_ABIX_INTERFACE_MEMBER_ENTRY(Traits, slot_name, member)                              \
    InterfaceMethod{Traits::signatures[Traits::slots.slot_name],                                \
        ::skl::abix::poly::interface_entry(&::skl::abix::poly::member_adapter<member>::invoke), \
        Traits::slots.slot_name, 0}

/* Build a named InterfaceMethod table from a member-entry list. The first
 * argument names the interface, so `Shape` produces `ShapeMethods`. Each list
 * entry invokes its argument with the arguments MEMBER_ENTRY expects:
 *
 *   #define BOX_METHODS(X)                   \
 *       X(ShapeTraits, area, &Box::area)     \
 *       X(ShapeTraits, resize, &Box::resize)
 *
 *   SKL_ABIX_INTERFACE_MEMBER_TABLE(Shape, BOX_METHODS);
 *
 * The table is a `mics::util::array<InterfaceMethod, N>` with static storage
 * duration, so its `data()` / `size()` can feed an InterfaceImplementation.
 */
#define SKL_ABIX_INTERFACE_MEMBER_ENTRY_ITEM(...) SKL_ABIX_INTERFACE_MEMBER_ENTRY(__VA_ARGS__),
#define SKL_ABIX_INTERFACE_MEMBER_TABLE(interface, list) \
    const auto interface##Methods = skl::mics::utils::array{list(SKL_ABIX_INTERFACE_MEMBER_ENTRY_ITEM)};

// Build one InterfaceImplementation record from a member table. `interface`
// names `interface##Traits` and `interface##Methods`; `type` is the concrete
// type's model::TypeId expression:
//
//   registry.add(SKL_ABIX_INTERFACE_IMPLEMENTATION(Shape, box_id, 0));
//
// `flags` is the reserved InterfaceImplementation field.
#define SKL_ABIX_INTERFACE_IMPLEMENTATION(interface, type, flags)                               \
    {interface##Traits::id, type, std::data(interface##Methods), std::size(interface##Methods), \
        interface##Traits::version, flags}

// Version helpers for interface declarations. `SKL_ABIX_VERSION_NUMBER` lives
// in this macro surface; C++ modules use `skl::abix::version_number` instead.

#define SKL_ABIX_INTERFACE_METHOD(fn, ret_t, reg_ret_t, ...) \
    skl::abix::poly::method_signature(#fn, reg_ret_t, skl::mics::utils::array __VA_ARGS__),

#define SKL_ABIX_INTERFACE_FORWARD(fn, ret_t, ...)                                          \
    template<typename... Args>                                                              \
    auto fn(Args &&...args) const noexcept -> ret_t {                                       \
        return this->template call<ret_t (*)(const void *, std::decay_t<Args>...)>(         \
            Traits::slots.fn, std::forward<Args>(args)...);                                 \
    }                                                                                       \
    template<typename... Args>                                                              \
    auto fn(ret_t &out, Args &&...args) const noexcept -> ::skl::abix::Status {             \
        return this->template call_checked<ret_t (*)(const void *, std::decay_t<Args>...)>( \
            out, Traits::slots.fn, std::forward<Args>(args)...);                            \
    }

#define SKL_ABIX_INTERFACE_SLOT(fn, ...) uint32_t fn;

#define SKL_ABIX_INTERFACE_SLOTS(list) \
    struct alignas(8) Slots {          \
        list(SKL_ABIX_INTERFACE_SLOT)  \
    };                                 \
    alignas(8) static constexpr Slots slots = skl::mics::utils::make_iota<Slots, signatures.size(), 0>();

#define SKL_ABIX_INTERFACE_TRAITS(type, list, ver, ...)                                             \
    struct type;                                                                                    \
    struct __VA_ARGS__ type##Traits {                                                               \
        static constexpr auto signatures = skl::mics::utils::array{list(SKL_ABIX_INTERFACE_METHOD)}; \
        static constexpr auto version = ver;                                                        \
        static constexpr auto id = skl::abix::poly::interface_id(#type, version, signatures);       \
        SKL_ABIX_INTERFACE_SLOTS(list)                                                              \
    };

#define SKL_ABIX_INTERFACE_UNIQUE_DATA(type, list, ...)                                    \
    struct __VA_ARGS__ type : public skl::abix::poly::UniqueInterfaceProxy<type##Traits> { \
        using UniqueInterfaceProxy<type##Traits>::UniqueInterfaceProxy;                    \
        using Traits = type##Traits;                                                       \
        list(SKL_ABIX_INTERFACE_FORWARD)                                                   \
    }

#define SKL_ABIX_INTERFACE_SHARED_DATA(type, list, ...)                                            \
    struct __VA_ARGS__ Shared##type : public skl::abix::poly::SharedInterfaceProxy<type##Traits> { \
        using SharedInterfaceProxy<type##Traits>::SharedInterfaceProxy;                            \
        using Traits = type##Traits;                                                               \
        list(SKL_ABIX_INTERFACE_FORWARD)                                                           \
    }

#define SKL_ABIX_INTERFACE_UNIQUE_DECLARE(type, list, ver, ...) \
    SKL_ABIX_INTERFACE_TRAITS(type, list, ver, __VA_ARGS__)     \
    SKL_ABIX_INTERFACE_UNIQUE_DATA(type, list, __VA_ARGS__)

#define SKL_ABIX_INTERFACE_DECLARE_UNIQUE(type, list, ver, ...) \
    SKL_ABIX_INTERFACE_UNIQUE_DECLARE(type, list, ver, __VA_ARGS__)

#define SKL_ABIX_INTERFACE_DECLARE_SHARED(type, list, ver, ...) \
    SKL_ABIX_INTERFACE_TRAITS(type, list, ver, __VA_ARGS__)     \
    SKL_ABIX_INTERFACE_SHARED_DATA(type, list, __VA_ARGS__)

#define SKL_ABIX_INTERFACE_DECLARE_BOTH(type, list, ver, ...) \
    SKL_ABIX_INTERFACE_TRAITS(type, list, ver, __VA_ARGS__)   \
    SKL_ABIX_INTERFACE_UNIQUE_DATA(type, list, __VA_ARGS__);  \
    SKL_ABIX_INTERFACE_SHARED_DATA(type, list, __VA_ARGS__)

// storage is UNIQUE or SHARED.
#define SKL_ABIX_INTERFACE_DECLARE(storage, type, list, ver, ...) \
    SKL_ABIX_INTERFACE_TRAITS(type, list, ver, __VA_ARGS__)       \
    SKL_ABIX_INTERFACE_##storage##_DATA(type, list, __VA_ARGS__)

/* ---- DLL export-entry helpers ---- */
#define SKL_ABIX_ENTRY_FULL(name, func, cctype, ver, flg)                                 \
    {name, ::skl::abix::dll::FnSig<decltype(&func), SKL_ABIX_CCPICK(cctype)>::value, ver, \
        reinterpret_cast<uintptr_t>(&func), ::skl::abix::runtime::name_hash(name), flg}
#define SKL_ABIX_ENTRY_CC(name, func, cctype) SKL_ABIX_ENTRY_FULL(name, func, cctype, 0, 0)
#define SKL_ABIX_ENTRY(name, func) SKL_ABIX_ENTRY_CC(name, func, Cdecl)

// Build one InterfaceMethod entry from an existing member function. `slot_name`
// is the field name in Traits::slots; `member` is a member-pointer expression:
//
//   const InterfaceMethod methods[] = {
//       SKL_ABIX_INTERFACE_MEMBER_ENTRY(ShapeTraits, area, &Box::area),
//       SKL_ABIX_INTERFACE_MEMBER_ENTRY(ShapeTraits, resize, &Box::resize),
//   };
//
// For overloaded members, pass an explicit cast expression. The expression may
// need surrounding parentheses when its type contains top-level commas.
#define SKL_ABIX_INTERFACE_MEMBER_ENTRY(Traits, slot_name, member)                              \
    InterfaceMethod{Traits::signatures[Traits::slots.slot_name],                                \
        ::skl::abix::poly::interface_entry(&::skl::abix::poly::member_adapter<member>::invoke), \
        Traits::slots.slot_name, 0}

#define skl_abix_interface_forward(fn, ret_t, ...)                                          \
    template<typename... args>                                                              \
    auto fn(args &&...args) const noexcept -> ret_t {                                       \
        return this->template call<ret_t (*)(const void *, std::decay_t<args>...)>(         \
            traits::slots.fn, std::forward<args>(args)...);                                 \
    }                                                                                       \
    template<typename... args>                                                              \
    auto fn(ret_t &out, args &&...args) const noexcept -> ::skl::abix::status {             \
        return this->template call_checked<ret_t (*)(const void *, std::decay_t<args>...)>( \
            out, traits::slots.fn, std::forward<args>(args)...);                            \
    }

#define skl_abix_interface_slot(fn, ...) uint32_t fn;

#define skl_abix_interface_slots(list) \
    struct alignas(8) slots {          \
        list(skl_abix_interface_slot)  \
    };                                 \
    alignas(8) static constexpr slots slots = skl::mics::util::make_iota<slots, signatures.size(), 0>();

#define skl_abix_interface_traits(type, list, ver, ...)                                             \
    struct type;                                                                                    \
    struct __va_args__ type##traits {                                                               \
        static constexpr auto signatures = skl::mics::util::array{list(skl_abix_interface_method)}; \
        static constexpr auto version = ver;                                                        \
        static constexpr auto id = skl::abix::poly::interface_id(#type, version, signatures);       \
        skl_abix_interface_slots(list)                                                              \
    };

#define skl_abix_interface_unique_data(type, list, ...)                                    \
    struct __va_args__ type : public skl::abix::poly::uniqueinterfaceproxy<type##traits> { \
        using uniqueinterfaceproxy<type##traits>::uniqueinterfaceproxy;                    \
        using traits = type##traits;                                                       \
        list(skl_abix_interface_forward)                                                   \
    }

#define skl_abix_interface_shared_data(type, list, ...)                                            \
    struct __va_args__ shared##type : public skl::abix::poly::sharedinterfaceproxy<type##traits> { \
        using sharedinterfaceproxy<type##traits>::sharedinterfaceproxy;                            \
        using traits = type##traits;                                                               \
        list(skl_abix_interface_forward)                                                           \
    }

#define skl_abix_interface_unique_declare(type, list, ver, ...) \
    skl_abix_interface_traits(type, list, ver, __va_args__)     \
    skl_abix_interface_unique_data(type, list, __va_args__)

#define skl_abix_interface_declare_unique(type, list, ver, ...) \
    skl_abix_interface_unique_declare(type, list, ver, __va_args__)

#define skl_abix_interface_declare_shared(type, list, ver, ...) \
    skl_abix_interface_traits(type, list, ver, __va_args__)     \
    skl_abix_interface_shared_data(type, list, __va_args__)

#define skl_abix_interface_declare_both(type, list, ver, ...) \
    skl_abix_interface_traits(type, list, ver, __va_args__)   \
    skl_abix_interface_unique_data(type, list, __va_args__);  \
    skl_abix_interface_shared_data(type, list, __va_args__)

// storage is unique or shared.
#define skl_abix_interface_declare(storage, type, list, ver, ...) \
    skl_abix_interface_traits(type, list, ver, __va_args__)       \
    skl_abix_interface_##storage##_data(type, list, __va_args__)

#define SKL_ABIX_DEFINE_MODULE_QUERY(manifest_expression)                                             \
    extern "C" SKL_ABIX_DLL_EXPORT const ::skl::abix::poly::ModuleManifest *abix_module_query(void) { \
        return (manifest_expression);                                                                 \
    }

#define SKL_ABIX_DEFINE_TABLE(...)                                                          \
    static const ::skl::abix::runtime::Entry _abi_entries[] = {__VA_ARGS__};                \
    static const ::skl::abix::runtime::Table _abi_table{                                    \
        static_cast<uint32_t>(sizeof(_abi_entries) / sizeof(_abi_entries[0])),               \
        ::skl::abix::TABLE_MAGIC,                                                           \
        ::skl::abix::TABLE_FORMAT_VERSION,                                                  \
        0U,                                                                                 \
        _abi_entries};                                                                      \
    extern "C" SKL_ABIX_DLL_EXPORT const ::skl::abix::runtime::Table *abi_get_table(void) { \
        return &_abi_table;                                                                  \
    }

// The variadic call is portable C++11+; __VA_ARGS__ includes the format string,
// so no GNU `##__VA_ARGS__` extension is needed.
#if defined(ABIX_DISABLE_LOGGING) || defined(ABIX_DISABLE_LOG_LEVEL_DEBUG)
#  define ABIX_LOG_DEBUG(...) ((void)0)
#  define ABIX_LOG_DEBUG_TO(state, ...) ((void)0)
#else
#  define ABIX_LOG_DEBUG(...) ::skl::abix::utils::log(::skl::abix::utils::LogLevel::DEBUG, __VA_ARGS__)
#  define ABIX_LOG_DEBUG_TO(state, ...) \
        ::skl::abix::utils::log((state), ::skl::abix::utils::LogLevel::DEBUG, __VA_ARGS__)
#endif

#if defined(ABIX_DISABLE_LOGGING) || defined(ABIX_DISABLE_LOG_LEVEL_INFO)
#  define ABIX_LOG_INFO(...) ((void)0)
#  define ABIX_LOG_INFO_TO(state, ...) ((void)0)
#else
#  define ABIX_LOG_INFO(...) ::skl::abix::utils::log(::skl::abix::utils::LogLevel::INFO, __VA_ARGS__)
#  define ABIX_LOG_INFO_TO(state, ...) ::skl::abix::utils::log((state), ::skl::abix::utils::LogLevel::INFO, __VA_ARGS__)
#endif

#if defined(ABIX_DISABLE_LOGGING) || defined(ABIX_DISABLE_LOG_LEVEL_WARNING)
#  define ABIX_LOG_WARNING(...) ((void)0)
#  define ABIX_LOG_WARNING_TO(state, ...) ((void)0)
#else
#  define ABIX_LOG_WARNING(...) ::skl::abix::utils::log(::skl::abix::utils::LogLevel::WARN, __VA_ARGS__)
#  define ABIX_LOG_WARNING_TO(state, ...) \
        ::skl::abix::utils::log((state), ::skl::abix::utils::LogLevel::WARN, __VA_ARGS__)
#endif

#if defined(ABIX_DISABLE_LOGGING) || defined(ABIX_DISABLE_LOG_LEVEL_ERROR)
#  define ABIX_LOG_ERROR(...) ((void)0)
#  define ABIX_LOG_ERROR_TO(state, ...) ((void)0)
#else
#  define ABIX_LOG_ERROR(...) ::skl::abix::utils::log(::skl::abix::utils::LogLevel::ERROR, __VA_ARGS__)
#  define ABIX_LOG_ERROR_TO(state, ...) \
        ::skl::abix::utils::log((state), ::skl::abix::utils::LogLevel::ERROR, __VA_ARGS__)
#endif

#endif   // SKL_ABIX_MACROS_H
