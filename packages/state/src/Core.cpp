module;
#include "SKL/ABIX/Macros.h"
#ifndef SKL_ABIX_RCU_MAX_READERS
#  define SKL_ABIX_RCU_MAX_READERS 4'096
#endif
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Allocator.h"

#ifndef SKL_ABIX_RCU_ENABLE_STATS
#  define SKL_ABIX_RCU_ENABLE_STATS 0
#endif

module skl.abix.rcu.core;
import std.compat;
import skl.abix.utils.core;
import skl.abix.conf;
import skl.mics.utils;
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

// abix-runtime-rcu: process-wide RCU and module identity state.
//
// This is the only part of the runtime that must be shared by every DSO for
// correctness: one epoch domain, one reader registry and one monotonic module
// instance counter. The hash-index buffer pool has its own shared library
// (see Pool.cpp) so each state owner is a separate deployment unit.
//
// The C++ accessors in RCU/Domain.h and Interface/Lease.h stay inline for the
// hot path; they only cross this ABI to obtain the process-wide object on first
// use.




namespace skl::abix::rcu::core {

// The compiled writer-side algorithms. The public `Domain` methods in the header
// are inline wrappers over `abix_domain_api`; this accessor is the one place that
// calls the private implementation methods directly.
struct DomainAccess {
    static void retire(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        domain.retire_impl(object, reclaim, ReclaimClass::BATCHED);
    }
    static void retire_eager(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        domain.retire_impl(object, reclaim, ReclaimClass::EAGER);
    }
    static uint64_t retire_token(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        return domain.retire_impl(object, reclaim, ReclaimClass::BATCHED);
    }
    static void synchronize(Domain &domain) noexcept { domain.synchronize_impl(false); }
    static void synchronize_eager(Domain &domain) noexcept { domain.synchronize_impl(true); }
    static bool synchronize_until(Domain &domain, Deadline deadline) noexcept {
        return domain.synchronize_until_impl(deadline);
    }
    static void try_collect(Domain &domain) noexcept { domain.try_collect_impl(); }
    static Domain::Stats stats(Domain &domain) noexcept { return domain.stats_impl(); }
    static void reset_stats(Domain &domain) noexcept { domain.reset_stats_impl(); }
};

void Domain::synchronize_impl(bool eager) noexcept {
    if (!shared_layout_ok()) return;
    if (in_reclaim()) return;
    lock_writer();
    publish_local_batch_locked();

    if (utils::load_relaxed(&_epoch.sync) != 0) {
        // Counted as an attempt: the caller asked for a synchronize and found the
        // advancement held. (For the batched entry point we cannot know whether the
        // batch gate would have let it advance without disturbing `_sync_count`, so
        // this is counted as an attempt even when the cadence was not yet due.)
        if constexpr (stats_enabled()) {
            utils::inc_relaxed(&_counters.advance_attempts);
            utils::inc_relaxed(&_counters.advance_contentions);
        }
        unlock_writer();
        while (utils::load_acquire(&_epoch.sync) != 0) {}
        return;
    }

    if (!eager) {
        ++_sync_count;
        if (_sync_count < skl::abix::RCU_EPOCH_BATCH) {
            unlock_writer();
            return;
        }
        _sync_count = 0;
    }

    if constexpr (stats_enabled()) {
        utils::inc_relaxed(&_counters.advance_attempts);
    }

    uint64_t old_epoch = utils::load_seq_cst(&_epoch.global);
    utils::inc_seq_cst(&_epoch.global);
    utils::store_release(&_epoch.sync, old_epoch + 1);
    unlock_writer();

    while (!readers_passed(old_epoch)) {}

    RetiredBatch batch;
    lock_writer();
    batch = take_retired_locked(old_epoch, eager ? ReclaimClass::EAGER : ReclaimClass::BATCHED);
    utils::store_release(&_epoch.sync, 0);
    unlock_writer();
    run_reclaim(batch);
}

bool Domain::synchronize_until_impl(Deadline deadline) noexcept {
    if (!shared_layout_ok()) return false;
    if (in_reclaim()) return false;
    // Diagnostics: the wait for the advancement is timed from the first contended
    // attempt, so a first-try success records nothing (there was no wait). Only the
    // bounded caller is timed at all; the unbounded `synchronize()` path does not
    // pay for this.
    bool waiting = false;
    uint64_t wait_start_ns = 0;

    for (;;) {
        uint64_t old_epoch = 0;
        if (!begin_advance(old_epoch)) {
            // Another writer owns the advancement: this thread waits, retries, or
            // gives up, and it never clears a `sync` it does not own.
            if constexpr (stats_enabled()) {
                if (!waiting) {
                    waiting = true;
                    wait_start_ns = detail::monotonic_now_ns();
                }
                utils::inc_relaxed(&_counters.advance_retries);
            }
            if (deadline.bounded() && deadline.expired()) {
                // Timed out waiting for the advancement itself: distinct from a
                // grace-period timeout, which means the advancement was ours.
                if constexpr (stats_enabled()) {
                    utils::inc_relaxed(&_counters.advance_timeouts);
                    note_max_wait_ns(detail::monotonic_now_ns() - wait_start_ns);
                }
                return false;
            }
            continue;
        }

        if constexpr (stats_enabled()) {
            if (waiting) note_max_wait_ns(detail::monotonic_now_ns() - wait_start_ns);
        }

        // This thread owns the advancement from here on and must clear `sync` on
        // every path out. The clock is polled rather than read per iteration so an
        // unbounded wait costs nothing: `expired()` on a `never()` deadline is a
        // single register compare.
        unsigned polls = 0;
        bool proven = true;
        while (!readers_passed(old_epoch)) {
            if ((++polls & 0XFFU) == 0 && deadline.expired()) {
                proven = false;
                break;
            }
            // A bounded wait must not monopolize a CPU: on a single-core or
            // oversubscribed host the reader needs CPU time to leave its
            // section, otherwise the writer only ever sees its own deadline.
            if ((polls & 0X3FFU) == 0) std::this_thread::yield();
        }

        if constexpr (stats_enabled()) {
            if (!proven) utils::inc_relaxed(&_counters.grace_period_timeouts);
        }

        // On a proven grace period both classes are collected (the return value still
        // promises only the grace period: `collect` may early-out on its watermark, and
        // callbacks run for as long as they run).
        end_advance(old_epoch, /*collect_now=*/proven);
        return proven;
    }
}

void Domain::try_collect_impl() noexcept {
    if (!shared_layout_ok()) return;
    // Reclaim callbacks run outside the writer lock; a callback that calls
    // back into the domain must not start a nested collection.
    if (in_reclaim()) return;
    if (!try_lock_writer()) return;

    publish_local_batch_locked();

    uint64_t current_epoch = utils::load_relaxed(&_epoch.global);
    unlock_writer();

    uint64_t min_epoch = current_epoch;
    const uint32_t high_water = utils::load_acquire(&_reader.high_water);
    for (uint32_t i = 0; i < high_water && i < reader_capacity(); ++i) {
        const ThreadState &t = _threads[i];
        if (utils::load_acquire(&t.state) == 0) continue;
        const uint64_t e = utils::load_acquire(&t.epoch);
        if (e != 0 && e < min_epoch) min_epoch = e;
    }

    if (min_epoch > 1) {
        RetiredBatch eager;
        RetiredBatch batched;
        lock_writer();
        eager = take_retired_locked(min_epoch - 1, ReclaimClass::EAGER);
        batched = take_retired_locked(min_epoch - 1, ReclaimClass::BATCHED);
        unlock_writer();
        run_reclaim(eager);
        run_reclaim(batched);
    }
}

Domain::Stats Domain::stats_impl() noexcept {
    Stats snapshot;
    if (!shared_layout_ok()) return snapshot;
    if constexpr (stats_enabled()) {
        lock_writer();
        snapshot.advance_attempts = utils::load_relaxed(&_counters.advance_attempts);
        snapshot.advance_contentions = utils::load_relaxed(&_counters.advance_contentions);
        snapshot.advance_retries = utils::load_relaxed(&_counters.advance_retries);
        snapshot.advance_timeouts = utils::load_relaxed(&_counters.advance_timeouts);
        snapshot.advance_max_wait_ns = utils::load_relaxed(&_counters.advance_max_wait_ns);
        snapshot.grace_period_timeouts = utils::load_relaxed(&_counters.grace_period_timeouts);

        const uint64_t now = detail::monotonic_now_ns();
        for (const RetiredNode *n = _reader.retired; n; n = n->next) {
            ++snapshot.retired_backlog;
            if (n->retired_at_ns != 0) {
                const uint64_t age = now - n->retired_at_ns;
                if (age > snapshot.retired_oldest_age_ns) snapshot.retired_oldest_age_ns = age;
            }
        }
        // Active claimed reader slots. Slots are reused after thread exit, so
        // this does not grow with the number of threads the host has ever
        // created.
        snapshot.registered_threads = utils::load_relaxed(&_reader.active);
        unlock_writer();
    }
    return snapshot;
}

void Domain::reset_stats_impl() noexcept {
    if constexpr (stats_enabled()) {
        lock_writer();
        utils::store_relaxed(&_counters.advance_attempts, 0ULL);
        utils::store_relaxed(&_counters.advance_contentions, 0ULL);
        utils::store_relaxed(&_counters.advance_retries, 0ULL);
        utils::store_relaxed(&_counters.advance_timeouts, 0ULL);
        utils::store_relaxed(&_counters.advance_max_wait_ns, 0ULL);
        utils::store_relaxed(&_counters.grace_period_timeouts, 0ULL);
        unlock_writer();
    }
}

}   // namespace skl::abix::rcu::core

namespace {

// The opaque handle the C ABI hands out. It is deliberately not the Domain: a
// future host may want several runtimes, and the accessors already take the
// handle explicitly.
struct RuntimeHandle {
    uint32_t abi_version;
    skl::abix::rcu::core::Domain *domain;
    uint64_t next_module_id;
};

abix_rcu_layout g_rcu_layout{
    ABIX_RUNTIME_RCU_LAYOUT_VERSION,
    SKL_ABIX_RCU_MAX_READERS,
    skl::abix::CACHE_LINE_SIZE,
    static_cast<uint32_t>(sizeof(skl::abix::rcu::core::ThreadState)),
    static_cast<uint32_t>(sizeof(skl::abix::rcu::core::Epoch)),
    static_cast<uint32_t>(alignof(skl::abix::rcu::core::Epoch)),
};

skl::abix::rcu::core::Domain *make_domain() noexcept {
    void *p = ::abix_allocator_alloc(sizeof(skl::abix::rcu::core::Domain), alignof(skl::abix::rcu::core::Domain));
    return p != nullptr ? ::new (p) skl::abix::rcu::core::Domain() : nullptr;
}

skl::abix::rcu::core::Domain &domain_storage() noexcept {
    // The default domain is intentionally immortal. Thread-exit TLS destructors
    // may run after ordinary static destruction; releasing a reader slot must
    // never touch a destroyed Domain.
    static skl::abix::rcu::core::Domain *domain = make_domain();
    return *domain;
}

skl::abix::rcu::core::Domain *ensure_domain(RuntimeHandle *runtime) noexcept {
    if (runtime == nullptr) return nullptr;
    if (runtime->domain == nullptr) runtime->domain = &domain_storage();
    return runtime->domain;
}

RuntimeHandle g_runtime{ABIX_RUNTIME_ABI_VERSION, nullptr, 0};

}   // namespace

namespace {

// The per-thread reader slot. The domain owns a fixed slot array; this TLS
// object claims one slot on first use and releases it at thread exit, so the
// table is bounded and reusable. One entry exists per runtime on the thread.
struct ThreadSlot {
    skl::abix::rcu::core::Domain *domain = nullptr;
    skl::abix::rcu::core::ThreadState *state = nullptr;

    ThreadSlot() noexcept = default;
    ThreadSlot(const ThreadSlot &) = delete;
    ThreadSlot &operator=(const ThreadSlot &) = delete;

    ~ThreadSlot() {
        if (state != nullptr && domain != nullptr) domain->release_reader(state);
    }
};

// MultiDomain first version: a small fixed TLS table per thread, indexed by
// runtime. Eight simultaneously entered domains per thread is plenty; a ninth
// fails closed instead of allocating on the reader path.
constexpr size_t kMaxThreadRuntimes = 8;

struct ThreadSlotEntry {
    RuntimeHandle *runtime = nullptr;
    ThreadSlot slot;
};

thread_local ThreadSlotEntry g_thread_slots[kMaxThreadRuntimes];
thread_local size_t g_thread_slot_count = 0;

ThreadSlot *thread_slot(RuntimeHandle *runtime) noexcept {
    for (size_t i = 0; i < g_thread_slot_count; ++i) {
        if (g_thread_slots[i].runtime == runtime) return &g_thread_slots[i].slot;
    }
    if (g_thread_slot_count == kMaxThreadRuntimes || runtime == nullptr) return nullptr;
    ThreadSlotEntry &entry = g_thread_slots[g_thread_slot_count++];
    entry.runtime = runtime;
    entry.slot.domain = runtime->domain;
    return &entry.slot;
}

void release_thread_slot(RuntimeHandle *runtime) noexcept {
    for (size_t i = 0; i < g_thread_slot_count; ++i) {
        if (g_thread_slots[i].runtime != runtime) continue;
        if (g_thread_slots[i].slot.state != nullptr && g_thread_slots[i].slot.domain != nullptr)
            g_thread_slots[i].slot.domain->release_reader(g_thread_slots[i].slot.state);
        g_thread_slots[i].slot.state = nullptr;
        g_thread_slots[i].slot.domain = nullptr;
        g_thread_slots[i].runtime = nullptr;
        break;
    }
}

// Portable domain operations. `Domain` itself stays a C++ type: these entries
// are the operations a consumer can run without including the class layout. The
// table is process-wide and has static lifetime, so a consumer can cache the
// pointer without owning it. Enter/exit stay on the hot path; the writer-side
// entries are the compiled slow path in `abix-runtime-rcu`.
uint8_t domain_api_enter(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    return rcu_domain != nullptr && rcu_domain->enter() ? 1U : 0U;
}

void domain_api_exit(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr) rcu_domain->exit();
}

void domain_api_synchronize(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::core::DomainAccess::synchronize(*rcu_domain);
}

void domain_api_retire(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr)
        skl::abix::rcu::core::DomainAccess::retire(
            *rcu_domain, object, reinterpret_cast<skl::abix::rcu::core::ReclaimFn>(reclaim));
}

void domain_api_retire_eager(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr)
        skl::abix::rcu::core::DomainAccess::retire_eager(
            *rcu_domain, object, reinterpret_cast<skl::abix::rcu::core::ReclaimFn>(reclaim));
}

uint64_t domain_api_retire_token(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    return rcu_domain != nullptr ? skl::abix::rcu::core::DomainAccess::retire_token(
                                       *rcu_domain, object, reinterpret_cast<skl::abix::rcu::core::ReclaimFn>(reclaim))
                                 : 0;
}

void domain_api_synchronize_eager(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::core::DomainAccess::synchronize_eager(*rcu_domain);
}

uint8_t domain_api_synchronize_until(abix_domain *domain, uint64_t deadline_at) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain == nullptr) return 0;
    return skl::abix::rcu::core::DomainAccess::synchronize_until(
               *rcu_domain, skl::abix::rcu::core::Deadline::from_units(deadline_at))
             ? 1U
             : 0U;
}

void domain_api_try_collect(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::core::DomainAccess::try_collect(*rcu_domain);
}

void domain_api_stats(abix_domain *domain, abix_rcu_stats *out) {
    if (out == nullptr) return;
    *out = abix_rcu_stats{};
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain == nullptr) return;
    const skl::abix::rcu::core::Domain::Stats stats = skl::abix::rcu::core::DomainAccess::stats(*rcu_domain);
    out->advance_attempts = stats.advance_attempts;
    out->advance_contentions = stats.advance_contentions;
    out->advance_retries = stats.advance_retries;
    out->advance_timeouts = stats.advance_timeouts;
    out->advance_max_wait_ns = stats.advance_max_wait_ns;
    out->grace_period_timeouts = stats.grace_period_timeouts;
    out->retired_backlog = stats.retired_backlog;
    out->retired_oldest_age_ns = stats.retired_oldest_age_ns;
    out->registered_threads = stats.registered_threads;
}

void domain_api_reset_stats(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::core::DomainAccess::reset_stats(*rcu_domain);
}

const abix_domain_api g_domain_api{
    ABIX_DOMAIN_API_VERSION,
    static_cast<uint32_t>(sizeof(abix_domain_api)),
    domain_api_enter,
    domain_api_exit,
    domain_api_retire,
    domain_api_retire_eager,
    domain_api_retire_token,
    domain_api_synchronize,
    domain_api_synchronize_eager,
    domain_api_synchronize_until,
    domain_api_try_collect,
    domain_api_stats,
    domain_api_reset_stats,
};

}   // namespace

extern "C" {

ABIX_RUNTIME_API uint32_t abix_runtime_abi_version(void) { return g_runtime.abi_version; }

ABIX_RUNTIME_API uint8_t abix_runtime_rcu_stats_enabled(void) { return SKL_ABIX_RCU_ENABLE_STATS ? 1U : 0U; }

ABIX_RUNTIME_API abix_runtime *abix_runtime_process(void) { return reinterpret_cast<abix_runtime *>(&g_runtime); }

ABIX_RUNTIME_API abix_runtime *abix_runtime_create(void) {
    auto *runtime = static_cast<RuntimeHandle *>(::abix_allocator_alloc(sizeof(RuntimeHandle), alignof(RuntimeHandle)));
    if (runtime == nullptr) return nullptr;
    auto *domain = make_domain();
    if (domain == nullptr) {
        ::abix_allocator_free(runtime);
        return nullptr;
    }
    ::new (runtime) RuntimeHandle{ABIX_RUNTIME_ABI_VERSION, domain, 0};
    return reinterpret_cast<abix_runtime *>(runtime);
}

ABIX_RUNTIME_API void abix_runtime_destroy(abix_runtime *runtime) {
    auto *handle = reinterpret_cast<RuntimeHandle *>(runtime);
    if (handle == nullptr || handle == &g_runtime) return;
    release_thread_slot(handle);
    handle->domain->~Domain();
    ::abix_allocator_free(handle->domain);
    handle->~RuntimeHandle();
    ::abix_allocator_free(handle);
}

ABIX_RUNTIME_API void *abix_runtime_domain(abix_runtime *runtime) {
    return ensure_domain(reinterpret_cast<RuntimeHandle *>(runtime));
}

ABIX_RUNTIME_API abix_domain *abix_runtime_domain_handle(abix_runtime *runtime) {
    return reinterpret_cast<abix_domain *>(abix_runtime_domain(runtime));
}

ABIX_RUNTIME_API const abix_domain_api *abix_runtime_domain_api(void) { return &g_domain_api; }
ABIX_RUNTIME_API uint64_t abix_runtime_domain_thread_epoch(abix_domain *domain) {
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    return d != nullptr ? d->thread_epoch() : 0;
}

ABIX_RUNTIME_API uint64_t abix_runtime_domain_global_epoch(abix_domain *domain) {
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    return d != nullptr ? d->global_epoch() : 0;
}

ABIX_RUNTIME_API uint8_t abix_runtime_domain_reclaimed_through(abix_domain *domain, uint64_t token, uint8_t cls) {
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (d == nullptr) return 0;
    return d->reclaimed_through(token, static_cast<skl::abix::rcu::core::ReclaimClass>(cls)) ? 1U : 0U;
}

ABIX_RUNTIME_API void *abix_runtime_domain_acquire_reader(abix_domain *domain) {
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    return d != nullptr ? d->acquire_reader() : nullptr;
}

ABIX_RUNTIME_API void abix_runtime_domain_release_reader(abix_domain *domain, void *slot) {
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (d != nullptr) d->release_reader(static_cast<skl::abix::rcu::core::ThreadState *>(slot));
}

ABIX_RUNTIME_API void abix_runtime_set_enter_hook(abix_domain *domain, void (*fn)(uint64_t, void *), void *ctx) {
#ifdef SKL_ABIX_RCU_TEST_HOOKS
    auto *d = reinterpret_cast<skl::abix::rcu::core::Domain *>(domain);
    if (d != nullptr) d->set_enter_hook_for_test(fn, ctx);
#else
    (void)domain;
    (void)fn;
    (void)ctx;
#endif
}


ABIX_RUNTIME_API uint64_t abix_runtime_next_module_id(abix_runtime *runtime) {
    auto *handle = reinterpret_cast<RuntimeHandle *>(runtime);
    if (handle == nullptr) return 0;
    return skl::abix::utils::inc_acq_rel(&handle->next_module_id);
}

ABIX_RUNTIME_API abix_rcu_thread *abix_runtime_rcu_thread(abix_runtime *runtime) {
    auto *handle = reinterpret_cast<RuntimeHandle *>(runtime);
    auto *domain = ensure_domain(handle);
    if (domain == nullptr) return nullptr;
    ThreadSlot *slot = thread_slot(handle);
    if (slot == nullptr) return nullptr;
    if (slot->state == nullptr) slot->state = domain->acquire_reader();
    return reinterpret_cast<abix_rcu_thread *>(slot->state);
}

ABIX_RUNTIME_API const abix_rcu_layout *abix_runtime_rcu_layout(void) { return &g_rcu_layout; }

ABIX_RUNTIME_API void abix_runtime_set_rcu_layout_for_test(uint32_t max_readers, uint32_t cache_line_size,
    uint32_t thread_state_size, uint32_t epoch_size, uint32_t epoch_align) {
    g_rcu_layout = abix_rcu_layout{
        ABIX_RUNTIME_RCU_LAYOUT_VERSION,
        max_readers,
        cache_line_size,
        thread_state_size,
        epoch_size,
        epoch_align,
    };
}

}   // extern "C"
