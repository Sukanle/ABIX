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
#include <type_traits>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.utils_tests_logging_single_thread;

import std.compat;

import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::utils::log;
using skl::abix::utils::LogLevel;
using skl::abix::utils::LogRecord;
using skl::abix::utils::set_log_level;
using skl::abix::utils::set_log_record_sink;
using skl::abix::utils::SingleThreadedLogState;

static_assert(std::is_same_v<skl::abix::utils::LogState, skl::abix::utils::ThreadSafeLogState>,
    "the convenience LogState is always thread-safe");

UTest case_152{"24.explicit_single_threaded_log_state", tag{"[log][policy]"}, [] {
                   static int calls = 0;
                   SingleThreadedLogState state;

                   set_log_level(state, LogLevel::DEBUG);
                   set_log_record_sink(state, [](const LogRecord *) { ++calls; });

                   log(state, LogLevel::INFO, "single-threaded %d", 1);
                   ABIX_LOG_INFO_TO(state, "single-threaded macro");
                   expect(fatal(static_cast<bool>(calls == 2)));

                   set_log_level(state, LogLevel::OFF);
                   log(state, LogLevel::ERROR, "suppressed");
                   expect(fatal(static_cast<bool>(calls == 2)));
               }};
