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
#ifndef SKL_ABIX_INTERFACE_LEASE_H
#define SKL_ABIX_INTERFACE_LEASE_H

#include <stdint.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <new>
#include <thread>

#include "SKL/ABIX/Interface/Module.h"
#include "SKL/ABIX/Util/Mem.h"

namespace skl::abix::poly {

// A module's lifecycle is a small state machine with a lease count:
//
//   loading ──activate──▶ active ──begin_unload──▶ draining ──idle──▶ unloaded
//
// A lease is held for the duration of an active call or a live object handle.
// `begin_unload` refuses new leases; the module may only actually unload once
// every lease is released. This is what makes a cached method binding safe:
// the binding stays valid exactly as long as the caller holds a lease.
//
// The count is deliberately simple (a refcount plus two states) rather than a
// lock-free registry: correctness first, and the transitions are the contract
// M3.6 (owner handles) reuses for long-lived objects.

enum class ModuleState : uint32_t {
    loading = 0,
    active,
    draining,
    unloaded,
};

constexpr const char *to_string(ModuleState state) noexcept {
    switch (state) {
        case ModuleState::loading:  return "loading";
        case ModuleState::active:   return "active";
        case ModuleState::draining: return "draining";
        case ModuleState::unloaded: return "unloaded";
    }
    return "unknown";
}

namespace detail {

// Runtime-owned synchronization for a module control. The public control keeps
// only a pointer, so std::mutex / std::condition_variable do not become part of
// the caller-visible struct and cannot be laid out differently by two CRTs.
struct ModuleWaitState {
    std::mutex mutex;
    std::condition_variable idle;
    std::atomic<uint32_t> state{static_cast<uint32_t>(ModuleState::loading)};
    std::atomic<uint32_t> leases{0};
    // Pin lifecycle, protected by `mutex`:
    //   0 idle, 1 pinned, 2 pin failed, 3 pinning, 4 unpinning.
    // The loader hook itself (dlopen/dlclose or LoadLibrary/FreeLibrary) runs
    // outside the mutex so a module initializer/destructor can call back into
    // the runtime without deadlocking. A callback that tries to acquire a lease
    // during 3/4 fails closed instead of waiting on itself.
    uint32_t pin_status = 0;
};

}   // namespace detail

// Caller-owned lifecycle control for one loaded module instance. The loader
// (or the test harness) owns it and hands its address to the registry. Keeping
// it out of the registry lets the loader tie it to the platform module handle so
// a lease can hold an OS-level reference (see `pin`/`unpin` below).
struct ModuleControl {
    ModuleInstanceId id = invalid_module_instance;
    const char *name = nullptr;

    // Loader-owned: the platform handle (HMODULE / dlopen handle) and, on POSIX,
    // the load path (a dlopen handle alone cannot re-open an object, so the path
    // is needed to take a second OS reference). `pin_state` is scratch the
    // platform keeps between pin and unpin. The hooks run on the 0<->1 lease
    // transitions and may be null (the lease is then logical only).
    void *module_handle = nullptr;
    const char *module_path = nullptr;
    void *pin_state = nullptr;
    bool (*pin)(ModuleControl &control) = nullptr;
    void (*unpin)(ModuleControl &control) = nullptr;

    ModuleControl() noexcept
        : _wait(::skl::abix::mem::create<detail::ModuleWaitState>()) {}
    ~ModuleControl() { ::skl::abix::mem::destroy(_wait); }
    ModuleControl(const ModuleControl &) = delete;
    ModuleControl &operator=(const ModuleControl &) = delete;
    ModuleControl(ModuleControl &&) = delete;
    ModuleControl &operator=(ModuleControl &&) = delete;

    // Internal runtime synchronization; not part of the caller-facing fields.
    detail::ModuleWaitState *wait_state() const noexcept { return _wait; }

private:
    detail::ModuleWaitState *_wait = nullptr;
};

// Instance ids are allocated by the loader (Runtime/ModuleId.h). The contract
// layer carries the id but does not depend on the runtime library.
inline ModuleState module_state(const ModuleControl &control) noexcept {
    const auto *wait = control.wait_state();
    return wait == nullptr ? ModuleState::unloaded
                           : static_cast<ModuleState>(wait->state.load(std::memory_order_acquire));
}

inline uint32_t module_lease_count(const ModuleControl &control) noexcept {
    const auto *wait = control.wait_state();
    return wait == nullptr ? 0U : wait->leases.load(std::memory_order_acquire);
}

inline bool activate_module(ModuleControl &control) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    uint32_t expected = static_cast<uint32_t>(ModuleState::loading);
    return wait->state.compare_exchange_strong(
        expected, static_cast<uint32_t>(ModuleState::active), std::memory_order_acq_rel);
}

// Acquire a lease only while the module is active. The 0->1 transition takes
// the OS-level reference (`pin`) outside the control mutex; a pin failure rolls
// the transition back and fails the acquire. A concurrent acquirer or a module
// initializer that re-enters the runtime during pin/unpin fails closed rather
// than waiting on the same thread. Once `pin_status == failed`, every new lease
// fails closed.
inline bool try_acquire_lease(ModuleControl &control) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    if (wait->state.load(std::memory_order_acquire) != static_cast<uint32_t>(ModuleState::active)) return false;

    std::unique_lock<std::mutex> lock(wait->mutex);
    if (wait->state.load(std::memory_order_acquire) != static_cast<uint32_t>(ModuleState::active)) return false;
    if (wait->pin_status == 2) return false;
    // A pin/unpin hook is running. Waiting here would deadlock when the hook is
    // a module initializer/destructor on this thread, so re-entrant or racing
    // acquires fail closed; the caller can retry after the transition settles.
    if (wait->pin_status == 3 || wait->pin_status == 4) return false;

    const uint32_t current = wait->leases.load(std::memory_order_relaxed);
    if (current != 0 || control.pin == nullptr) {
        wait->leases.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    // 0 -> 1: reserve the transition, run the loader hook outside the lock, then
    // commit the lease only when the OS reference was taken.
    wait->pin_status = 3;
    lock.unlock();
    const bool pinned = control.pin(control);
    lock.lock();
    if (!pinned) {
        wait->pin_status = 2;
        return false;
    }
    // `begin_unload` may have moved the module to draining while the loader
    // hook ran. Do not admit a lease into a draining module; release the OS
    // reference we just took and report failure.
    if (wait->state.load(std::memory_order_acquire) != static_cast<uint32_t>(ModuleState::active)) {
        wait->pin_status = 4;
        lock.unlock();
        if (control.unpin != nullptr) control.unpin(control);
        lock.lock();
        wait->pin_status = 0;
        return false;
    }
    wait->pin_status = 1;
    wait->leases.store(1, std::memory_order_relaxed);
    return true;
}

// Release one lease. Returns false on an underflow (a duplicate release); the
// count is left unchanged in that case instead of wrapping to UINT32_MAX. The
// last release drops the OS-level reference outside the mutex and wakes an
// `wait_for_idle` waiter.
inline bool release_lease(ModuleControl &control) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    std::unique_lock<std::mutex> lock(wait->mutex);
    const uint32_t current = wait->leases.load(std::memory_order_relaxed);
    if (current == 0) return false;
    const uint32_t after = current - 1;
    if (after != 0) {
        wait->leases.store(after, std::memory_order_relaxed);
        return true;
    }

    wait->leases.store(0, std::memory_order_relaxed);
    if (wait->pin_status != 1 || control.unpin == nullptr) {
        wait->pin_status = 0;
        lock.unlock();
        wait->idle.notify_all();
        return true;
    }

    // 1 -> 0: mark the transition, drop the OS reference outside the lock, then
    // return to idle. A new acquire during 4 fails closed instead of racing the
    // unpin hook.
    wait->pin_status = 4;
    lock.unlock();
    control.unpin(control);
    lock.lock();
    wait->pin_status = 0;
    lock.unlock();
    wait->idle.notify_all();
    return true;
}

// Stop admitting new leases. Returns true when the module is draining (or was
// already unloaded); false when it was never activated.
inline bool begin_unload(ModuleControl &control) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    std::lock_guard<std::mutex> lock(wait->mutex);
    uint32_t state = wait->state.load(std::memory_order_acquire);
    for (;;) {
        if (state == static_cast<uint32_t>(ModuleState::draining)
            || state == static_cast<uint32_t>(ModuleState::unloaded))
            return true;
        if (state != static_cast<uint32_t>(ModuleState::active)) return false;
        if (wait->state.compare_exchange_weak(
                state, static_cast<uint32_t>(ModuleState::draining), std::memory_order_acq_rel))
            return true;
    }
}

// Wait until every lease is released, using the control's condition variable so
// an idle caller does not burn CPU. Bounded so a leaked lease cannot hang a
// caller forever; the caller decides what to do with a false result.
inline bool wait_for_idle(ModuleControl &control, std::chrono::milliseconds timeout) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    std::unique_lock<std::mutex> lock(wait->mutex);
    return wait->idle.wait_for(
        lock, timeout, [wait] { return wait->leases.load(std::memory_order_relaxed) == 0 && wait->pin_status != 4; });
}

// Default wait budget. A caller that needs a different bound passes a duration;
// a busy unload reports `busy` and can be retried by the loader.
inline bool wait_for_idle(ModuleControl &control) noexcept {
    return wait_for_idle(control, std::chrono::milliseconds(100));
}

// Bounded fallback for hosts without the C++ condition variable: a yield loop
// with an explicit spin limit. Do not use it as the primary wait path.
inline bool wait_for_idle(ModuleControl &control, uint32_t max_spins) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return false;
    for (uint32_t spin = 0; spin < max_spins; ++spin) {
        if (wait->leases.load(std::memory_order_acquire) == 0) return true;
        std::this_thread::yield();
    }
    return wait->leases.load(std::memory_order_acquire) == 0;
}

inline void mark_unloaded(ModuleControl &control) noexcept {
    auto *wait = control.wait_state();
    if (wait == nullptr) return;
    std::lock_guard<std::mutex> lock(wait->mutex);
    wait->state.store(static_cast<uint32_t>(ModuleState::unloaded), std::memory_order_release);
}

// RAII lease. Movable, non-copyable; releasing an unheld lease is a no-op.
class ModuleLease {
public:
    ModuleLease() noexcept = default;
    explicit ModuleLease(ModuleControl &control) noexcept
        : _control(&control) {}
    ModuleLease(const ModuleLease &) = delete;
    ModuleLease &operator=(const ModuleLease &) = delete;
    ModuleLease(ModuleLease &&other) noexcept
        : _control(other._control) {
        other._control = nullptr;
    }
    ModuleLease &operator=(ModuleLease &&other) noexcept {
        if (this != &other) {
            release();
            _control = other._control;
            other._control = nullptr;
        }
        return *this;
    }
    ~ModuleLease() { release(); }

    bool valid() const noexcept { return _control != nullptr; }
    void release() noexcept {
        if (_control != nullptr) {
            release_lease(*_control);
            _control = nullptr;
        }
    }

private:
    ModuleControl *_control = nullptr;
};

// Acquire a lease, returning an invalid handle (never a partial one) when the
// module is not active.
inline ModuleLease acquire_lease(ModuleControl &control) noexcept {
    if (!try_acquire_lease(control)) return ModuleLease();
    return ModuleLease(control);
}

}   // namespace skl::abix::poly

#endif   // SKL_ABIX_INTERFACE_LEASE_H
