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

import skl.abix;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::UTest;

UTest umbrella{"umbrella exports core types", [] {
                   skl::abix::model::TypeId id{};
                   skl::abix::utils::Hash128 hash{};
                   expect(sizeof(id) == 16);
                   expect(sizeof(hash) == 16);
               }};
