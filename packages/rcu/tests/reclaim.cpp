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
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.rcu_tests_reclaim;

import skl.abix.conf;
import skl.abix.rcu;
import std.compat;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::operator""_test;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

class HeldReader {
public:
    explicit HeldReader(skl::abix::rcu::Domain &domain)
        : _domain(domain) {
        _thread = std::thread([this] {
            _domain.enter();
            _inside.store(true, std::memory_order_release);
            while (!_release.load(std::memory_order_acquire))
                std::this_thread::yield();
            _domain.exit();
        });
        while (!_inside.load(std::memory_order_acquire))
            std::this_thread::yield();
    }
    HeldReader(const HeldReader &) = delete;
    HeldReader &operator=(const HeldReader &) = delete;
    ~HeldReader() { release(); }
    void release() noexcept {
        _release.store(true, std::memory_order_release);
        if (_thread.joinable()) _thread.join();
    }

private:
    skl::abix::rcu::Domain &_domain;
    std::thread _thread;
    std::atomic<bool> _inside{false};
    std::atomic<bool> _release{false};
};
int g_batched_reclaimed = 0;
int g_eager_reclaimed = 0;
int g_reentrant_calls = 0;
skl::abix::rcu::Domain *g_reentrant_domain = nullptr;

void reclaim_reentrant(void *p) noexcept {
    ++g_reentrant_calls;
    if (g_reentrant_domain != nullptr) {
        // These must return without nesting a collection: the callback runs
        // outside the writer lock, but re-entering the collector on the same
        // thread is not a supported operation.
        g_reentrant_domain->synchronize();
        g_reentrant_domain->try_collect();
        (void)g_reentrant_domain->synchronize_until(skl::abix::rcu::Deadline::after_ms(1));
    }
    delete static_cast<int *>(p);
}

void reclaim_batched_token(void *p) noexcept {
    ++g_batched_reclaimed;
    delete static_cast<int *>(p);
}

void reclaim_eager_token(void *p) noexcept {
    ++g_eager_reclaimed;
    delete static_cast<int *>(p);
}
}   // namespace

// `Domain::retire` defers to the batched epoch advancement (every
// skl::abix::RCU_EPOCH_BATCH `synchronize()` calls), which is what keeps a
// swapped-out module's image - and therefore its mapping - alive for a while.
// `Domain::retire_eager` is reclaimed by the next `synchronize_eager()`, which is
// what lets the very next `build` reuse a retired index slot array. The two
// classes must not interfere in either direction, or one of the two behaviours
// silently disappears.
UTest case_1403{"44.reclaim_classes_batched_and_eager", tag{"[rcu][reclaim]"}, [] {
                    auto &dom = skl::abix::rcu::DomainProxy::process();

                    "44a.an eager node is reclaimed by the next eager synchronize"_test = [&] {
                        g_eager_reclaimed = 0;
                        dom.retire_eager(new int(1), reclaim_eager_token);
                        dom.synchronize_eager();
                        expect(fatal(static_cast<bool>(g_eager_reclaimed == 1)));
                    };

                    "44b.eager rounds do not shorten the batched deferral"_test = [&] {
                        g_batched_reclaimed = 0;
                        dom.retire(new int(1), reclaim_batched_token);

                        // This is the property that keeps an alternating hot reload on the loader's
                        // cheap "already resident" path: the retired image survives eager rounds,
                        // which now happen on every reload.
                        for (int i = 0; i < 4 * skl::abix::RCU_EPOCH_BATCH; ++i)
                            dom.synchronize_eager();
                        expect(fatal(static_cast<bool>(g_batched_reclaimed == 0)));

                        for (int i = 0; i < skl::abix::RCU_EPOCH_BATCH; ++i)
                            dom.synchronize();
                        expect(fatal(static_cast<bool>(g_batched_reclaimed == 1)));
                    };

                    "44c.an eager node is not collected by the batched cadence"_test = [&] {
                        g_eager_reclaimed = 0;
                        dom.retire_eager(new int(1), reclaim_eager_token);

                        for (int i = 0; i < skl::abix::RCU_EPOCH_BATCH; ++i)
                            dom.synchronize();
                        expect(fatal(static_cast<bool>(g_eager_reclaimed == 0)));

                        dom.synchronize_eager();
                        expect(fatal(static_cast<bool>(g_eager_reclaimed == 1)));
                    };
                }};

// `synchronize_until()` answers exactly one question - was the requested grace period
// proven within the deadline - and a false answer must not be mistaken for progress:
// no watermark moves, no callback runs, and the domain stays usable afterwards.
UTest case_3413{"RT-03.reclaim callbacks run outside the writer lock", tag{"[rcu][reclaim][reentry]"}, [] {
                    auto &dom = skl::abix::rcu::DomainProxy::process();
                    g_reentrant_calls = 0;
                    g_reentrant_domain = &dom;

                    dom.retire_eager(new int(1), reclaim_reentrant);
                    dom.synchronize_eager();
                    g_reentrant_domain = nullptr;

                    expect(fatal(static_cast<bool>(g_reentrant_calls == 1)));
                }};

UTest case_3866{"45.synchronize_until_bounds_only_the_wait", tag{"[rcu][reclaim][deadline]"}, [] {
                    using skl::abix::rcu::Deadline;
                    using skl::abix::rcu::ReclaimClass;
                    auto &dom = skl::abix::rcu::DomainProxy::process();

                    "45a.deadline shapes"_test = [&] {
                        expect(fatal(static_cast<bool>(!Deadline::never().bounded())));
                        expect(fatal(static_cast<bool>(!Deadline::never().expired())));
                        expect(fatal(static_cast<bool>(Deadline::after_ms(0).bounded())));
                        expect(fatal(static_cast<bool>(Deadline::after_ms(0).expired())));   // a non-blocking probe
                        expect(fatal(static_cast<bool>(!Deadline::after_ms(1'000).expired())));
                    };

                    "45b.no reader: proven, and the token is reclaimed"_test = [&] {
                        g_batched_reclaimed = 0;
                        const uint64_t token = dom.retire_token(new int(1), reclaim_batched_token);
                        expect(fatal(static_cast<bool>(token != 0)));
                        expect(fatal(static_cast<bool>(!dom.reclaimed_through(token, ReclaimClass::BATCHED))));

                        expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(50)))));
                        expect(fatal(static_cast<bool>(dom.reclaimed_through(token, ReclaimClass::BATCHED))));
                        expect(fatal(static_cast<bool>(g_batched_reclaimed >= 1)));
                    };

                    "45c.a held reader times out: nothing reclaimed, epoch already advanced"_test = [&] {
                        g_batched_reclaimed = 0;
                        HeldReader reader(dom);
                        const uint64_t token = dom.retire_token(new int(1), reclaim_batched_token);

                        expect(fatal(static_cast<bool>(!dom.synchronize_until(Deadline::after_ms(5)))));   // not proven
                        expect(fatal(static_cast<bool>(!dom.reclaimed_through(token, ReclaimClass::BATCHED))));
                        expect(fatal(static_cast<bool>(g_batched_reclaimed == 0)));   // no callback ran

                        // The advancement is irreversible, so the reader now holds an epoch older than
                        // the one the timed-out call published. A later call must still be able to make
                        // progress - this is the intermediate state the contract has to survive.
                        expect(fatal(static_cast<bool>(!dom.synchronize_until(Deadline::after_ms(5)))));
                        expect(fatal(static_cast<bool>(!dom.reclaimed_through(token, ReclaimClass::BATCHED))));

                        reader.release();
                        expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));
                        expect(fatal(static_cast<bool>(dom.reclaimed_through(token, ReclaimClass::BATCHED))));
                        expect(fatal(static_cast<bool>(g_batched_reclaimed == 1)));
                    };

                    "45d.a timed-out call does not leave the handshake stuck"_test = [&] {
                        HeldReader reader(dom);
                        const uint64_t token = dom.retire_token(new int(1), reclaim_batched_token);
                        for (int i = 0; i < 8; ++i)
                            expect(fatal(static_cast<bool>(!dom.synchronize_until(Deadline::after_ms(1)))));
                        reader.release();

                        // If the timed-out calls had left `sync` set, this would time out (or spin)
                        // instead of returning true.
                        expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));
                        expect(fatal(static_cast<bool>(dom.reclaimed_through(token, ReclaimClass::BATCHED))));
                    };

                    "45e.retire_token(0) is never claimed as reclaimed"_test = [&] {
                        expect(fatal(static_cast<bool>(!dom.reclaimed_through(0, ReclaimClass::BATCHED))));
                        expect(fatal(static_cast<bool>(!dom.reclaimed_through(0, ReclaimClass::EAGER))));
                    };
                }};

// The advancement diagnostics are opt-in. The default build must answer `stats()`
// with an all-zero snapshot and a no-op `reset_stats()`, without taking the writer
// lock. Guarded by the macro so the same file also compiles with diagnostics on
// (`test_all` unity build, or a `-DSKL_ABIX_RCU_ENABLE_STATS=1` build), where this
// case simply does not apply; the wiring itself is covered by `rcu_stats_test`.
#if !SKL_ABIX_RCU_ENABLE_STATS
UTest case_7525{"47.advance_diagnostics_are_compiled_out_by_default", tag{"[rcu][reclaim][stats]"}, [] {
                    auto &dom = skl::abix::rcu::DomainProxy::process();
                    expect(fatal(static_cast<bool>(!skl::abix::rcu::Domain::stats_enabled())));

                    const auto s = dom.stats();
                    expect(fatal(static_cast<bool>(s.advance_attempts == 0)));
                    expect(fatal(static_cast<bool>(s.advance_contentions == 0)));
                    expect(fatal(static_cast<bool>(s.advance_retries == 0)));
                    expect(fatal(static_cast<bool>(s.advance_timeouts == 0)));
                    expect(fatal(static_cast<bool>(s.advance_max_wait_ns == 0)));
                    expect(fatal(static_cast<bool>(s.grace_period_timeouts == 0)));
                    expect(fatal(static_cast<bool>(s.retired_backlog == 0)));
                    expect(fatal(static_cast<bool>(s.retired_oldest_age_ns == 0)));
                    expect(fatal(static_cast<bool>(s.registered_threads == 0)));

                    dom.reset_stats();   // must be a no-op, not an error
                }};
#endif
