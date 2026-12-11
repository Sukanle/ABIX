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

// Public RCU projection. The process-wide domain lives in libabix_rcu_capi;
// this module is a handle plus the allocation-free read-side guard. Every
// operation crosses the versioned C ABI, so the C++ surface owns no state and
// can be compiled by any consumer toolchain.

module;

#ifdef _WIN32
#  include <profileapi.h>
#else
#  include <time.h>
#endif

#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/Macros.h"

export module skl.abix.rcu;
import std.compat;
import skl.abix.conf;

export namespace skl::abix::rcu {

using ReclaimFn = void (*)(void *object) noexcept;

enum class ReclaimClass : uint8_t {
    BATCHED = 0,
    EAGER = 1
};

enum class State : uint32_t {
    ACTIVE = 0,
    RETIRING = 1,
    ZOMBIE = 2,
};

struct ThreadState {
    uint64_t epoch = 0;
    uint32_t state = 0;
    uint32_t reserved = 0;
};

struct Stats {
    uint64_t advance_attempts = 0;
    uint64_t advance_contentions = 0;
    uint64_t advance_retries = 0;
    uint64_t advance_timeouts = 0;
    uint64_t advance_max_wait_ns = 0;
    uint64_t grace_period_timeouts = 0;
    uint64_t retired_backlog = 0;
    uint64_t retired_oldest_age_ns = 0;
    uint64_t registered_threads = 0;
};

static_assert(sizeof(Stats) == sizeof(abix_rcu_stats), "Stats must match abix_rcu_stats");
static_assert(offsetof(Stats, registered_threads) == offsetof(abix_rcu_stats, registered_threads),
    "Stats::registered_threads offset changed");

namespace detail {

#ifdef _WIN32
// QPC ticks per second. Fixed for the lifetime of the process, so it is queried
// once; a zero frequency is documented not to happen, but is mapped to 1 so a
// caller can never divide by zero.
inline uint64_t qpc_frequency() noexcept {
    static const uint64_t frequency = []() noexcept -> uint64_t {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return (f.QuadPart > 0) ? static_cast<uint64_t>(f.QuadPart) : 1ULL;
    }();
    return frequency;
}
#endif

// Monotonic clock in platform units: QPC ticks on Windows, nanoseconds elsewhere.
// Never goes backwards, never wraps in practice, and is only read by a bounded wait
// (every 256 polls), so it stays off the unrestricted path.
inline uint64_t monotonic_now() noexcept {
#ifdef _WIN32
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return static_cast<uint64_t>(counter.QuadPart);
#else
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1'000'000'000ULL + static_cast<uint64_t>(ts.tv_nsec);
#endif
}

// The same clock in nanoseconds, for diagnostics that report durations. The
// distinction matters only on Windows, where QPC ticks are not nanoseconds; the
// split division keeps both intermediates inside 64 bits for any realistic uptime
// and frequency.
inline uint64_t monotonic_now_ns() noexcept {
#ifdef _WIN32
    const uint64_t ticks = monotonic_now();
    const uint64_t frequency = qpc_frequency();
    const uint64_t whole_seconds = ticks / frequency;
    const uint64_t remainder = ticks % frequency;
    return whole_seconds * 1'000'000'000ULL + remainder * 1'000'000'000ULL / frequency;
#else
    return monotonic_now();
#endif
}

// Converts milliseconds to the clock's units. The QPC frequency is fixed for the
// lifetime of the process, so it is queried once and kept.
inline uint64_t duration_units(uint64_t ms) noexcept {
#ifdef _WIN32
    // ticks per ms; the frequency is documented to be nonzero and fixed
    const uint64_t per_ms = qpc_frequency() / 1'000ULL;
    return ms * (per_ms != 0 ? per_ms : 1ULL);
#else
    return ms * 1'000'000ULL;
#endif
}

}   // namespace detail

class Deadline {
public:
    // No bound: wait for as long as the grace period takes. This is the behaviour
    // every entry point had before bounded waits existed.
    static constexpr Deadline never() noexcept { return Deadline{}; }

    // Expire `ms` milliseconds from now. `after_ms(0)` is already expired, which
    // makes it a non-blocking probe: it reports whether a grace period could be
    // proven without waiting.
    static Deadline after_ms(uint64_t ms) noexcept {
        if (ms == 0) return Deadline{1};   // 0 is the "never" sentinel
        return Deadline{detail::monotonic_now() + detail::duration_units(ms)};
    }

    // Whether this deadline is bounded at all (i.e. not `never()`).
    constexpr bool bounded() const noexcept { return _at != 0; }

    // The raw clock reading, for the C ABI. 0 means `never()`.
    constexpr uint64_t units() const noexcept { return _at; }

    // Reconstruct a deadline from a raw clock reading received over the C ABI.
    static constexpr Deadline from_units(uint64_t at) noexcept { return Deadline{at}; }

    // A `never()` deadline is never expired; a bounded one is once the clock reaches
    // it. Reads the clock, so callers poll it rather than checking it in a hot loop.
    bool expired() const noexcept { return _at != 0 && detail::monotonic_now() >= _at; }

private:
    constexpr Deadline() noexcept
        : _at(0) {}
    explicit constexpr Deadline(uint64_t at) noexcept
        : _at(at) {}

    uint64_t _at;   // clock reading to expire at; 0 == never
};


namespace detail {

// Cached once per image: the process-wide operation table and the opaque domain
// handle it expects. The handle is the explicit environment; `skl::abix::rcu::DomainProxy::process()`
// is only the pre-created default value.
struct DomainApiCache {
    const abix_domain_api *api = nullptr;
    abix_domain *handle = nullptr;

    [[nodiscard]] bool valid() const noexcept { return api != nullptr && handle != nullptr; }
};

inline const DomainApiCache &domain_api() noexcept {
    static const DomainApiCache cached = [] {
        const abix_domain_api *api = ::abix_runtime_domain_api();
        abix_domain *handle = ::abix_runtime_domain_handle(::abix_runtime_process());
        if (api == nullptr
            || handle == nullptr
            || api->abi_version != ABIX_DOMAIN_API_VERSION
            || api->struct_size < sizeof(abix_domain_api)
            || api->enter == nullptr
            || api->exit == nullptr
            || api->retire == nullptr
            || api->retire_eager == nullptr
            || api->retire_token == nullptr
            || api->synchronize == nullptr
            || api->synchronize_eager == nullptr
            || api->synchronize_until == nullptr
            || api->try_collect == nullptr
            || api->stats == nullptr
            || api->reset_stats == nullptr)
            return DomainApiCache{};
        return DomainApiCache{api, handle};
    }();
    return cached;
}

}   // namespace detail

class Domain {
public:
    static constexpr bool stats_enabled() noexcept {
#if defined(SKL_ABIX_RCU_ENABLE_STATS) && SKL_ABIX_RCU_ENABLE_STATS
        return true;
#else
        return false;
#endif
    }

    static bool shared_layout_ok() noexcept {
        static const bool ok = [] {
            const abix_rcu_layout *layout = ::abix_runtime_rcu_layout();
            return layout != nullptr
                && layout->version == ABIX_RUNTIME_RCU_LAYOUT_VERSION
                && layout->max_readers == skl::abix::RCU_MAX_READERS
                && layout->cache_line_size == skl::abix::CACHE_LINE_SIZE
                && layout->thread_state_size == sizeof(ThreadState);
        }();
        return ok;
    }

    // The explicit environment: a handle, not a hidden singleton. `process()`
    // returns the pre-created default handle; callers that need another world
    // can construct another Domain later.
    static Domain &process() noexcept {
        static Domain handle;
        return handle;
    }

    abix_domain *native_domain() const noexcept { return detail::domain_api().handle; }

    bool enter() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        return cache.valid() && cache.api->enter(cache.handle) != 0;
    }

    void exit() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->exit(cache.handle);
    }

    uint64_t thread_epoch() noexcept {
        return ::abix_runtime_domain_thread_epoch(native_domain());
    }

    uint64_t global_epoch() const noexcept {
        return ::abix_runtime_domain_global_epoch(native_domain());
    }

    void retire(void *object, ReclaimFn reclaim) noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->retire(cache.handle, object, reclaim);
    }

    void retire_eager(void *object, ReclaimFn reclaim) noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->retire_eager(cache.handle, object, reclaim);
    }

    uint64_t retire_token(void *object, ReclaimFn reclaim) noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        return cache.valid() ? cache.api->retire_token(cache.handle, object, reclaim) : 0;
    }

    bool reclaimed_through(uint64_t token, ReclaimClass cls) const noexcept {
        return ::abix_runtime_domain_reclaimed_through(native_domain(), token, static_cast<uint8_t>(cls)) != 0;
    }

    void synchronize() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->synchronize(cache.handle);
    }

    void synchronize_eager() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->synchronize_eager(cache.handle);
    }

    bool synchronize_until(Deadline deadline) noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (!cache.valid()) return false;
        return cache.api->synchronize_until(cache.handle, deadline.units()) != 0;
    }

    void try_collect() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->try_collect(cache.handle);
    }

    Stats stats() noexcept {
        abix_rcu_stats raw{};
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->stats(cache.handle, &raw);
        Stats out{};
        out.advance_attempts = raw.advance_attempts;
        out.advance_contentions = raw.advance_contentions;
        out.advance_retries = raw.advance_retries;
        out.advance_timeouts = raw.advance_timeouts;
        out.advance_max_wait_ns = raw.advance_max_wait_ns;
        out.grace_period_timeouts = raw.grace_period_timeouts;
        out.retired_backlog = raw.retired_backlog;
        out.retired_oldest_age_ns = raw.retired_oldest_age_ns;
        out.registered_threads = raw.registered_threads;
        return out;
    }

    void reset_stats() noexcept {
        const detail::DomainApiCache &cache = detail::domain_api();
        if (cache.valid()) cache.api->reset_stats(cache.handle);
    }

    static constexpr uint32_t reader_capacity() noexcept { return skl::abix::RCU_MAX_READERS; }

    ThreadState *acquire_reader() noexcept {
        return static_cast<ThreadState *>(::abix_runtime_domain_acquire_reader(native_domain()));
    }

    void release_reader(ThreadState *slot) noexcept {
        ::abix_runtime_domain_release_reader(native_domain(), slot);
    }

    void set_enter_hook_for_test(void (*fn)(uint64_t, void *), void *ctx) noexcept {
        ::abix_runtime_set_enter_hook(native_domain(), fn, ctx);
    }

    Domain() noexcept = default;
};

using DomainProxy = Domain;

class LockGuard;

namespace detail {

class GuardLedger {
public:
    static constexpr size_t capacity = 16;

    void push(const LockGuard *guard) noexcept {
        if (_depth < capacity) _guards[_depth] = guard;
        ++_depth;
    }

    void pop(const LockGuard *guard) noexcept {
        if (_depth == 0) return;
        --_depth;
        if (_depth < capacity && _guards[_depth] != guard) _depth = 0;
    }

    bool contains(const LockGuard *guard) const noexcept {
        const size_t count = _depth < capacity ? _depth : capacity;
        for (size_t i = 0; i < count; ++i) {
            if (_guards[i] == guard) return true;
        }
        return false;
    }

private:
    const LockGuard *_guards[capacity]{};
    size_t _depth = 0;
};

inline GuardLedger &guard_ledger() noexcept {
    static thread_local GuardLedger ledger;
    return ledger;
}

}   // namespace detail

class LockGuard {
public:
    explicit LockGuard(Domain &domain) noexcept
        : _domain(&domain) {
        if (!_domain->enter()) {
            _domain = nullptr;
            return;
        }
#ifndef NDEBUG
        detail::guard_ledger().push(this);
#endif
    }

    ~LockGuard() noexcept {
#ifndef NDEBUG
        if (_domain != nullptr) detail::guard_ledger().pop(this);
#endif
        if (_domain != nullptr) _domain->exit();
        _domain = nullptr;
    }

    LockGuard(const LockGuard &) noexcept = delete;
    LockGuard &operator=(const LockGuard &) noexcept = delete;

    template<typename T>
    T *load(T *&slot) const noexcept {
        return std::atomic_ref<T *>(slot).load(std::memory_order_acquire);
    }
    template<typename T>
    const T *load(const T *&slot) const noexcept {
        return std::atomic_ref<const T *>(slot).load(std::memory_order_acquire);
    }

    Domain &domain() const noexcept { return *_domain; }

    bool valid() const noexcept {
#ifndef NDEBUG
        return _domain != nullptr && detail::guard_ledger().contains(this);
#else
        return _domain != nullptr;
#endif
    }

private:
    Domain *_domain;
};

}   // namespace skl::abix::rcu
