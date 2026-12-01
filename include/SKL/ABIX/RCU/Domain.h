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
#ifndef SKL_ABIX_RCU_DOMAIN_H
#define SKL_ABIX_RCU_DOMAIN_H
#include <new>

#include <stdlib.h>

#include "SKL/ABIX/RCU/Deadline.h"
#include "SKL/ABIX/Runtime/RuntimeABI.h"
#include "SKL/ABIX/Util/Atomic.h"
#include "SKL/ABIX/Util/Mem.h"
#include "SKL/ABIX/Util/Tsan.h"

#ifndef SKL_ABIX_RCU_EPOCH_BATCH
#  define SKL_ABIX_RCU_EPOCH_BATCH 8
#endif
#ifndef SKL_ABIX_CACHE_LINE_SIZE
#  define SKL_ABIX_CACHE_LINE_SIZE 64
#endif
#ifndef SKL_ABIX_RCU_BATCH_PUBLISH
#  define SKL_ABIX_RCU_BATCH_PUBLISH 64
#endif
// Optional advancement diagnostics. Off by default: when it is not defined every
// counter update compiles away (they sit behind `if constexpr`), so the default
// build keeps the same reader path and the same advancement path. Enabling it adds
// a handful of relaxed increments on the writer side only, plus one clock reading
// per retired node so `retired_oldest_age_ns` can be reported.
#ifndef SKL_ABIX_RCU_ENABLE_STATS
#  define SKL_ABIX_RCU_ENABLE_STATS 0
#endif

namespace skl::abix::rcu {

using ReclaimFn = void (*)(void *object) noexcept;

// Retired objects carry one of two deferral policies, because two consumers want
// different things out of the same grace period:
//
//   * `retire()`       - batched. Collected when `synchronize()` advances the
//                        epoch, which it only does every
//                        SKL_ABIX_RCU_EPOCH_BATCH calls. This is what keeps a
//                        reloaded module's image mapped for a while, so alternating
//                        between two module files keeps hitting the loader's cheap
//                        "already resident" path.
//   * `retire_eager()` - collected by `synchronize_eager()`, i.e. by the next one.
//                        A retired index slot array is only worth keeping if the
//                        *next* `build` can reuse its buffer, and that build is one
//                        reload away, not eight.
//
// Both classes wait for the same grace period (readers passed); only the
// collection trigger differs, and each class tracks its own "collected up to"
// watermark so one class cannot swallow the other's safe epoch.
enum class ReclaimClass : uint8_t {
    batched = 0,
    eager = 1
};

#ifndef SKL_ABIX_RCU_MAX_READERS
#  define SKL_ABIX_RCU_MAX_READERS 4'096
#endif

// One fixed reader slot. Threads claim a slot on first `enter()` and release it
// when the process-wide TLS owner is destroyed, so the reader table is bounded
// and reusable instead of growing with every thread that ever entered.
struct ThreadState {
    uint64_t epoch = 0;
    uint32_t state = 0;   // 0 = free, 1 = claimed
    uint32_t reserved = 0;
};

struct RetiredNode {
    void *object;
    uint64_t epoch;
    ReclaimFn reclaim;
    ReclaimClass cls;
    RetiredNode *next;
    // Monotonic clock reading taken when the node was queued. Only written when
    // SKL_ABIX_RCU_ENABLE_STATS is on; the field stays in the layout either way so
    // enabling diagnostics never changes the node's ABI.
    uint64_t retired_at_ns = 0;
};

struct RetiredBatch {
    RetiredNode *head = nullptr;
    RetiredNode *tail = nullptr;
    uint32_t count = 0;
    // The class and safe epoch this batch was detached at. `run_reclaim` uses
    // them to advance the reclaimed-through watermark only after every callback
    // in the batch has returned.
    ReclaimClass cls = ReclaimClass::batched;
    uint64_t through = 0;
};

struct alignas(SKL_ABIX_CACHE_LINE_SIZE) Epoch {
    uint64_t global = 1;
    uint64_t completed = 0;
    uint64_t completed_eager = 0;
    uint64_t sync = 0;
};

class Domain {
public:
    // Optional advancement diagnostics (see SKL_ABIX_RCU_ENABLE_STATS).
    //
    // These exist to answer one question before any fairness mechanism is built:
    // does a writer actually starve on the advancement right, or is the current
    // preemptive retry loop good enough in practice? Two failure modes that a
    // single "RCU timeout" number would conflate are kept apart:
    //
    //   * advance_timeouts      - never got the advancement right: another writer
    //                             kept `sync` for the whole deadline.
    //   * grace_period_timeouts - owned the advancement, but a reader did not
    //                             leave before the deadline.
    //   * deferred_batched is not a timeout at all and is reported by the Object
    //     layer (`ReclaimOutcome`), not here.
    //
    // `registered_threads`, `retired_backlog` and `retired_oldest_age_ns` are gauges
    // sampled by `stats()`, not counters.
    struct Stats {
        uint64_t advance_attempts = 0;        // times a thread tried to take the advancement
        uint64_t advance_contentions = 0;     // attempts that found another owner in `sync`
        uint64_t advance_retries = 0;         // failed advancement attempts retried by synchronize_until
        uint64_t advance_timeouts = 0;        // gave up waiting for the advancement at the deadline
        uint64_t advance_max_wait_ns = 0;     // longest observed wait for the advancement
        uint64_t grace_period_timeouts = 0;   // owned the advancement, did not prove the grace period
        uint64_t retired_backlog = 0;         // nodes still queued at the time of the snapshot
        uint64_t retired_oldest_age_ns = 0;   // age of the oldest queued node at the snapshot
        // Reader slots currently claimed by live threads. The table is a fixed
        // array (SKL_ABIX_RCU_MAX_READERS); a slot is released on thread exit and
        // reused, so this tracks concurrency rather than total thread churn.
        uint64_t registered_threads = 0;
    };

    // Whether this build collects the diagnostics above. When false, `stats()`
    // returns an all-zero snapshot without taking the writer lock.
    static constexpr bool stats_enabled() noexcept { return SKL_ABIX_RCU_ENABLE_STATS != 0; }

    // The process-wide domain is owned by the `libabix-runtime` support library
    // (see Runtime/RuntimeABI.h). Calling through the C ABI instead of a local
    // `static` is what makes two `-fvisibility=hidden` DSOs share one domain.
    //
    // The first call in an image still resolves the address through that ABI;
    // later calls return the cached pointer. This is not a second owner: every
    // image caches the same address, `abix_runtime_domain()` remains the only
    // place that decides it, and an image that is unloaded and reloaded resolves
    // it again in the new image. Without the cache, `Function::call()` pays two
    // cross-DSO calls per access (four per call, because it enters and exits).
    // Whether the support library's RCU layout matches this image. The Domain is
    // process-wide but its reader table, cache-line size and reader/epoch
    // layouts are compile-time constants in each image; a mismatch would make
    // one image index another image's table with the wrong stride. Checked once
    // per image and before any reader/writer operation.
    static bool shared_layout_ok() noexcept {
        static const bool ok = [] {
            const abix_rcu_layout *layout = ::abix_runtime_rcu_layout();
            return layout != nullptr
                && layout->version == ABIX_RUNTIME_RCU_LAYOUT_VERSION
                && layout->max_readers == SKL_ABIX_RCU_MAX_READERS
                && layout->cache_line_size == SKL_ABIX_CACHE_LINE_SIZE
                && layout->thread_state_size == sizeof(ThreadState)
                && layout->epoch_size == sizeof(Epoch)
                && layout->epoch_align == alignof(Epoch);
        }();
        return ok;
    }

    static Domain &instance() noexcept {
        static Domain * const cached = static_cast<Domain *>(::abix_runtime_domain(::abix_runtime_process()));
        return *cached;
    }

    // Enter a read-side critical section. The registration is a two-step
    // handshake because a writer may advance the epoch between reading it and
    // publishing it to the thread slot:
    //
    //   1. read the global epoch;
    //   2. publish it to the thread slot;
    //   3. re-read the global epoch and retry if it moved.
    //
    // If the epoch moved, the writer may already have scanned the reader list
    // and proven a grace period for the epoch this thread was about to publish;
    // publishing the new epoch before using any object retired at the old one
    // keeps that object alive. All three operations are sequentially consistent
    // so the retry and the writer's scan take part in one total order.
    //
    // The caller must not load the protected object before this returns. Use
    // `LockGuard::load()` (or load the pointer after constructing the guard),
    // never "load the pointer, then enter".
    // Returns false when this image or thread cannot take a reader slot (layout
    // mismatch or a full process table). The caller must not treat that as a
    // protected section; `LockGuard` reports it through `valid()`.
    bool enter() noexcept {
        auto *t = get_thread();
        if (t == nullptr) return false;
        for (;;) {
            const uint64_t epoch = util::load_seq_cst(&_epoch.global);
#ifdef SKL_ABIX_RCU_TEST_HOOKS
            if (_enter_hook.fn != nullptr) _enter_hook.fn(epoch, _enter_hook.ctx);
#endif
            util::store_seq_cst(&t->epoch, epoch);
            if (util::load_seq_cst(&_epoch.global) == epoch) return true;
        }
    }

    // Leaving the section publishes "this reader is no longer inside" and has to
    // order that after the reader's last protected access. A release store is
    // sufficient: the writer's scan loads the slot with acquire semantics, so a
    // scan that observes 0 has a happens-before edge from the access to the
    // later reclaim, and a scan that observes a stale epoch simply waits.
    // seq_cst would add a second locked operation to every bracket for no extra
    // ordering; the publish in enter() is the store that actually needs it (see
    // the handshake comment above).
    void exit() noexcept {
        auto *t = get_thread();
        if (t != nullptr) util::store_release(&t->epoch, 0ULL);
    }

    // The epoch this thread has published while inside a read-side section, or 0
    // outside one. Exposed for diagnostics and the registration regression test.
    uint64_t thread_epoch() noexcept { return util::load_seq_cst(&get_thread()->epoch); }

#ifdef SKL_ABIX_RCU_TEST_HOOKS
    // Test-only seam: runs after the first global-epoch read and before the
    // thread slot is published, so a test can force a writer advance into that
    // exact window. Compiled into a test TU with SKL_ABIX_RCU_TEST_HOOKS; the
    // field stays in the domain layout unconditionally so the shared Domain
    // remains layout-compatible with DSOs built without the hook.
    void set_enter_hook_for_test(void (*fn)(uint64_t, void *), void *ctx) noexcept {
        _enter_hook.fn = fn;
        _enter_hook.ctx = ctx;
    }
#endif

    void retire(void *object, ReclaimFn reclaim) noexcept { retire_impl(object, reclaim, ReclaimClass::batched); }

    // Reclaimed on the next `synchronize_eager()` rather than on the next batched
    // epoch advancement. Use it for objects whose only value is becoming reusable
    // soon (a retired index slot array); use `retire` for objects whose deferral is
    // itself useful (a module image that keeps a file mapped).
    void retire_eager(void *object, ReclaimFn reclaim) noexcept { retire_impl(object, reclaim, ReclaimClass::eager); }

    // The epoch a retired object was queued at ("token"). Together with
    // `reclaimed_through` it answers "has the domain already released that object?"
    // without the caller having to observe its own reclaim callback.
    uint64_t retire_token(void *object, ReclaimFn reclaim) noexcept {
        return retire_impl(object, reclaim, ReclaimClass::batched);
    }

    // Whether the given class has already been collected through `token`, i.e. every
    // object retired at or before that epoch has had its reclaim callback run.
    // Monotonic per class, and only ever advanced after a grace period was proven.
    bool reclaimed_through(uint64_t token, ReclaimClass cls) const noexcept {
        const uint64_t completed = (cls == ReclaimClass::eager) ? util::load_acquire(&_epoch.completed_eager)
                                                                : util::load_acquire(&_epoch.completed);
        return token != 0 && completed >= token;
    }

    void synchronize() noexcept;

    // Advances the epoch now instead of every SKL_ABIX_RCU_EPOCH_BATCH calls and
    // reclaims the eager class only, so it does not shorten the deferral the
    // batched class was tuned for. Cheap when there is nothing to collect.
    void synchronize_eager() noexcept;

    // Requests one grace period and waits for it at most until `deadline`.
    //
    //   true  - the requested grace period **was proven**: every reader that could
    //           still be traversing objects retired before the advancement has left
    //           its critical section. Nothing more: this does not promise that a
    //           collection scan ran, and it does not promise that any particular
    //           reclaim callback has executed (`reclaimed_through` answers that).
    //   false - the grace period was **not proven** within the deadline. Either the
    //           deadline expired while a reader was still inside, or this thread never
    //           got to perform the advancement because another writer held it. A false
    //           result says nothing about whether readers have left, it never advances
    //           the reclaimed-through watermark, and it never runs a reclaim callback,
    //           so a caller must not release anything on the strength of it.
    //
    // Unlike `synchronize()` this always asks for a real grace period (it does not
    // take the batched early return), which is the documented trade of enabling a
    // bounded wait. The epoch advancement is irreversible, so a timeout still leaves
    // the domain consistent and later synchronizations keep working.
    bool synchronize_until(Deadline deadline) noexcept;

    void try_collect() noexcept {
        if (!shared_layout_ok()) return;
        // Reclaim callbacks run outside the writer lock; a callback that calls
        // back into the domain must not start a nested collection.
        if (in_reclaim()) return;
        if (!try_lock_writer()) return;

        publish_local_batch_locked();

        uint64_t current_epoch = util::load_relaxed(&_epoch.global);
        unlock_writer();

        uint64_t min_epoch = current_epoch;
        const uint32_t high_water = util::load_acquire(&_reader.high_water);
        for (uint32_t i = 0; i < high_water && i < reader_capacity(); ++i) {
            const ThreadState &t = _threads[i];
            if (util::load_acquire(&t.state) == 0) continue;
            const uint64_t e = util::load_acquire(&t.epoch);
            if (e != 0 && e < min_epoch) min_epoch = e;
        }

        if (min_epoch > 1) {
            RetiredBatch eager;
            RetiredBatch batched;
            lock_writer();
            eager = take_retired_locked(min_epoch - 1, ReclaimClass::eager);
            batched = take_retired_locked(min_epoch - 1, ReclaimClass::batched);
            unlock_writer();
            run_reclaim(eager);
            run_reclaim(batched);
        }
    }

    uint64_t global_epoch() const noexcept { return util::load_relaxed(&_epoch.global); }

    // Fixed capacity of the reader table. A host that needs more concurrent
    // readers configures SKL_ABIX_RCU_MAX_READERS at build time.
    static constexpr uint32_t reader_capacity() noexcept { return SKL_ABIX_RCU_MAX_READERS; }

    // Runtime-support entry points: the process-wide TLS owner in
    // libabix-runtime claims one slot per thread and releases it at thread exit.
    // Public only so the support library can call them.
    ThreadState *acquire_reader() noexcept {
        if (!shared_layout_ok()) return nullptr;
        // Registering a reader must not race an advancement that already scanned
        // the slot table and is about to collect. Holding the writer lock makes
        // the claim visible before the next scan; a reader that arrives while a
        // grace period is in progress waits, then reads the advanced epoch. This
        // is the first-enter path only, not the per-operation read path.
        lock_writer();
        uint32_t high_water = util::load_acquire(&_reader.high_water);
        for (uint32_t i = 0; i < high_water; ++i) {
            ThreadState &candidate = _threads[i];
            if (util::cas_relaxed(&candidate.state, 0U, 1U)) {
                util::store_seq_cst(&candidate.epoch, 0ULL);
                util::inc_relaxed(&_reader.active);
                unlock_writer();
                return &candidate;
            }
        }
        if (high_water < reader_capacity()) {
            ThreadState &slot = _threads[high_water];
            util::store_seq_cst(&slot.epoch, 0ULL);
            util::store_release(&slot.state, 1U);
            util::store_release(&_reader.high_water, high_water + 1);
            util::inc_relaxed(&_reader.active);
            unlock_writer();
            return &slot;
        }
        unlock_writer();
        return nullptr;
    }

    void release_reader(ThreadState *slot) noexcept {
        if (slot == nullptr || !shared_layout_ok()) return;
        util::store_seq_cst(&slot->epoch, 0ULL);
        util::store_release(&slot->state, 0U);
        util::dec_relaxed(&_reader.active);
    }

    // Snapshot of the optional diagnostics. The counters are read with relaxed
    // loads (they are advisory, not a synchronisation primitive); the two gauges
    // are taken under the writer lock so the retired list cannot change while it
    // is walked. Cheap enough for a diagnostics endpoint, not for a hot loop.
    Stats stats() noexcept {
        Stats snapshot;
        if (!shared_layout_ok()) return snapshot;
        if constexpr (stats_enabled()) {
            lock_writer();
            snapshot.advance_attempts = util::load_relaxed(&_counters.advance_attempts);
            snapshot.advance_contentions = util::load_relaxed(&_counters.advance_contentions);
            snapshot.advance_retries = util::load_relaxed(&_counters.advance_retries);
            snapshot.advance_timeouts = util::load_relaxed(&_counters.advance_timeouts);
            snapshot.advance_max_wait_ns = util::load_relaxed(&_counters.advance_max_wait_ns);
            snapshot.grace_period_timeouts = util::load_relaxed(&_counters.grace_period_timeouts);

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
            snapshot.registered_threads = util::load_relaxed(&_reader.active);
            unlock_writer();
        }
        return snapshot;
    }

    // Zeroes the counters. The gauges need no reset: they are computed on read.
    void reset_stats() noexcept {
        if constexpr (stats_enabled()) {
            lock_writer();
            util::store_relaxed(&_counters.advance_attempts, 0ULL);
            util::store_relaxed(&_counters.advance_contentions, 0ULL);
            util::store_relaxed(&_counters.advance_retries, 0ULL);
            util::store_relaxed(&_counters.advance_timeouts, 0ULL);
            util::store_relaxed(&_counters.advance_max_wait_ns, 0ULL);
            util::store_relaxed(&_counters.grace_period_timeouts, 0ULL);
            unlock_writer();
        }
    }

private:
    // Queues an object for reclamation and returns the epoch it was queued at, or 0
    // when the node could not be allocated (nothing was queued in that case).
    uint64_t retire_impl(void *object, ReclaimFn reclaim, ReclaimClass cls) noexcept {
        uint64_t current_epoch = util::load_relaxed(&_epoch.global);
        auto *r = ::skl::abix::mem::create_temporary<RetiredNode>(object, current_epoch, reclaim, cls, nullptr);
        if (!r) return 0;
        if constexpr (stats_enabled()) {
            r->retired_at_ns = detail::monotonic_now_ns();
        }

        auto &batch = local_batch();
        if (batch.tail)
            batch.tail->next = r;
        else
            batch.head = r;
        batch.tail = r;
        batch.count++;

        if (batch.count >= SKL_ABIX_RCU_BATCH_PUBLISH) publish_local_batch();
        return current_epoch;
    }

    ThreadState *get_thread() noexcept {
        // Only the pointer is kept per DSO: the slot itself is claimed once by
        // the process-wide TLS owner in libabix-runtime and released when that
        // thread exits. The stable slot array makes reuse safe; there is no
        // per-thread allocation or unlink to race a lock-free reader scan.
        struct cache {
            ThreadState *t = nullptr;
        };
        thread_local cache w;
        if (w.t) return w.t;
        if (!shared_layout_ok()) return nullptr;

        w.t = reinterpret_cast<ThreadState *>(::abix_runtime_rcu_thread(::abix_runtime_process()));
        return w.t;
    }

    static RetiredBatch &local_batch() noexcept {
        thread_local RetiredBatch batch{};
        return batch;
    }

    void publish_local_batch_locked() noexcept {
        auto &batch = local_batch();
        if (!batch.head) return;

        batch.tail->next = _reader.retired;
        _reader.retired = batch.head;
        batch.head = nullptr;
        batch.tail = nullptr;
        batch.count = 0;
    }

    void publish_local_batch() noexcept {
        lock_writer();
        publish_local_batch_locked();
        unlock_writer();
    }

    // Reads the reader list without holding the writer lock and reports whether every
    // reader that could still be traversing objects retired at or before `target` has
    // left. A thread that entered *after* an advancement holds an epoch above
    // `target` and passes immediately, so continuously arriving readers cannot hold a
    // grace period open; only readers that were already inside (or that entered
    // before the advancement) block it.
    bool readers_passed(uint64_t target) noexcept {
        lock_writer();
        const uint32_t high_water = util::load_acquire(&_reader.high_water);
        for (uint32_t i = 0; i < high_water && i < reader_capacity(); ++i) {
            const ThreadState &t = _threads[i];
            if (util::load_acquire(&t.state) == 0) continue;
            // seq_cst pairs with Domain::enter's publish-and-recheck handshake:
            // if this load observes the newly published epoch, the reader is
            // inside; if it observes 0 or an older epoch, the reader either has
            // not started or will see the advance in its own recheck.
            const uint64_t epoch = util::load_seq_cst(&t.epoch);
            if (epoch != 0 && epoch <= target) {
                unlock_writer();
                return false;
            }
        }
        unlock_writer();
        return true;
    }

    void lock_writer() noexcept {
        while (util::exchange_acq_rel(&_writer.lock, 1U) != 0U)
            while (util::load_relaxed(&_writer.lock) != 0U) {}
        SKL_ABIX_TSAN_ACQUIRE(this);
    }

    void unlock_writer() noexcept {
        SKL_ABIX_TSAN_RELEASE(this);
        util::store_release(&_writer.lock, 0U);
    }

    bool try_lock_writer() noexcept {
        if (util::exchange_acq_rel(&_writer.lock, 1U) != 0U) return false;
        SKL_ABIX_TSAN_ACQUIRE(this);
        return true;
    }

    // Shared body of the two synchronize entry points; `eager` selects which class
    // is collected (and skips the batch counter).
    void synchronize_impl(bool eager) noexcept;

    // Takes ownership of one epoch advancement. Returns false when another writer
    // already owns it (the caller must not touch `sync` in that case). The owner is
    // responsible for clearing `sync` on every path out.
    //
    // This is a preemptive attempt, not a fair one: there is no queue and no
    // ordering, so a retrying caller can lose indefinitely to later writers. That
    // is a documented property, not a bug - see `Stats` and the D-1 notes in
    // memory/Optimize-plan.md for why fairness is measured before it is implemented.
    bool begin_advance(uint64_t &old_epoch) noexcept {
        lock_writer();
        publish_local_batch_locked();
        if constexpr (stats_enabled()) {
            util::inc_relaxed(&_counters.advance_attempts);
        }
        if (util::load_relaxed(&_epoch.sync) != 0) {
            if constexpr (stats_enabled()) {
                util::inc_relaxed(&_counters.advance_contentions);
            }
            unlock_writer();
            return false;
        }
        old_epoch = util::load_seq_cst(&_epoch.global);
        util::inc_seq_cst(&_epoch.global);
        util::store_release(&_epoch.sync, old_epoch + 1);
        unlock_writer();
        return true;
    }

    // Clears `sync` after an advancement owned by this thread, optionally collecting
    // both classes. A proven grace period covers both, so a bounded wait reclaims the
    // eager class (index buffers) and the batched class (images) in one pass.
    void end_advance(uint64_t old_epoch, bool collect_now) noexcept {
        RetiredBatch eager;
        RetiredBatch batched;
        lock_writer();
        if (collect_now) {
            eager = take_retired_locked(old_epoch, ReclaimClass::eager);
            batched = take_retired_locked(old_epoch, ReclaimClass::batched);
        }
        // Clear the advancement before running callbacks: the detached nodes are
        // private to this thread, and another writer is allowed to make progress
        // while a potentially slow callback (dlclose, a destructor chain) runs.
        util::store_release(&_epoch.sync, 0);
        unlock_writer();
        run_reclaim(eager);
        run_reclaim(batched);
    }

    // ── Collector ────────────────────────────────────────────

    // Detaches the retired nodes of one class whose epoch is at or below
    // `safe_epoch`, i.e. every reader that could still be traversing them has
    // passed. Each class has its own watermark: a batched collect must not mark the
    // eager class as done (and vice versa), or the other class's pending nodes
    // would never be looked at again. Must be called with the writer lock held;
    // the caller runs `run_reclaim` after unlocking.
    RetiredBatch take_retired_locked(uint64_t safe_epoch, ReclaimClass cls) noexcept {
        RetiredBatch out;
        const size_t index = static_cast<size_t>(cls);
        uint64_t &completed = (cls == ReclaimClass::eager) ? _epoch.completed_eager : _epoch.completed;
        // The watermark is read lock-free by `reclaimed_through`, so every access
        // goes through the atomic helpers; a plain store here would be a mixed
        // atomic/non-atomic access (and TSAN correctly flags it).
        if (safe_epoch <= util::load_acquire(&completed)) return out;
        // Only one batch of a class is in flight at a time. Without this, a later
        // batch with a higher safe epoch could advance the watermark before this
        // batch's callbacks finish.
        if (_reclaim_in_progress[index] != 0) return out;
        _reclaim_in_progress[index] = 1;
        out.cls = cls;
        out.through = safe_epoch;

        RetiredNode **prev = &_reader.retired;
        RetiredNode *curr = _reader.retired;

        while (curr) {
            RetiredNode *next = curr->next;
            if (curr->cls == cls && curr->epoch <= safe_epoch) {
                *prev = next;
                curr->next = nullptr;
                if (out.tail)
                    out.tail->next = curr;
                else
                    out.head = curr;
                out.tail = curr;
                ++out.count;
            } else {
                prev = &curr->next;
            }
            curr = next;
        }
        return out;
    }

    // Runs reclaim callbacks without the writer lock. A thread-local depth guard
    // makes a callback that calls `synchronize`/`try_collect` return immediately
    // instead of starting a nested advance/collection on the same thread. The
    // reclaimed-through watermark advances only after every callback returns.
    void run_reclaim(RetiredBatch &batch) noexcept {
        uint32_t &depth = reclaim_depth();
        ++depth;
        while (batch.head) {
            RetiredNode *node = batch.head;
            batch.head = node->next;
            if (node->reclaim && node->object) node->reclaim(node->object);
            ::skl::abix::mem::destroy_temporary(node);
        }
        --depth;

        if (batch.through == 0) return;
        const size_t index = static_cast<size_t>(batch.cls);
        uint64_t &completed = (batch.cls == ReclaimClass::eager) ? _epoch.completed_eager : _epoch.completed;
        lock_writer();
        if (batch.through > util::load_relaxed(&completed)) util::store_release(&completed, batch.through);
        _reclaim_in_progress[index] = 0;
        unlock_writer();
    }

    static uint32_t &reclaim_depth() noexcept {
        static thread_local uint32_t depth = 0;
        return depth;
    }

    static bool in_reclaim() noexcept { return reclaim_depth() != 0; }

    struct reader {
        uint32_t high_water = 0;
        uint32_t active = 0;
        RetiredNode *retired = nullptr;
    };

    struct writer {
        uint64_t lock = 0;
    };

    // Declared unconditionally so enabling SKL_ABIX_RCU_TEST_HOOKS in one TU
    // does not change the shared Domain's layout.
    struct EnterHook {
        void (*fn)(uint64_t, void *) = nullptr;
        void *ctx = nullptr;
    };

    // Declared unconditionally, and on its own cache line, so enabling the
    // diagnostics never changes the domain's layout - only whether the fields are
    // written. The counters live on the writer/advancement path, so they must not
    // share a line with the Epoch block.
    struct alignas(SKL_ABIX_CACHE_LINE_SIZE) Counters {
        uint64_t advance_attempts = 0;
        uint64_t advance_contentions = 0;
        uint64_t advance_retries = 0;
        uint64_t advance_timeouts = 0;
        uint64_t advance_max_wait_ns = 0;
        uint64_t grace_period_timeouts = 0;
    };

    // Raises `advance_max_wait_ns` to `ns` if it is a new maximum. A CAS loop
    // rather than a fetch-max so concurrent writers do not lose a larger sample.
    void note_max_wait_ns(uint64_t ns) noexcept {
        uint64_t observed = util::load_relaxed(&_counters.advance_max_wait_ns);
        while (ns > observed && !util::compare_exchange(&_counters.advance_max_wait_ns, observed, ns)) {}
    }

    Epoch _epoch;   // Independent cache line (64 bytes)

    reader _reader;
    writer _writer;
    uint32_t _sync_count = 0;
    // One in-flight callback batch per reclaim class. Written under the writer
    // lock; it keeps a later batch from advancing the watermark early.
    uint32_t _reclaim_in_progress[2] = {0, 0};
    Counters _counters;
    EnterHook _enter_hook;
    ThreadState _threads[SKL_ABIX_RCU_MAX_READERS]{};
};

// RAII read-side section. The intended shape is
//
//     LockGuard guard(domain);
//     Image *image = guard.load(control.image);
//
// `load()` is deliberately the sanctioned way to take the protected pointer: the
// guard has already entered the section, so the caller cannot accidentally
// publish an object pointer before `enter()` (the ordering that the seq_cst
// publish-and-recheck handshake fixes).
class LockGuard;

#ifndef NDEBUG
namespace detail {

// Debug-only ownership ledger for LockGuard. It lives in TLS, so membership is
// the calling thread's identity: a guard passed to another thread (or used after
// its destructor) is not in that thread's ledger and is rejected. This uses the
// thread-local block itself, not an OS thread id that can be reused.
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
        if (_depth < capacity && _guards[_depth] != guard) {
            // Destructor order does not match construction. Fail closed: no
            // guarded call on this thread may trust the ledger after this.
            _depth = 0;
        }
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
#endif

// Not an ABI type: a header-only C++ scope object holding one `Domain&`, with no
// virtual functions and no path through the C ABI. Debug ownership state lives in
// a thread-local ledger outside the object, so its layout is the same in every
// build configuration.
#ifdef ABIX_PORTABLE_DOMAIN
namespace detail {

// Cached once per image: the process-wide operation table and the opaque domain
// handle it expects. The first call still resolves the table through the
// runtime C ABI; later guards pay one indirect call per enter/exit.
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
            || api->exit == nullptr)
            return DomainApiCache{};
        return DomainApiCache{api, handle};
    }();
    return cached;
}

}   // namespace detail
#endif

class LockGuard {
public:
#ifdef ABIX_PORTABLE_DOMAIN
    explicit LockGuard(Domain &d) noexcept
        : _Domain(nullptr)
        , _api(&detail::domain_api()) {
        if (!_api->valid() || _api->api->enter(_api->handle) == 0) return;
        _Domain = &d;
#  ifndef NDEBUG
        detail::guard_ledger().push(this);
#  endif
    }
#else
    explicit LockGuard(Domain &d) noexcept
        : _Domain(&d) {
        if (!_Domain->enter()) {
            _Domain = nullptr;   // no slot or layout mismatch: not protected
            return;
        }
#  ifndef NDEBUG
        detail::guard_ledger().push(this);
#  endif
    }
#endif

    ~LockGuard() noexcept {
#ifndef NDEBUG
        if (_Domain != nullptr) detail::guard_ledger().pop(this);
#endif
#ifdef ABIX_PORTABLE_DOMAIN
        if (_Domain != nullptr) _api->api->exit(_api->handle);
#else
        if (_Domain != nullptr) _Domain->exit();
#endif
        _Domain = nullptr;   // a later valid() must fail in every build
    }

    LockGuard(const LockGuard &) noexcept = delete;
    LockGuard &operator=(const LockGuard &) noexcept = delete;

    // Load a published pointer inside the section. The returned pointer is
    // protected for as long as this guard is alive.
    template<typename T>
    T *load(T *&slot) const noexcept {
        return util::load_acquire(&slot);
    }
    template<typename T>
    const T *load(const T *&slot) const noexcept {
        return util::load_acquire(&slot);
    }

    // The domain this guard protects. Only call this while `valid()` is true.
    Domain &domain() const noexcept { return *_Domain; }

    // False once the guard has been destroyed. Debug also requires this exact
    // object to be on the calling thread's construction ledger, which catches a
    // guard used across threads. Thread affinity remains a documented
    // precondition in Release, not an unchecked semantic.
    bool valid() const noexcept {
#ifndef NDEBUG
        return _Domain != nullptr && detail::guard_ledger().contains(this);
#else
        return _Domain != nullptr;
#endif
    }

private:
    Domain *_Domain;
#ifdef ABIX_PORTABLE_DOMAIN
    const detail::DomainApiCache *_api = nullptr;
#endif
};

inline void Domain::synchronize_impl(bool eager) noexcept {
    if (!shared_layout_ok()) return;
    if (in_reclaim()) return;
    lock_writer();
    publish_local_batch_locked();

    if (util::load_relaxed(&_epoch.sync) != 0) {
        // Counted as an attempt: the caller asked for a synchronize and found the
        // advancement held. (For the batched entry point we cannot know whether the
        // batch gate would have let it advance without disturbing `_sync_count`, so
        // this is counted as an attempt even when the cadence was not yet due.)
        if constexpr (stats_enabled()) {
            util::inc_relaxed(&_counters.advance_attempts);
            util::inc_relaxed(&_counters.advance_contentions);
        }
        unlock_writer();
        while (util::load_acquire(&_epoch.sync) != 0) {}
        return;
    }

    if (!eager) {
        ++_sync_count;
        if (_sync_count < SKL_ABIX_RCU_EPOCH_BATCH) {
            unlock_writer();
            return;
        }
        _sync_count = 0;
    }

    if constexpr (stats_enabled()) {
        util::inc_relaxed(&_counters.advance_attempts);
    }

    uint64_t old_epoch = util::load_seq_cst(&_epoch.global);
    util::inc_seq_cst(&_epoch.global);
    util::store_release(&_epoch.sync, old_epoch + 1);
    unlock_writer();

    while (!readers_passed(old_epoch)) {}

    RetiredBatch batch;
    lock_writer();
    batch = take_retired_locked(old_epoch, eager ? ReclaimClass::eager : ReclaimClass::batched);
    util::store_release(&_epoch.sync, 0);
    unlock_writer();
    run_reclaim(batch);
}

inline void Domain::synchronize() noexcept { synchronize_impl(false); }

inline void Domain::synchronize_eager() noexcept { synchronize_impl(true); }

inline bool Domain::synchronize_until(Deadline deadline) noexcept {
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
                util::inc_relaxed(&_counters.advance_retries);
            }
            if (deadline.bounded() && deadline.expired()) {
                // Timed out waiting for the advancement itself: distinct from a
                // grace-period timeout, which means the advancement was ours.
                if constexpr (stats_enabled()) {
                    util::inc_relaxed(&_counters.advance_timeouts);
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
            if ((++polls & 0xFFu) == 0 && deadline.expired()) {
                proven = false;
                break;
            }
        }

        if constexpr (stats_enabled()) {
            if (!proven) util::inc_relaxed(&_counters.grace_period_timeouts);
        }

        // On a proven grace period both classes are collected (the return value still
        // promises only the grace period: `collect` may early-out on its watermark, and
        // callbacks run for as long as they run).
        end_advance(old_epoch, /*collect_now=*/proven);
        return proven;
    }
}

}   // namespace skl::abix::rcu

#endif   // SKL_ABIX_RCU_DOMAIN_H
