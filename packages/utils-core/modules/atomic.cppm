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

// MSVC and clang-cl (the MSVC ABI) use the Windows interlocked intrinsics.
// MinGW / llvm-mingw clang keeps the GCC __atomic builtins instead.
#if defined(_MSC_VER) && !defined(__MINGW32__)
#  include <intrin.h>
#  define ABIX_ATOMIC_MSVC_INTRINSICS 1
#endif

export module skl.abix.utils.core:atomic;
import std.compat;

#if defined(__clang__) || defined(__GNUC__)
#elif defined(_MSC_VER)
#else
#  error "ABIX has no atomic backend for this compiler (expected GCC/Clang __atomic or MSVC intrinsics)"
#endif

#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
export namespace skl::abix::utils::detail {
template<typename T>
inline void * volatile *atomic_pointer_slot(T *p) noexcept {
    void *raw = const_cast<void *>(static_cast<const void *>(p));
    return reinterpret_cast<void * volatile *>(raw);
}

template<typename T>
inline void *atomic_pointer_value(T value) noexcept {
    return const_cast<void *>(static_cast<const void *>(value));
}

template<typename T>
inline T compare_exchange_value(T *p, T exchange, T comparand) noexcept {
    if constexpr (std::is_pointer<T>::value) {
        void *previous = _InterlockedCompareExchangePointer(
            atomic_pointer_slot(p), atomic_pointer_value(exchange), atomic_pointer_value(comparand));
        return reinterpret_cast<T>(previous);
    } else if constexpr (sizeof(T) == 1) {
        return static_cast<T>(_InterlockedCompareExchange8(
            reinterpret_cast<volatile char *>(p), static_cast<char>(exchange), static_cast<char>(comparand)));
    } else if constexpr (sizeof(T) == 2) {
        return static_cast<T>(_InterlockedCompareExchange16(
            reinterpret_cast<volatile short *>(p), static_cast<short>(exchange), static_cast<short>(comparand)));
    } else if constexpr (sizeof(T) == 4) {
        return static_cast<T>(_InterlockedCompareExchange(
            reinterpret_cast<volatile long *>(p), static_cast<long>(exchange), static_cast<long>(comparand)));
    } else if constexpr (sizeof(T) == 8) {
        return static_cast<T>(_InterlockedCompareExchange64(reinterpret_cast<volatile long long *>(p),
            static_cast<long long>(exchange), static_cast<long long>(comparand)));
    } else {
        static_assert(sizeof(T) <= 8, "ABIX: atomic type wider than 8 bytes is not supported");
    }
}

template<typename T>
inline T exchange_value(T *p, T value) noexcept {
    if constexpr (std::is_pointer<T>::value) {
        return reinterpret_cast<T>(_InterlockedExchangePointer(atomic_pointer_slot(p), atomic_pointer_value(value)));
    } else if constexpr (sizeof(T) == 1) {
        return static_cast<T>(_InterlockedExchange8(reinterpret_cast<volatile char *>(p), static_cast<char>(value)));
    } else if constexpr (sizeof(T) == 2) {
        return static_cast<T>(_InterlockedExchange16(reinterpret_cast<volatile short *>(p), static_cast<short>(value)));
    } else if constexpr (sizeof(T) == 4) {
        return static_cast<T>(_InterlockedExchange(reinterpret_cast<volatile long *>(p), static_cast<long>(value)));
    } else if constexpr (sizeof(T) == 8) {
        return static_cast<T>(
            _InterlockedExchange64(reinterpret_cast<volatile long long *>(p), static_cast<long long>(value)));
    } else {
        static_assert(sizeof(T) <= 8, "ABIX: atomic type wider than 8 bytes is not supported");
    }
}

// Return the value *after* the addition (matching `__atomic_add_fetch`).
template<typename T>
inline T add_fetch(T *p, T delta) noexcept {
    if constexpr (sizeof(T) == 1) {
        return static_cast<T>(
            _InterlockedExchangeAdd8(reinterpret_cast<volatile char *>(p), static_cast<char>(delta)) + delta);
    } else if constexpr (sizeof(T) == 2) {
        return static_cast<T>(
            _InterlockedExchangeAdd16(reinterpret_cast<volatile short *>(p), static_cast<short>(delta)) + delta);
    } else if constexpr (sizeof(T) == 4) {
        return static_cast<T>(
            _InterlockedExchangeAdd(reinterpret_cast<volatile long *>(p), static_cast<long>(delta)) + delta);
    } else if constexpr (sizeof(T) == 8) {
        return static_cast<T>(
            _InterlockedExchangeAdd64(reinterpret_cast<volatile long long *>(p), static_cast<long long>(delta))
            + delta);
    } else {
        static_assert(sizeof(T) <= 8, "ABIX: atomic integer wider than 8 bytes is not supported");
    }
}

}   // namespace skl::abix::utils::detail
#endif

// ABIX's atomic primitives: stateless free functions over caller-owned storage,
// so ABIX keeps a plain integer/pointer layout across DLL and CRT boundaries
// instead of sharing a `std::atomic<T>` object whose layout is compiler-defined.
//
// This header defines the public contract (type constraints, names, memory
// order) and delegates the implementation to a per-compiler backend:
//
//   * GCC / Clang (including MinGW and llvm-mingw) - the `__atomic` builtins
//   * MSVC / clang-cl (MSVC ABI)                  - the Windows `_Interlocked` intrinsics
//
// Backend selection is by target ABI, not merely by compiler family: clang-cl
// defines both `__clang__` and `_MSC_VER` and must use the Windows intrinsics,
// while MinGW clang defines `__MINGW32__` and keeps the `__atomic` builtins.

export namespace skl::abix::utils {

// GCC's -Wstringop-overflow cannot bound the destination of `__atomic_store_n`
// when the pointer comes from an opaque allocation, and reports a false
// positive ("writing N bytes into a region of size 0 ... likely at address
// zero") at the inlined builtin below. The stores are well-formed by contract,
// so silence that one warning for this header only. Clang has no such warning.
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif


// ---------------------------------------------------------------------------
// Type constraints
//
// These are deliberately narrower than "any arithmetic type". The set of types
// that can be loaded/stored/exchanged atomically, that support atomic
// read-modify-write, and that have a well-defined atomic compare-exchange are
// not the same, so they are modelled separately. Floating point is not part of
// any of them: its atomic support (and, for compare-exchange, its equality
// semantics) varies by compiler and target, and these primitives are
// integer/pointer oriented.
// ---------------------------------------------------------------------------

// Integral (excluding bool) or object pointer: accepted by load/store/exchange.
template<typename T>
concept atomic_scalar = std::is_pointer_v<T> || (std::is_integral_v<T> && !std::same_as<std::remove_cv_t<T>, bool>);

// Integral (excluding bool): accepted by atomic increment/decrement. Pointers
// are intentionally excluded - their step semantics differ across targets.
template<typename T>
concept atomic_integer = std::is_integral_v<T> && !std::same_as<std::remove_cv_t<T>, bool>;

// Accepted by atomic compare-exchange (the scalar set).
template<typename T>
concept atomic_cas = atomic_scalar<T>;

// Compatibility spellings used by existing callers and tests.
template<typename T>
inline constexpr bool is_atomic_scalar_v = atomic_scalar<T>;
template<typename T>
inline constexpr bool is_atomic_integer_v = atomic_integer<T>;
template<typename T>
inline constexpr bool is_atomic_cas_v = atomic_cas<T>;

// Compile-time lock-free capability reported by the active backend. `false`
// does not mean the operation is unavailable - only that the backend may lower
// it to a runtime-library call on this target.
template<atomic_scalar T>
inline constexpr bool is_always_lock_free =
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    // On the MSVC targets the `_Interlocked*` widths map to native instructions, so
    // integer (<= 8 bytes) and pointer operations are always lock-free.
    std::is_pointer<T>::value
    || (std::is_integral<T>::value && (sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8));
#else
    __atomic_always_lock_free(sizeof(T), nullptr);
#endif


// ---------------------------------------------------------------------------
// Load / store
// ---------------------------------------------------------------------------

template<atomic_scalar T>
inline T load_acquire(const T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::compare_exchange_value(const_cast<T *>(p), T{}, T{});
#else
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

template<atomic_scalar T>
inline T load_relaxed(const T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return load_acquire(p);
#else
    return __atomic_load_n(p, __ATOMIC_RELAXED);
#endif
}

// Sequentially consistent load/store. The RCU read-entry handshake
// (Domain::enter) needs them: the reader publishes its epoch and then re-reads
// the global epoch, and the writer's advance plus reader-list scan must be
// ordered against both operations. Acquire/release alone leaves that argument
// dependent on a real-time ordering; seq_cst makes it a single total order.
template<atomic_scalar T>
inline T load_seq_cst(const T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return load_acquire(p);
#else
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
#endif
}

template<atomic_scalar T, std::convertible_to<T> V>
inline void store_release(T *p, V v) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    (void)detail::exchange_value(p, static_cast<T>(v));
#else
    __atomic_store_n(p, static_cast<T>(v), __ATOMIC_RELEASE);
#endif
}

template<atomic_scalar T, std::convertible_to<T> V>
inline void store_seq_cst(T *p, V v) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    store_release(p, v);
#else
    __atomic_store_n(p, static_cast<T>(v), __ATOMIC_SEQ_CST);
#endif
}

template<atomic_scalar T, std::convertible_to<T> V>
inline void store_relaxed(T *p, V v) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    store_release(p, v);
#else
    __atomic_store_n(p, static_cast<T>(v), __ATOMIC_RELAXED);
#endif
}

// ---------------------------------------------------------------------------
// Read-modify-write
//
// `inc_*` and `dec_*` return the value *after* the update (they lower to
// `__atomic_add_fetch` / `sub_fetch`), not the previous value.
// ---------------------------------------------------------------------------

template<atomic_integer T>
inline T inc_relaxed(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, T{1});
#else
    // Return the value *after* the update (`__atomic_add_fetch`/`sub_fetch`).
    return __atomic_add_fetch(p, T{1}, __ATOMIC_RELAXED);
#endif
}

template<atomic_integer T>
inline T dec_relaxed(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, static_cast<T>(-1));
#else
    return __atomic_sub_fetch(p, T{1}, __ATOMIC_RELAXED);
#endif
}

template<atomic_integer T>
inline T dec_acq_rel(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, static_cast<T>(-1));
#else
    return __atomic_sub_fetch(p, T{1}, __ATOMIC_ACQ_REL);
#endif
}

template<atomic_integer T>
inline T dec_seq_cst(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, static_cast<T>(-1));
#else
    return __atomic_sub_fetch(p, T{1}, __ATOMIC_SEQ_CST);
#endif
}

template<atomic_integer T>
inline T inc_acq_rel(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, T{1});
#else
    return __atomic_add_fetch(p, T{1}, __ATOMIC_ACQ_REL);
#endif
}

template<atomic_integer T>
inline T inc_seq_cst(T *p) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::add_fetch(p, T{1});
#else
    return __atomic_add_fetch(p, T{1}, __ATOMIC_SEQ_CST);
#endif
}

template<atomic_scalar T, std::convertible_to<T> V>
inline T exchange_acq_rel(T *p, V v) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return detail::exchange_value(p, static_cast<T>(v));
#else
    return __atomic_exchange_n(p, static_cast<T>(v), __ATOMIC_ACQ_REL);
#endif
}

// Sequentially consistent exchange. The refcount lifetime gate needs it: a
// reader's active-count increment and the writer's gate exchange must take part
// in one total order with the opposite loads (see Lifetime/RefCount.h).
template<atomic_scalar T, std::convertible_to<T> V>
inline T exchange_seq_cst(T *p, V v) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    // The MSVC exchange is a full-barrier interlocked operation already; the split
    // names keep the caller's requested ordering visible and portable.
    return detail::exchange_value(p, static_cast<T>(v));
#else
    return __atomic_exchange_n(p, static_cast<T>(v), __ATOMIC_SEQ_CST);
#endif
}

// ---------------------------------------------------------------------------
// Compare-exchange
// ---------------------------------------------------------------------------

// Strong compare-exchange (never spuriously fails) with relaxed success/failure
// ordering. On failure `expected` is updated with the value observed in `*p`,
// so a retry loop can reuse it without a second load.
template<atomic_cas T>
inline bool compare_exchange(T *p, T &expected, T desired) noexcept {
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    const T previous = detail::compare_exchange_value(p, desired, expected);
    if (previous == expected) return true;
    expected = previous;
    return false;
#else
    return __atomic_compare_exchange_n(p, &expected, desired, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
#endif
}

// Convenience form: reports only whether the exchange succeeded. The value
// observed on failure is discarded - use compare_exchange() when a retry needs
// it.
template<atomic_cas T>
inline bool cas_relaxed(T *p, T expected, T desired) noexcept {
    return compare_exchange(p, expected, desired);
}

// Strong compare-exchange with acquire-release success ordering. Used by the
// module/lease state machines, whose transitions publish state to lock-free
// idle readers.
template<atomic_cas T>
inline bool compare_exchange_acq_rel(T *p, T &expected, T desired) noexcept {
    // The MSVC interlocked primitives are full barriers; the acq_rel spelling maps
    // to the same operation as compare_exchange above.
#ifdef ABIX_ATOMIC_MSVC_INTRINSICS
    return compare_exchange(p, expected, desired);
#else
    return __atomic_compare_exchange_n(p, &expected, desired, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
#endif

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif
}
}   // namespace skl::abix::utils
