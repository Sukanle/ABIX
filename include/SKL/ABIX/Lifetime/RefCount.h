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
#ifndef SKL_ABIX_LIFETIME_REFCOUNT_H
#define SKL_ABIX_LIFETIME_REFCOUNT_H

#include "SKL/ABIX/Lifetime/Policy.h"
#include "SKL/ABIX/Util/Atomic.h"

namespace skl::abix::lifetime {

// Active-call refcount slot. Every Handle keeps one active-call count; a
// publish/unload tries to take the single-writer gate, and if any call is
// active it returns `busy` immediately instead of waiting. This is the policy
// for a host that would rather fail a reload than block behind a long call.
//
// It is reload-safe only while no call is active: once publish/unload succeeds,
// the old object is reclaimed before the operation returns. A writer that gets
// `busy` has changed nothing.
template<typename T>
class RefCountSlot {
public:
    explicit RefCountSlot(ReclaimFn reclaim) noexcept
        : _reclaim(reclaim) {}
    RefCountSlot(const RefCountSlot &) = delete;
    RefCountSlot &operator=(const RefCountSlot &) = delete;

    ~RefCountSlot() {
        // The owner must not destroy the slot while a Handle is alive.
        T *previous = util::exchange_acq_rel(&_current, static_cast<T *>(nullptr));
        if (previous != nullptr) _reclaim(previous);
    }

    class Handle {
    public:
        Handle() noexcept = default;
        Handle(Handle &&other) noexcept
            : _owner(other._owner)
            , _object(other._object)
            , _outcome(other._outcome) {
            other._owner = nullptr;
            other._object = nullptr;
        }
        Handle &operator=(Handle &&other) noexcept {
            if (this != &other) {
                release();
                _owner = other._owner;
                _object = other._object;
                _outcome = other._outcome;
                other._owner = nullptr;
                other._object = nullptr;
            }
            return *this;
        }
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        ~Handle() { release(); }

        T *get() const noexcept { return _object; }
        T *operator->() const noexcept { return get(); }
        T &operator*() const noexcept { return *get(); }
        explicit operator bool() const noexcept { return get() != nullptr; }
        Outcome outcome() const noexcept { return _outcome; }

        void reset() noexcept { release(); }

    private:
        friend class RefCountSlot;
        Handle(RefCountSlot *owner, T *object) noexcept
            : _owner(owner)
            , _object(object)
            , _outcome(Outcome::ok) {}
        static Handle failure(Outcome outcome) noexcept {
            Handle handle;
            handle._outcome = outcome;
            return handle;
        }
        void release() noexcept {
            if (_owner == nullptr) return;
            RefCountSlot *owner = _owner;
            _owner = nullptr;
            _object = nullptr;
            util::dec_seq_cst(&owner->_active);
        }

        RefCountSlot *_owner = nullptr;
        T *_object = nullptr;
        Outcome _outcome = Outcome::not_loaded;
    };

    Handle acquire() noexcept {
        util::inc_seq_cst(&_active);
        if (util::load_seq_cst(&_retiring) != 0U) {
            util::dec_seq_cst(&_active);
            return Handle::failure(Outcome::busy);
        }
        T *object = util::load_acquire(&_current);
        if (object == nullptr) {
            util::dec_seq_cst(&_active);
            return Handle::failure(Outcome::not_loaded);
        }
        return Handle(this, object);
    }

    Outcome publish(T *next) noexcept {
        if (util::exchange_seq_cst(&_retiring, 1U) != 0U) return Outcome::busy;
        if (util::load_seq_cst(&_active) != 0U) {
            util::store_seq_cst(&_retiring, 0U);
            return Outcome::busy;
        }
        T *previous = util::exchange_acq_rel(&_current, next);
        util::store_seq_cst(&_retiring, 0U);
        if (previous != nullptr && previous != next) _reclaim(previous);
        return Outcome::ok;
    }

    Outcome unload() noexcept {
        if (!is_loaded()) return Outcome::not_loaded;
        return publish(nullptr);
    }

    bool is_loaded() const noexcept { return util::load_acquire(&_current) != nullptr; }
    uint32_t active_calls() const noexcept { return util::load_acquire(&_active); }

private:
    friend class Handle;
    T *_current = nullptr;
    uint32_t _active = 0;
    uint32_t _retiring = 0;
    ReclaimFn _reclaim = nullptr;
};

}   // namespace skl::abix::lifetime

#endif   // SKL_ABIX_LIFETIME_REFCOUNT_H
