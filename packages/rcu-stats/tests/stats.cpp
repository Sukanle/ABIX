module;
#include <atomic>
#include <thread>
#include <vector>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.rcu_stats_tests_stats;

import abix.test.support;
import skl.abix.conf;
import skl.abix.rcu;
import std.compat;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::operator""_test;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::skip;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

// Advancement diagnostics (`SKL_ABIX_RCU_ENABLE_STATS`).
//
// The counters are compiled out of the default build, so this suite is its own
// executable with the flag forced on by the rcu `stats` feature. It exists to
// answer one question before any fairness mechanism is designed: does a writer
// actually starve on the advancement right, and can the two failure modes be told
// apart - never got the advancement (`advance_timeouts`) versus got it but a
// reader did not leave (`grace_period_timeouts`)?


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

int g_reclaimed = 0;

void reclaim_token(void *p) noexcept {
    ++g_reclaimed;
    delete static_cast<int *>(p);
}

}   // namespace

UTest case_661{
    "47.advance_diagnostics", tag{"[rcu][stats]"}, [] {
        using skl::abix::rcu::Deadline;
        using skl::abix::rcu::Domain;
        auto &dom = skl::abix::rcu::DomainProxy::process();

        expect(fatal(static_cast<bool>(Domain::stats_enabled())));

        "47a.an uncontended advance records no wait"_test = [&] {
            dom.reset_stats();
            g_reclaimed = 0;
            const uint64_t token = dom.retire_token(new int(1), reclaim_token);
            expect(fatal(static_cast<bool>(token != 0)));

            expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));

            const auto s = dom.stats();
            expect(fatal(static_cast<bool>(s.advance_attempts == 1)));      // exactly one owner attempt
            expect(fatal(static_cast<bool>(s.advance_contentions == 0)));   // nobody else was advancing
            expect(fatal(static_cast<bool>(s.advance_retries == 0)));
            expect(fatal(static_cast<bool>(s.advance_timeouts == 0)));
            expect(fatal(static_cast<bool>(s.grace_period_timeouts == 0)));
            expect(fatal(static_cast<bool>(s.advance_max_wait_ns == 0)));   // never had to wait for the right
            expect(fatal(static_cast<bool>(s.retired_backlog == 0)));       // the proven grace period collected it
            expect(fatal(static_cast<bool>(g_reclaimed == 1)));
        };

        "47b.a held reader is a grace-period timeout, not an advance timeout"_test = [&] {
            dom.reset_stats();
            HeldReader reader(dom);
            const uint64_t token = dom.retire_token(new int(1), reclaim_token);

            expect(fatal(static_cast<bool>(!dom.synchronize_until(Deadline::after_ms(5)))));

            const auto s = dom.stats();
            expect(fatal(static_cast<bool>(s.advance_attempts >= 1)));
            expect(fatal(static_cast<bool>(s.advance_timeouts == 0)));        // the advancement *was* ours
            expect(fatal(static_cast<bool>(s.grace_period_timeouts >= 1)));   // but a reader held it open
            expect(fatal(static_cast<bool>(s.retired_backlog >= 1)));         // nothing could be released
            expect(fatal(static_cast<bool>(s.retired_oldest_age_ns > 0)));    // and the backlog has an age
            expect(
                fatal(static_cast<bool>(dom.reclaimed_through(token, skl::abix::rcu::ReclaimClass::BATCHED) == false)));

            reader.release();
            expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));
            expect(fatal(static_cast<bool>(dom.reclaimed_through(token, skl::abix::rcu::ReclaimClass::BATCHED))));
        };

        "47c.contending writers record contention and advance timeouts"_test = [&] {
            dom.reset_stats();
            HeldReader reader(dom);

            // Keep one writer in the grace-period wait for the whole contention
            // window. With the reader held, it owns the advancement until its long
            // deadline, so the short-deadline writers below are guaranteed to time
            // out waiting for the right instead of taking it over after a first
            // writer's 100 ms wait happens to end first. The previous shape made
            // `advance_timeouts` depend on that race.
            ::std::thread holder([&dom] { (void)dom.synchronize_until(Deadline::after_ms(5'000)); });
            for (int spins = 0; spins < 100'000 && dom.stats().advance_attempts == 0; ++spins)
                ::std::this_thread::yield();
            expect(fatal(static_cast<bool>(dom.stats().advance_attempts >= 1)));
            expect(fatal(static_cast<bool>(dom.stats().advance_contentions == 0)));   // the holder got the right first

            // With the advancement held for a whole grace period, every other writer
            // can only retry until its deadline: that is precisely the starvation
            // signal these counters exist to detect.
            constexpr int kWriters = 8;
            ::std::vector<std::thread> writers;
            writers.reserve(kWriters);
            for (int i = 0; i < kWriters; ++i)
                writers.emplace_back([&dom] { (void)dom.synchronize_until(Deadline::after_ms(100)); });
            for (auto &w : writers)
                w.join();

            const auto s = dom.stats();
            expect(fatal(static_cast<bool>(s.advance_contentions >= 1)));
            expect(fatal(static_cast<bool>(s.advance_timeouts >= 1)));
            expect(fatal(static_cast<bool>(s.advance_retries >= 1)));
            expect(fatal(static_cast<bool>(s.advance_max_wait_ns > 0)));
            expect(fatal(static_cast<bool>(s.advance_attempts >= s.advance_contentions)));



            reader.release();
            holder.join();
            expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));
        };

        "47d.reset_stats zeroes the counters and the backlog gauge follows the list"_test = [&] {
            dom.reset_stats();
            auto s = dom.stats();
            expect(fatal(static_cast<bool>(s.advance_attempts == 0)));
            expect(fatal(static_cast<bool>(s.advance_contentions == 0)));
            expect(fatal(static_cast<bool>(s.advance_retries == 0)));
            expect(fatal(static_cast<bool>(s.advance_timeouts == 0)));
            expect(fatal(static_cast<bool>(s.advance_max_wait_ns == 0)));
            expect(fatal(static_cast<bool>(s.grace_period_timeouts == 0)));

            // The gauge counts *published* nodes; a few `retire` calls still sit in the
            // thread-local batch, so push past the publish threshold to make it visible.
            for (int i = 0; i < skl::abix::RCU_BATCH_PUBLISH; ++i)
                dom.retire(new int(1), reclaim_token);

            s = dom.stats();
            expect(fatal(static_cast<bool>(s.retired_backlog >= skl::abix::RCU_BATCH_PUBLISH)));
            expect(fatal(static_cast<bool>(s.retired_oldest_age_ns > 0)));

            // Drain so the singleton is left clean for the other suites.
            expect(fatal(static_cast<bool>(dom.synchronize_until(Deadline::after_ms(2'000)))));
            s = dom.stats();
            expect(fatal(static_cast<bool>(s.retired_backlog == 0)));
        };

        "47e.reader slots are bounded and reused after thread exit"_test = [&] {
            const uint64_t before = dom.stats().registered_threads;
            const uint64_t capacity = skl::abix::rcu::Domain::reader_capacity();
            expect(fatal(static_cast<bool>(before <= capacity)));

            // Repeated thread churn must not grow the reader table: each worker
            // claims a fixed slot on enter and releases it when the TLS owner exits.
            for (int wave = 0; wave < 8; ++wave) {
                constexpr int kThreads = 4;
                ::std::vector<std::thread> workers;
                workers.reserve(kThreads);
                for (int i = 0; i < kThreads; ++i)
                    workers.emplace_back([&dom] {
                        dom.enter();
                        dom.exit();
                    });
                for (auto &w : workers)
                    w.join();
            }

            const uint64_t after = dom.stats().registered_threads;
            expect(fatal(static_cast<bool>(after == before)));
            expect(fatal(static_cast<bool>(after <= capacity)));
        };
    }};