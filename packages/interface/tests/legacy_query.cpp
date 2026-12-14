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

export module skl.abix.test.interface_tests_legacy_query;

import std.compat;

import skl.abix.interface;
import skl.abix.error;
import skl.abix.dll;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::poly::discover_module;
using skl::abix::poly::DiscoveryResult;
using skl::abix::poly::ManifestStatus;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleStatus;

UTest case_621{"discovery fails closed on a legacy _v1-only provider", tag{"[interface][discovery][legacy]"}, [] {
                   skl::abix::dll::Object lib;
                   skl::abix::dll::LoadOptions options;
                   options.mode = skl::abix::dll::LoadMode::RAW;
                   expect(fatal(static_cast<bool>(lib.load(dll_path("legacy_query_dll").c_str(), options))));

                   ModuleCatalog<> registry;
                   ModuleControl control;
                   control.name = "legacy_query_dll";

                   const DiscoveryResult discovery = discover_module(lib, control, registry);
                   expect(static_cast<bool>(!(discovery.ok())));
                   expect(static_cast<bool>(discovery.manifest == ManifestStatus::NULL_MANIFEST));
                   expect(static_cast<bool>(discovery.registration == ModuleStatus::INVALID_MANIFEST));
                   expect(static_cast<bool>(discovery.legacy_symbol));
                   expect(static_cast<bool>(registry.module_count() == 0));
               }};
