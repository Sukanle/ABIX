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
#include <atomic>
#include <string.h>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.utils_tests_logging;

import std.compat;

import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

static_assert(std::is_same_v<skl::abix::utils::LogState, skl::abix::utils::ThreadSafeLogState>,
    "the default logging policy must be thread-safe");

UTest case_152{"19.logging_basic", tag{"[log][prompt19]"}, [] {
                   const auto previous_record_sink = skl::abix::utils::get_log_record_sink();
                   const auto previous_level = skl::abix::utils::get_log_level();

                   static int log_count = 0;
                   static auto last_level = skl::abix::utils::LogLevel::DEBUG;
                   static char last_msg[256] = {};

                   auto sink = [](const skl::abix::utils::LogRecord *record) {
                       ++log_count;
                       last_level = record->level;
                       snprintf(last_msg, sizeof(last_msg), "%s", record->message);
                   };

                   skl::abix::utils::set_log_level(skl::abix::utils::LogLevel::DEBUG);
                   skl::abix::utils::set_log_record_sink(sink);
                   log_count = 0;

                   ABIX_LOG_DEBUG("debug message %d", 1);
                   expect(fatal(static_cast<bool>(log_count == 1)));
                   expect(fatal(static_cast<bool>(last_level == skl::abix::utils::LogLevel::DEBUG)));
                   expect(fatal(static_cast<bool>(strstr(last_msg, "debug message 1") != nullptr)));

                   ABIX_LOG_INFO("info message %d", 2);
                   expect(fatal(static_cast<bool>(log_count == 2)));
                   expect(fatal(static_cast<bool>(last_level == skl::abix::utils::LogLevel::INFO)));
                   expect(fatal(static_cast<bool>(strstr(last_msg, "info message 2") != nullptr)));

                   ABIX_LOG_WARNING("warning message %d", 3);
                   expect(fatal(static_cast<bool>(log_count == 3)));
                   expect(fatal(static_cast<bool>(last_level == skl::abix::utils::LogLevel::WARN)));
                   expect(fatal(static_cast<bool>(strstr(last_msg, "warning message 3") != nullptr)));

                   ABIX_LOG_ERROR("error message %d", 4);
                   expect(fatal(static_cast<bool>(log_count == 4)));
                   expect(fatal(static_cast<bool>(last_level == skl::abix::utils::LogLevel::ERROR)));
                   expect(fatal(static_cast<bool>(strstr(last_msg, "error message 4") != nullptr)));

                   // Runtime threshold: Warning suppresses Debug/Info but not Warning/Error.
                   skl::abix::utils::set_log_level(skl::abix::utils::LogLevel::WARN);
                   log_count = 0;
                   ABIX_LOG_DEBUG("suppressed debug");
                   ABIX_LOG_INFO("suppressed info");
                   expect(fatal(static_cast<bool>(log_count == 0)));
                   ABIX_LOG_WARNING("visible warning");
                   ABIX_LOG_ERROR("visible error");
                   expect(fatal(static_cast<bool>(log_count == 2)));

                   // Off disables logs without changing error-return semantics.
                   skl::abix::utils::set_log_level(skl::abix::utils::LogLevel::OFF);
                   ABIX_LOG_ERROR("suppressed error");
                   expect(fatal(static_cast<bool>(log_count == 2)));

                   skl::abix::utils::set_log_record_sink(nullptr);
                   log_count = 0;
                   ABIX_LOG_ERROR("no sink");
                   expect(fatal(static_cast<bool>(log_count == 0)));

                   skl::abix::utils::set_log_record_sink(previous_record_sink);
                   skl::abix::utils::set_log_level(previous_level);
               }};

UTest case_2657{"20.logging_truncation", tag{"[log][prompt20]"}, [] {
                    const auto previous_record_sink = skl::abix::utils::get_log_record_sink();
                    const auto previous_level = skl::abix::utils::get_log_level();
                    skl::abix::utils::set_log_level(skl::abix::utils::LogLevel::DEBUG);

                    static uint32_t last_len = 0;
                    static bool last_truncated = false;
                    static char last_record_msg[1'100] = {};

                    auto record_sink = [](const skl::abix::utils::LogRecord *record) {
                        last_len = record->length;
                        last_truncated = record->truncated;
                        snprintf(last_record_msg, sizeof(last_record_msg), "%s", record->message);
                    };

                    skl::abix::utils::set_log_record_sink(record_sink);

                    std::string long_msg(1'500, 'X');
                    ABIX_LOG_INFO("%s", long_msg.c_str());
                    expect(fatal(static_cast<bool>(last_truncated)));
                    expect(fatal(static_cast<bool>(last_len == skl::abix::utils::LOG_BUFFER_SIZE - 1)));
                    expect(fatal(static_cast<bool>(strlen(last_record_msg) == last_len)));

                    ABIX_LOG_INFO("short");
                    expect(fatal(static_cast<bool>(!(last_truncated))));
                    expect(fatal(static_cast<bool>(last_len == 5)));
                    expect(fatal(static_cast<bool>(strcmp(last_record_msg, "short") == 0)));

                    skl::abix::utils::set_log_record_sink(previous_record_sink);
                    skl::abix::utils::set_log_level(previous_level);
                }};

UTest case_3914{
    "21.logging_explicit_state", tag{"[log][state]"}, [] {
        skl::abix::utils::LogState state;
        expect(fatal(static_cast<bool>(skl::abix::utils::get_log_level(state) == skl::abix::utils::LogLevel::WARN)));

        static int count = 0;
        auto sink = [](const skl::abix::utils::LogRecord *) { ++count; };

        // Default Warning: Info is filtered out.
        skl::abix::utils::set_log_record_sink(state, sink);
        skl::abix::utils::log(state, skl::abix::utils::LogLevel::INFO, "filtered");
        expect(fatal(static_cast<bool>(count == 0)));

        skl::abix::utils::set_log_level(state, skl::abix::utils::LogLevel::DEBUG);
        skl::abix::utils::log(state, skl::abix::utils::LogLevel::INFO, "explicit %d", 1);
        expect(fatal(static_cast<bool>(count == 1)));

        ABIX_LOG_INFO_TO(state, "explicit macro %d", 2);
        expect(fatal(static_cast<bool>(count == 2)));

        skl::abix::utils::set_log_record_sink(state, [](const skl::abix::utils::LogRecord *) { ++count; });
        ABIX_LOG_WARNING_TO(state, "record macro");
        expect(fatal(static_cast<bool>(count == 3)));

        skl::abix::utils::set_log_level(state, skl::abix::utils::LogLevel::OFF);
        ABIX_LOG_ERROR_TO(state, "off");
        expect(fatal(static_cast<bool>(count == 3)));
    }};

UTest case_5037{
    "22.logging_concurrent_state", tag{"[log][thread]"}, [] {
        skl::abix::utils::LogState state;
        skl::abix::utils::set_log_level(state, skl::abix::utils::LogLevel::DEBUG);

        static std::atomic<int> delivered{0};
        auto sink = [](const skl::abix::utils::LogRecord *) { delivered.fetch_add(1, std::memory_order_relaxed); };

        skl::abix::utils::set_log_record_sink(state, sink);
        delivered.store(0);

        std::thread setter([&state, sink]() {
            for (int i = 0; i < 1'000; ++i) {
                skl::abix::utils::set_log_record_sink(state, nullptr);
                skl::abix::utils::set_log_record_sink(state, sink);
            }
        });

        std::vector<std::thread> loggers;
        for (int i = 0; i < 4; ++i) {
            loggers.emplace_back([&state]() {
                for (int j = 0; j < 1'000; ++j)
                    skl::abix::utils::log(state, skl::abix::utils::LogLevel::INFO, "concurrent %d", j);
            });
        }

        setter.join();
        for (auto &logger : loggers)
            logger.join();

        skl::abix::utils::set_log_record_sink(state, sink);
        const int before = delivered.load(std::memory_order_relaxed);
        skl::abix::utils::log(state, skl::abix::utils::LogLevel::INFO, "after concurrent writers");
        expect(fatal(static_cast<bool>(delivered.load(std::memory_order_relaxed) > before)));
    }};

UTest case_6414{
    "23.logging_reentrant_callback", tag{"[log][reentrancy]"}, [] {
        static skl::abix::utils::LogState state;
        skl::abix::utils::set_log_level(state, skl::abix::utils::LogLevel::DEBUG);

        static int calls = 0;
        skl::abix::utils::set_log_record_sink(state, [](const skl::abix::utils::LogRecord *) {
            ++calls;
            skl::abix::utils::set_log_level(state, skl::abix::utils::LogLevel::WARN);
        });

        skl::abix::utils::log(state, skl::abix::utils::LogLevel::ERROR, "one");
        expect(fatal(static_cast<bool>(calls == 1)));
        expect(fatal(static_cast<bool>(skl::abix::utils::get_log_level(state) == skl::abix::utils::LogLevel::WARN)));
        skl::abix::utils::log(state, skl::abix::utils::LogLevel::INFO, "filtered after callback");
        expect(fatal(static_cast<bool>(calls == 1)));
    }};
