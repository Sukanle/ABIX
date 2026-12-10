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

import skl.abix.binary;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::UTest;

UTest names{"section names", [] {
                const auto elf =
                    skl::abix::binary::native_section_name(skl::abix::binary::Format::ELF, ".abix.metadata");
                expect(elf == ".abix.metadata");
                const auto pe = skl::abix::binary::native_section_name(skl::abix::binary::Format::PE, ".abix.metadata");
                expect(pe == ".abix");
            }};
