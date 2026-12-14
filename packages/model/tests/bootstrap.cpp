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
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.model_tests_bootstrap;

import std.compat;

import skl.abix.conf;
import skl.abix.model;
import skl.abix.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {
struct Sink {
    const skl::abix::model::BootRecord *records = nullptr;
    uint32_t count = 0;
};

void consume(const skl::abix::model::BootRecord *records, uint32_t count, void *context) {
    auto *sink = static_cast<Sink *>(context);
    sink->records = records;
    sink->count = count;
}
}   // namespace

UTest case_327{"ABI model keeps fixed-width metadata layout", tag{""}, [] {
                   static_assert(sizeof(skl::abix::utils::Hash128) == 16);
                   static_assert(sizeof(skl::abix::model::TypeDesc) == 32);
                   static_assert(sizeof(skl::abix::model::TypeLayout) == 32);
                   static_assert(sizeof(skl::abix::model::Field) == 40);
               }};

UTest case_628{
    "bootstrap validates and forwards immutable records", tag{""}, [] {
        const int metadata = 42;
        const skl::abix::model::BootRecord records[] = {
            {0X1234, sizeof(metadata), alignof(decltype(metadata)), &metadata},
        };
        Sink sink;
        const skl::abix::model::BootImage image{
            records, 1, skl::abix::BOOTSTRAP_FORMAT_VERSION, skl::abix::BOOTSTRAP_LITTLE_ENDIAN, consume, &sink};

        expect(fatal(static_cast<bool>(skl::abix::model::abix_bootstrap(image) == skl::abix::model::BootStatus::OK)));
        expect(fatal(static_cast<bool>(sink.records == records)));
        expect(fatal(static_cast<bool>(sink.count == 1)));
    }};

UTest case_1187{"bootstrap rejects malformed records", tag{""}, [] {
                    Sink sink;
                    const skl::abix::model::BootRecord invalid[] = {
                        {0, 1, 1, &sink},
                    };
                    const skl::abix::model::BootImage image{invalid, 1, skl::abix::BOOTSTRAP_FORMAT_VERSION,
                        skl::abix::BOOTSTRAP_LITTLE_ENDIAN, consume, &sink};

                    expect(fatal(static_cast<bool>(
                        skl::abix::model::abix_bootstrap(image) == skl::abix::model::BootStatus::INVALID_IMAGE)));
                    expect(fatal(static_cast<bool>(sink.records == nullptr)));
                }};
