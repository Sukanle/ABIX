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
#ifndef SKL_ABIX_UTIL_SYNC_H
#define SKL_ABIX_UTIL_SYNC_H

#include <stdint.h>

#include "SKL/ABIX/Util/Config.h"

// Synchronization is a runtime-profile choice, not an ABI type:
//
//   default  - std::mutex / std::condition_variable
//   C        - pthreads on POSIX, SRW locks on Windows (SKL_ABIX_PROFILE_C)
//
// ModuleControl deliberately stores only a pointer to ModuleWaitState, so this
// choice never changes the caller-visible struct layout.

#if defined(SKL_ABIX_PROFILE_C)
#  if defined(SKL_ABIX_WINDOWS)
#    include <windows.h>
#  else
#    include <errno.h>
#    include <pthread.h>
#    include <sched.h>
#    include <time.h>
#  endif
#else
#  include <chrono>
#  include <condition_variable>
#  include <mutex>
#  include <shared_mutex>
#  include <thread>
#endif

namespace skl::abix::util {

#if defined(SKL_ABIX_PROFILE_C)

class Mutex {
public:
    Mutex() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        InitializeSRWLock(&_native);
#  else
        pthread_mutex_init(&_native, nullptr);
#  endif
    }
    ~Mutex() {
#  if !defined(SKL_ABIX_WINDOWS)
        pthread_mutex_destroy(&_native);
#  endif
    }

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;

    void lock() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        AcquireSRWLockExclusive(&_native);
#  else
        pthread_mutex_lock(&_native);
#  endif
    }
    void unlock() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        ReleaseSRWLockExclusive(&_native);
#  else
        pthread_mutex_unlock(&_native);
#  endif
    }

#  if defined(SKL_ABIX_WINDOWS)
    SRWLOCK *native() noexcept { return &_native; }
#  else
    pthread_mutex_t *native() noexcept { return &_native; }
#  endif

private:
#  if defined(SKL_ABIX_WINDOWS)
    SRWLOCK _native = SRWLOCK_INIT;
#  else
    pthread_mutex_t _native;
#  endif
};

// Reader/writer lock used by the rwlock lifetime policy. Windows SRWLOCK and
// POSIX pthread_rwlock both have a first-class shared mode, so readers do not
// serialize behind each other; a writer waits for all current readers.
class SharedMutex {
public:
#  if defined(SKL_ABIX_WINDOWS)
    SharedMutex() noexcept = default;
#  else
    SharedMutex() noexcept { pthread_rwlock_init(&_native, nullptr); }
    ~SharedMutex() { pthread_rwlock_destroy(&_native); }
#  endif

    SharedMutex(const SharedMutex &) = delete;
    SharedMutex &operator=(const SharedMutex &) = delete;

    void lock_shared() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        AcquireSRWLockShared(&_native);
#  else
        pthread_rwlock_rdlock(&_native);
#  endif
    }
    void unlock_shared() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        ReleaseSRWLockShared(&_native);
#  else
        pthread_rwlock_unlock(&_native);
#  endif
    }
    void lock() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        AcquireSRWLockExclusive(&_native);
#  else
        pthread_rwlock_wrlock(&_native);
#  endif
    }
    void unlock() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        ReleaseSRWLockExclusive(&_native);
#  else
        pthread_rwlock_unlock(&_native);
#  endif
    }

private:
#  if defined(SKL_ABIX_WINDOWS)
    SRWLOCK _native = SRWLOCK_INIT;
#  else
    pthread_rwlock_t _native;
#  endif
};

class ConditionVariable {
public:
    ConditionVariable() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        InitializeConditionVariable(&_native);
#  else
        pthread_cond_init(&_native, nullptr);
#  endif
    }
    ~ConditionVariable() {
#  if !defined(SKL_ABIX_WINDOWS)
        pthread_cond_destroy(&_native);
#  endif
    }

    ConditionVariable(const ConditionVariable &) = delete;
    ConditionVariable &operator=(const ConditionVariable &) = delete;

    void notify_all() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
        WakeAllConditionVariable(&_native);
#  else
        pthread_cond_broadcast(&_native);
#  endif
    }

    template<typename Predicate>
    bool wait_for(class UniqueLock &lock, uint32_t milliseconds, Predicate predicate) noexcept;

private:
#  if defined(SKL_ABIX_WINDOWS)
    CONDITION_VARIABLE _native = CONDITION_VARIABLE_INIT;
#  else
    pthread_cond_t _native;
#  endif
};

class UniqueLock {
public:
    explicit UniqueLock(Mutex &mutex) noexcept
        : _mutex(&mutex) {
        _mutex->lock();
    }
    ~UniqueLock() { unlock(); }

    UniqueLock(const UniqueLock &) = delete;
    UniqueLock &operator=(const UniqueLock &) = delete;

    void lock() noexcept {
        if (_locked) return;
        _mutex->lock();
        _locked = true;
    }
    void unlock() noexcept {
        if (!_locked) return;
        _mutex->unlock();
        _locked = false;
    }

#  if defined(SKL_ABIX_WINDOWS)
    SRWLOCK *native() noexcept { return _mutex->native(); }
#  else
    pthread_mutex_t *native() noexcept { return _mutex->native(); }
#  endif

private:
    Mutex *_mutex;
    bool _locked = true;
};

template<typename Predicate>
bool ConditionVariable::wait_for(UniqueLock &lock, uint32_t milliseconds, Predicate predicate) noexcept {
    if (predicate()) return true;
#  if defined(SKL_ABIX_WINDOWS)
    const DWORD timeout = milliseconds == UINT32_MAX ? INFINITE : static_cast<DWORD>(milliseconds);
    while (!predicate()) {
        if (!SleepConditionVariableSRW(&_native, lock.native(), timeout, 0)) return predicate();
    }
    return true;
#  else
    timespec deadline{};
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += static_cast<time_t>(milliseconds / 1'000U);
    deadline.tv_nsec += static_cast<long>(milliseconds % 1'000U) * 1'000'000L;
    if (deadline.tv_nsec >= 1'000'000'000L) {
        deadline.tv_sec += 1;
        deadline.tv_nsec -= 1'000'000'000L;
    }
    while (!predicate()) {
        const int rc = pthread_cond_timedwait(&_native, lock.native(), &deadline);
        if (rc == ETIMEDOUT) return predicate();
        if (rc != 0) return predicate();
    }
    return true;
#  endif
}

class LockGuard {
public:
    explicit LockGuard(Mutex &mutex) noexcept
        : _mutex(mutex) {
        _mutex.lock();
    }
    ~LockGuard() { _mutex.unlock(); }

    LockGuard(const LockGuard &) = delete;
    LockGuard &operator=(const LockGuard &) = delete;

private:
    Mutex &_mutex;
};

inline void yield() noexcept {
#  if defined(SKL_ABIX_WINDOWS)
    SwitchToThread();
#  else
    sched_yield();
#  endif
}

#else   // default profile: std::mutex / std::condition_variable

using Mutex = std::mutex;
using SharedMutex = std::shared_mutex;
using LockGuard = std::lock_guard<Mutex>;

class UniqueLock {
public:
    explicit UniqueLock(Mutex &mutex) noexcept
        : _lock(mutex) {}

    void lock() { _lock.lock(); }
    void unlock() { _lock.unlock(); }
    std::unique_lock<Mutex> &native() noexcept { return _lock; }

private:
    std::unique_lock<Mutex> _lock;
};

class ConditionVariable {
public:
    ConditionVariable() noexcept = default;
    ConditionVariable(const ConditionVariable &) = delete;
    ConditionVariable &operator=(const ConditionVariable &) = delete;

    void notify_all() noexcept { _cv.notify_all(); }

    template<typename Predicate>
    bool wait_for(UniqueLock &lock, uint32_t milliseconds, Predicate predicate) {
        return _cv.wait_for(lock.native(), std::chrono::milliseconds(milliseconds), predicate);
    }

private:
    std::condition_variable _cv;
};

inline void yield() noexcept { std::this_thread::yield(); }

#endif

class SharedLockGuard {
public:
    SharedLockGuard() noexcept = default;
    explicit SharedLockGuard(SharedMutex &mutex) noexcept
        : _mutex(&mutex) {
        _mutex->lock_shared();
    }
    SharedLockGuard(SharedLockGuard &&other) noexcept
        : _mutex(other._mutex) {
        other._mutex = nullptr;
    }
    SharedLockGuard &operator=(SharedLockGuard &&other) noexcept {
        if (this != &other) {
            reset();
            _mutex = other._mutex;
            other._mutex = nullptr;
        }
        return *this;
    }
    SharedLockGuard(const SharedLockGuard &) = delete;
    SharedLockGuard &operator=(const SharedLockGuard &) = delete;
    ~SharedLockGuard() {
        if (_mutex != nullptr) _mutex->unlock_shared();
    }

    void reset() noexcept {
        if (_mutex != nullptr) {
            _mutex->unlock_shared();
            _mutex = nullptr;
        }
    }
    bool valid() const noexcept { return _mutex != nullptr; }

private:
    SharedMutex *_mutex = nullptr;
};

class ExclusiveLockGuard {
public:
    explicit ExclusiveLockGuard(SharedMutex &mutex) noexcept
        : _mutex(&mutex) {
        _mutex->lock();
    }
    ExclusiveLockGuard(const ExclusiveLockGuard &) = delete;
    ExclusiveLockGuard &operator=(const ExclusiveLockGuard &) = delete;
    ~ExclusiveLockGuard() {
        if (_mutex != nullptr) _mutex->unlock();
    }

private:
    SharedMutex *_mutex = nullptr;
};

}   // namespace skl::abix::util

#endif   // SKL_ABIX_UTIL_SYNC_H
