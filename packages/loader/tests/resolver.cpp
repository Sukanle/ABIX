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

import std.compat;
import skl.abix.loader;
import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::loader::DlResolver;
using skl::abix::loader::Module;

UTest resolver_dl{"DlResolver resolves symbols without an ABIX table", tag{"[loader][resolver]"}, [] {
                      const std::string path = abix::test::dll_path("raw_dll");
                      auto module = Module::open(path.c_str());
                      expect(fatal(static_cast<bool>(module)));

                      const DlResolver resolver(module->native());
                      expect(fatal(static_cast<bool>(resolver)));
                      expect(static_cast<bool>(resolver.native() == module->native()));

                      auto *add = reinterpret_cast<int (*)(int, int)>(resolver.resolve("raw_add"));
                      expect(fatal(add != nullptr));
                      expect(static_cast<bool>(add(2, 3) == 5));
                      expect(static_cast<bool>(resolver.resolve("aw_missing") == nullptr));

                      auto *name = reinterpret_cast<const char *(*)()>(resolver.resolve("raw_name"));
                      expect(fatal(name != nullptr));
                      expect(static_cast<bool>(strcmp(name(), "raw_dll") == 0));

                      const DlResolver empty;
                      expect(static_cast<bool>(!empty));
                      expect(static_cast<bool>(empty.resolve("raw_add") == nullptr));
                  }};
