/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Guarded leave: Function::call(LockGuard&, ...) and try_call(LockGuard&, ...)
// skip the internal enter/exit but keep the image/entry validation. These cases
// pin the two halves of that contract: the section must stay open across the
// batch, and the guard must be the one that protects this thread's domain.

#include "test_common.hpp"

#include <atomic>
#include <memory>
#include <thread>

namespace {

using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::rcu::Deadline;
using skl::abix::rcu::Domain;
using skl::abix::rcu::LockGuard;

// The guard is a C++ scope object, not an ABI type. The default build keeps it
// one pointer; the opt-in domain API adds the cached operation table.
#ifdef ABIX_PORTABLE_DOMAIN
static_assert(sizeof(LockGuard) == sizeof(void *) * 2, "LockGuard must keep the portable layout");
#else
static_assert(sizeof(LockGuard) == sizeof(void *), "LockGuard must stay a single pointer");
#endif

Function<int(int, int)> load_add(Object &lib) {
    Function<int(int, int)> add(lib, "add");
    REQUIRE(add.valid());
    return add;
}

}   // namespace

TEST_CASE("guarded call keeps the section open across a batch", "[dll][guard]") {
    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    auto add = load_add(lib);
    auto &dom = Domain::instance();
    dom.exit();   // leave any section a previous case may have left this thread in

    int out = 0;
    {
        LockGuard guard(dom);
        const uint64_t inside = dom.thread_epoch();
        CHECK(inside != 0);
        CHECK(guard.valid());
        CHECK(&guard.domain() == &dom);

        CHECK(*add.call(guard, 2, 3) == 5);
        CHECK(add.try_call(guard, out, 4, 5) == CallError::none);
        CHECK(out == 9);
        CHECK(*add.call(guard, -5, 5) == 0);

        // No guarded call may have cleared or re-published the slot.
        CHECK(dom.thread_epoch() == inside);
    }
    CHECK(dom.thread_epoch() == 0);
}

TEST_CASE("ordinary call still enters and exits by itself", "[dll][guard]") {
    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    auto add = load_add(lib);
    auto &dom = Domain::instance();
    dom.exit();

    CHECK(*add.call(2, 3) == 5);
    CHECK(dom.thread_epoch() == 0);
}

TEST_CASE("guarded call rejects a guard from another domain", "[dll][guard]") {
    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    auto add = load_add(lib);

    // Domain::instance() is the only supported domain, but the check must not
    // trust a guard just because it is a live LockGuard.
    auto other = std::make_unique<Domain>();
    int out = 99;
    {
        LockGuard guard(*other);
        CHECK(&guard.domain() != &Domain::instance());
        const auto result = add.call(guard, 2, 3);
        CHECK_FALSE(result.ok());
        CHECK(out == 99);
        CHECK(add.try_call(guard, out, 2, 3) != CallError::none);
        CHECK(out == 99);
    }
}

TEST_CASE("guarded call still revalidates after a reload", "[dll][guard][lifetime]") {
    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    auto add = load_add(lib);
    auto view = add.raw();
    REQUIRE(view.valid());

    REQUIRE(lib.reload(dll_path("math_dll").c_str()));
    CHECK_FALSE(view.valid());

    LockGuard guard(Domain::instance());
    CHECK(*add.call(guard, 2, 3) == 5);
}

TEST_CASE("a guard keeps a retired object alive until it exits", "[dll][guard][reclaim]") {
    auto &dom = Domain::instance();
    std::atomic<bool> reclaimed{false};

    struct Retired {
        std::atomic<bool> *flag;
    };
    auto *object = new Retired{&reclaimed};
    dom.retire_eager(object, [](void *p) noexcept {
        auto *retired = static_cast<Retired *>(p);
        retired->flag->store(true, std::memory_order_release);
        delete retired;
    });

    {
        LockGuard guard(dom);
        // This thread is inside the section, so its own grace period cannot be
        // proven. The call must time out and must not reclaim the object.
        CHECK_FALSE(dom.synchronize_until(Deadline::after_ms(2)));
        CHECK_FALSE(reclaimed.load(std::memory_order_acquire));
    }

    // Once the guard is gone the same object is collectable.
    dom.synchronize_eager();
    CHECK(reclaimed.load(std::memory_order_acquire));
}

#ifndef NDEBUG
TEST_CASE("guarded call rejects a guard owned by another thread", "[dll][guard]") {
    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    auto add = load_add(lib);

    LockGuard guard(Domain::instance());
    std::atomic<int> failure{0};
    std::thread other([&] {
        const auto result = add.call(guard, 2, 3);
        failure.store(result.ok() ? 0 : 1, std::memory_order_release);
    });
    other.join();

    // Release deliberately skips the thread check (see the API contract); only
    // the debug ledger can prove which thread constructed this guard.
    CHECK(failure.load(std::memory_order_acquire) == 1);
}
#endif
