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
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.rcu_tests_layout_mismatch;

import std.compat;
import skl.abix.conf;
import skl.abix.rcu;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

UTest layout_mismatch{"RCU layout mismatch is reported instead of indexed", tag{"[rcu][layout]"}, [] {
                          // Override the library's layout record in this test process. The
                          // consumer's compile-time config still reports 4096, so the handle
                          // must fail closed instead of indexing with the wrong stride.
                          ::abix_runtime_set_rcu_layout_for_test(1'024U, 64U, 16U, 8U, 8U);

                          const abix_rcu_layout *layout = ::abix_runtime_rcu_layout();
                          expect(fatal(static_cast<bool>(layout != nullptr)));
                          expect(static_cast<bool>(layout->max_readers == 1'024U));
                          expect(static_cast<bool>(layout->max_readers != skl::abix::RCU_MAX_READERS));
                          expect(static_cast<bool>(skl::abix::RCU_MAX_READERS == 4'096U));

                          // First shared_layout_ok() call in this program, so its per-image
                          // cache observes the overridden layout.
                          expect(static_cast<bool>(!skl::abix::rcu::Domain::shared_layout_ok()));
                      }};
