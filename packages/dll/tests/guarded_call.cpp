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
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.dll_tests_guarded_call;

import std.compat;

import skl.abix.dll;
import skl.abix.error;
import skl.abix.rcu;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::dll::CallError;
using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::rcu::Deadline;
using skl::abix::rcu::Domain;
using skl::abix::rcu::LockGuard;

// Guarded leave: Function::call(LockGuard&, ...) and try_call(LockGuard&, ...)
// skip the internal enter/exit but keep the image/entry validation. These cases
// pin the two halves of that contract: the section must stay open across the
// batch, and the guard must be the one that protects this thread's domain.

namespace {

// The guard is a C++ scope object, not an ABI type. The default build keeps it
// one pointer; the opt-in domain API adds the cached operation table.
#ifdef ABIX_PORTABLE_DOMAIN
static_assert(sizeof(LockGuard) == sizeof(void *) * 2, "LockGuard must keep the portable layout");
#else
static_assert(sizeof(LockGuard) == sizeof(void *), "LockGuard must stay a single pointer");
#endif

Function<int(int, int)> load_add(Object &lib) {
    Function<int(int, int)> add(lib, "add");
    expect(fatal(static_cast<bool>(add.valid())));
    return add;
}

}   // namespace

UTest case_1178{"guarded call keeps the section open across a batch", tag{"[dll][guard]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    auto add = load_add(lib);
                    auto &dom = skl::abix::rcu::DomainProxy::process();
                    dom.exit();   // leave any section a previous case may have left this thread in

                    int out = 0;
                    {
                        LockGuard guard(dom);
                        const uint64_t inside = dom.thread_epoch();
                        expect(static_cast<bool>(inside != 0));
                        expect(static_cast<bool>(guard.valid()));
                        expect(static_cast<bool>(&guard.domain() == &dom));

                        expect(static_cast<bool>(*add.call(guard, 2, 3) == 5));
                        expect(static_cast<bool>(add.try_call(guard, out, 4, 5) == CallError::NONE));
                        expect(static_cast<bool>(out == 9));
                        expect(static_cast<bool>(*add.call(guard, -5, 5) == 0));

                        // No guarded call may have cleared or re-published the slot.
                        expect(static_cast<bool>(dom.thread_epoch() == inside));
                    }
                    expect(static_cast<bool>(dom.thread_epoch() == 0));
                }};

UTest case_2025{"ordinary call still enters and exits by itself", tag{"[dll][guard]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    auto add = load_add(lib);
                    auto &dom = skl::abix::rcu::DomainProxy::process();
                    dom.exit();

                    expect(static_cast<bool>(*add.call(2, 3) == 5));
                    expect(static_cast<bool>(dom.thread_epoch() == 0));
                }};

UTest case_2327{"guarded call rejects a guard from another domain", tag{"[dll][guard]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    auto add = load_add(lib);

                    // A guard must name the same native domain as the Object's
                    // Control, not merely be a live LockGuard.
                    abix_runtime *other_runtime = ::abix_runtime_create();
                    expect(fatal(static_cast<bool>(other_runtime != nullptr)));
                    Domain other(other_runtime);
                    int out = 99;
                    {
                        LockGuard guard(other);
                        expect(static_cast<bool>(
                            guard.domain().native_domain() != skl::abix::rcu::DomainProxy::process().native_domain()));
                        const auto result = add.call(guard, 2, 3);
                        expect(static_cast<bool>(!(result.ok())));
                        expect(static_cast<bool>(out == 99));
                        expect(static_cast<bool>(add.try_call(guard, out, 2, 3) != CallError::NONE));
                        expect(static_cast<bool>(out == 99));
                    }
                    ::abix_runtime_destroy(other_runtime);
                }};

UTest case_3013{"guarded call still revalidates after a reload", tag{"[dll][guard][lifetime]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    auto add = load_add(lib);
                    auto view = add.raw();
                    expect(fatal(static_cast<bool>(view.valid())));

                    expect(fatal(static_cast<bool>(lib.reload(dll_path("math_dll").c_str()))));
                    expect(static_cast<bool>(!(view.valid())));

                    LockGuard guard(skl::abix::rcu::DomainProxy::process());
                    expect(static_cast<bool>(*add.call(guard, 2, 3) == 5));
                }};

UTest case_3425{"a guard keeps a retired object alive until it exits", tag{"[dll][guard][reclaim]"}, [] {
                    auto &dom = skl::abix::rcu::DomainProxy::process();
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
                        expect(static_cast<bool>(!(dom.synchronize_until(Deadline::after_ms(2)))));
                        expect(static_cast<bool>(!(reclaimed.load(std::memory_order_acquire))));
                    }

                    // Once the guard is gone the same object is collectable.
                    dom.synchronize_eager();
                    expect(static_cast<bool>(reclaimed.load(std::memory_order_acquire)));
                }};

#ifndef NDEBUG
UTest case_4390{"guarded call rejects a guard owned by another thread", tag{"[dll][guard]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str()))));
                    auto add = load_add(lib);

                    LockGuard guard(skl::abix::rcu::DomainProxy::process());
                    std::atomic<int> failure{0};
                    std::thread other([&] {
                        const auto result = add.call(guard, 2, 3);
                        failure.store(result.ok() ? 0 : 1, std::memory_order_release);
                    });
                    other.join();

                    // Release deliberately skips the thread check (see the API contract); only
                    // the debug ledger can prove which thread constructed this guard.
                    expect(static_cast<bool>(failure.load(std::memory_order_acquire) == 1));
                }};
#endif
