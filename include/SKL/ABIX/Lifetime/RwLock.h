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
#ifndef SKL_ABIX_LIFETIME_RWLOCK_H
#define SKL_ABIX_LIFETIME_RWLOCK_H

#include <utility>

#include "SKL/ABIX/Lifetime/Policy.h"
#include "SKL/ABIX/Util/Sync.h"

namespace skl::abix::lifetime {

// Shared/exclusive-lock slot. Readers hold the shared mode for the lifetime of
// their Handle, so they do not serialize behind each other. A publish/unload
// takes the exclusive mode and therefore waits until every current reader has
// left; it then swaps the pointer and reclaims the old object outside the lock.
//
// This is the "no RCU, still safe" policy. The cost is that a writer blocks
// instead of deferring reclamation.
template<typename T>
class RwLockSlot {
public:
    explicit RwLockSlot(ReclaimFn reclaim) noexcept
        : _reclaim(reclaim) {}
    RwLockSlot(const RwLockSlot &) = delete;
    RwLockSlot &operator=(const RwLockSlot &) = delete;

    ~RwLockSlot() {
        T *previous = nullptr;
        {
            util::ExclusiveLockGuard guard(_mutex);
            previous = _current;
            _current = nullptr;
        }
        if (previous != nullptr) _reclaim(previous);
    }

    class Handle {
    public:
        Handle() noexcept = default;
        Handle(Handle &&other) noexcept
            : _guard(static_cast<util::SharedLockGuard &&>(other._guard))
            , _object(other._object)
            , _outcome(other._outcome) {
            other._object = nullptr;
        }
        Handle &operator=(Handle &&other) noexcept {
            if (this != &other) {
                reset();
                _guard = static_cast<util::SharedLockGuard &&>(other._guard);
                _object = other._object;
                _outcome = other._outcome;
                other._object = nullptr;
            }
            return *this;
        }
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        ~Handle() = default;

        T *get() const noexcept { return _guard.valid() ? _object : nullptr; }
        T *operator->() const noexcept { return get(); }
        T &operator*() const noexcept { return *get(); }
        explicit operator bool() const noexcept { return get() != nullptr; }
        Outcome outcome() const noexcept { return _outcome; }

        void reset() noexcept {
            _guard.reset();
            _object = nullptr;
        }

    private:
        friend class RwLockSlot;
        Handle(util::SharedLockGuard &&guard, T *object) noexcept
            : _guard(static_cast<util::SharedLockGuard &&>(guard))
            , _object(object)
            , _outcome(Outcome::ok) {}
        static Handle failure(Outcome outcome) noexcept {
            Handle handle;
            handle._outcome = outcome;
            return handle;
        }

        util::SharedLockGuard _guard;
        T *_object = nullptr;
        Outcome _outcome = Outcome::not_loaded;
    };

    Handle acquire() noexcept {
        util::SharedLockGuard guard(_mutex);
        T *object = _current;
        if (object == nullptr) return Handle::failure(Outcome::not_loaded);
        return Handle(static_cast<util::SharedLockGuard &&>(guard), object);
    }

    Outcome publish(T *next) noexcept {
        T *previous = nullptr;
        {
            util::ExclusiveLockGuard guard(_mutex);
            previous = _current;
            _current = next;
        }
        if (previous != nullptr && previous != next) _reclaim(previous);
        return Outcome::ok;
    }

    Outcome unload() noexcept {
        if (!is_loaded()) return Outcome::not_loaded;
        return publish(nullptr);
    }

    bool is_loaded() noexcept {
        util::SharedLockGuard guard(_mutex);
        return _current != nullptr;
    }

private:
    util::SharedMutex _mutex;
    T *_current = nullptr;
    ReclaimFn _reclaim = nullptr;
};

}   // namespace skl::abix::lifetime

#endif   // SKL_ABIX_LIFETIME_RWLOCK_H
