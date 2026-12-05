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
#ifndef SKL_ABIX_LIFETIME_RCU_H
#define SKL_ABIX_LIFETIME_RCU_H

#include "SKL/ABIX/Lifetime/Policy.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Util/Atomic.h"

namespace skl::abix::lifetime {

// RCU-backed slot. `publish` / `unload` swap the current pointer, retire the old
// one to the process-wide domain and synchronize before returning, so the old
// object is definitely reclaimed when the update completes. This is the safe,
// simple form; `dll::Object` keeps its finer-grained swap/retire split.
//
// `RcuSlot` includes RCU/Domain.h, so a consumer that instantiates it must link
// `abix-runtime-rcu` (through `ABIX::runtime`). The other lifetime headers don't.
//
// Single writer: publish/unload must not run concurrently with each other.
// Do not publish or unload from a thread that currently holds a Handle: the
// grace-period wait includes that reader and would deadlock.
template<typename T>
class RcuSlot {
public:
    explicit RcuSlot(ReclaimFn reclaim) noexcept
        : _reclaim(reclaim) {}
    RcuSlot(const RcuSlot &) = delete;
    RcuSlot &operator=(const RcuSlot &) = delete;

    ~RcuSlot() { (void)publish(nullptr); }

    class Handle {
    public:
        Handle() noexcept = default;
        Handle(Handle &&other) noexcept
            : _object(other._object)
            , _active(other._active)
            , _outcome(other._outcome) {
            other._object = nullptr;
            other._active = false;
        }
        Handle &operator=(Handle &&other) noexcept {
            if (this != &other) {
                release();
                _object = other._object;
                _active = other._active;
                _outcome = other._outcome;
                other._object = nullptr;
                other._active = false;
            }
            return *this;
        }
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        ~Handle() { release(); }

        T *get() const noexcept { return _active ? _object : nullptr; }
        T *operator->() const noexcept { return get(); }
        T &operator*() const noexcept { return *get(); }
        explicit operator bool() const noexcept { return get() != nullptr; }
        Outcome outcome() const noexcept { return _outcome; }

        void reset() noexcept { release(); }

    private:
        friend class RcuSlot;
        static Handle failure(Outcome outcome) noexcept {
            Handle handle;
            handle._outcome = outcome;
            return handle;
        }
        static Handle success(T *object) noexcept {
            Handle handle;
            handle._object = object;
            handle._active = true;
            handle._outcome = Outcome::ok;
            return handle;
        }
        void release() noexcept {
            if (!_active) return;
            _object = nullptr;
            _active = false;
            rcu::Domain::instance().exit();
        }

        T *_object = nullptr;
        bool _active = false;
        Outcome _outcome = Outcome::not_loaded;
    };

    Handle acquire() noexcept {
        if (!rcu::Domain::shared_layout_ok()) return Handle::failure(Outcome::unavailable);
        rcu::Domain &domain = rcu::Domain::instance();
        if (!domain.enter()) return Handle::failure(Outcome::unavailable);
        T *object = util::load_acquire(&_current);
        if (object == nullptr) {
            domain.exit();
            return Handle::failure(Outcome::not_loaded);
        }
        return Handle::success(object);
    }

    Outcome publish(T *next) noexcept {
        T *previous = util::exchange_acq_rel(&_current, next);
        if (previous == nullptr || previous == next) return Outcome::ok;
        rcu::Domain &domain = rcu::Domain::instance();
        domain.retire(previous, _reclaim);
        // `synchronize()` is batched and may return before the grace period. A
        // slot update promises that the old object is reclaimed on return, so
        // ask for one real, unbounded grace period and collect both classes.
        (void)domain.synchronize_until(rcu::Deadline::never());
        return Outcome::ok;
    }

    Outcome unload() noexcept {
        if (util::load_acquire(&_current) == nullptr) return Outcome::not_loaded;
        return publish(nullptr);
    }

    bool is_loaded() const noexcept { return util::load_acquire(&_current) != nullptr; }
    T *unsafe_current() const noexcept { return util::load_acquire(&_current); }

private:
    T *_current = nullptr;
    ReclaimFn _reclaim = nullptr;
};

}   // namespace skl::abix::lifetime

#endif   // SKL_ABIX_LIFETIME_RCU_H
