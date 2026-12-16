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

export module skl.abix.lifetime:none;
import std.compat;
import :policy;
import skl.abix.utils;

export namespace skl::abix::lifetime {

// Caller-managed lifetime, the boost::dll-equivalent mode.
//
// There is deliberately no protection: `acquire` returns the current pointer
// without registering a reader, and `publish` / `unload` reclaim the old
// object immediately. A handle is therefore valid only while no writer runs.
// The class is named `UnsafeSlot` so misuse is visible at the call site.
template<typename T>
class UnsafeSlot {
public:
    explicit UnsafeSlot(ReclaimFn reclaim) noexcept
        : _reclaim(reclaim) {}
    UnsafeSlot(const UnsafeSlot &) = delete;
    UnsafeSlot &operator=(const UnsafeSlot &) = delete;

    ~UnsafeSlot() {
        T *previous = utils::exchange_acq_rel(&_current, static_cast<T *>(nullptr));
        if (previous != nullptr) _reclaim(previous);
    }

    class Handle {
    public:
        Handle() noexcept = default;
        Handle(Handle &&other) noexcept
            : _object(other._object)
            , _outcome(other._outcome) {
            other._object = nullptr;
        }
        Handle &operator=(Handle &&other) noexcept {
            if (this != &other) {
                _object = other._object;
                _outcome = other._outcome;
                other._object = nullptr;
            }
            return *this;
        }
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        ~Handle() = default;

        T *get() const noexcept { return _object; }
        T *operator->() const noexcept { return get(); }
        T &operator*() const noexcept { return *get(); }
        explicit operator bool() const noexcept { return get() != nullptr; }
        Outcome outcome() const noexcept { return _outcome; }
        void reset() noexcept {
            _object = nullptr;
            _outcome = Outcome::NOT_LOADED;
        }

    private:
        friend class UnsafeSlot;
        Handle(T *object, Outcome outcome) noexcept
            : _object(object)
            , _outcome(outcome) {}

        T *_object = nullptr;
        Outcome _outcome = Outcome::NOT_LOADED;
    };

    Handle acquire() const noexcept {
        T *object = utils::load_acquire(&_current);
        return Handle(object, object != nullptr ? Outcome::OK : Outcome::NOT_LOADED);
    }

    Outcome publish(T *next) noexcept {
        T *previous = utils::exchange_acq_rel(&_current, next);
        if (previous != nullptr && previous != next) _reclaim(previous);
        return Outcome::OK;
    }

    Outcome unload() noexcept {
        if (!is_loaded()) return Outcome::NOT_LOADED;
        return publish(nullptr);
    }

    bool is_loaded() const noexcept { return utils::load_acquire(&_current) != nullptr; }

private:
    T *_current = nullptr;
    ReclaimFn _reclaim = nullptr;
};

}   // namespace skl::abix::lifetime
