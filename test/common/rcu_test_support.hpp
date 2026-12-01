/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#ifndef SKL_ABIX_TEST_RCU_SUPPORT_HPP
#define SKL_ABIX_TEST_RCU_SUPPORT_HPP

#include <atomic>
#include <thread>

#include "SKL/ABIX/RCU/Domain.h"

namespace abix_test {

// A reader that stays inside the read side until released, so a grace period can
// be made impossible to prove on demand. Shared by the reclaim and stats suites.
class HeldReader {
public:
    explicit HeldReader(skl::abix::rcu::Domain &dom)
        : _dom(dom) {
        _thread = std::thread([this] {
            _dom.enter();
            _inside.store(true, std::memory_order_release);
            while (!_release.load(std::memory_order_acquire))
                std::this_thread::yield();
            _dom.exit();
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
    skl::abix::rcu::Domain &_dom;
    std::thread _thread;
    std::atomic<bool> _inside{false};
    std::atomic<bool> _release{false};
};

}   // namespace abix_test

#endif   // SKL_ABIX_TEST_RCU_SUPPORT_HPP
