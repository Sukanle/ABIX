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
#ifndef SKL_ABIX_UTIL_TSAN_H
#define SKL_ABIX_UTIL_TSAN_H

// Minimal ThreadSanitizer lock annotations.
//
// ABIX's locks are plain integers driven by `__atomic` builtins (see
// Util/Atomic.h), not `pthread_mutex_t`/`std::mutex`. TSAN cannot infer a
// happens-before edge from a custom spinlock, so it reports the plain fields the
// lock protects as racy even when the algorithm is correct. Telling TSAN about
// the acquire/release points keeps the signal useful without changing the lock
// implementation or its cross-CRT layout.
//
// The hooks are no-ops outside a TSAN build. GCC defines __SANITIZE_THREAD__;
// Clang exposes __has_feature(thread_sanitizer).

#if defined(__SANITIZE_THREAD__)
#  define SKL_ABIX_TSAN_ENABLED 1
#elif defined(__has_feature)
#  if __has_feature(thread_sanitizer)
#    define SKL_ABIX_TSAN_ENABLED 1
#  endif
#endif

#ifdef SKL_ABIX_TSAN_ENABLED
extern "C" void __tsan_acquire(void *);
extern "C" void __tsan_release(void *);
#  define SKL_ABIX_TSAN_ACQUIRE(lock) __tsan_acquire(static_cast<void *>(lock))
#  define SKL_ABIX_TSAN_RELEASE(lock) __tsan_release(static_cast<void *>(lock))
#else
#  define SKL_ABIX_TSAN_ACQUIRE(lock) ((void)0)
#  define SKL_ABIX_TSAN_RELEASE(lock) ((void)0)
#endif

#endif   // SKL_ABIX_UTIL_TSAN_H
