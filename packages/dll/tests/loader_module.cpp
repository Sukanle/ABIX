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

import skl.abix.error;
import skl.abix.loader;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::dll::CallError;
using skl::abix::loader::AllocatorOps;
using skl::abix::loader::Module;
using skl::abix::loader::Options;

using skl::abix::to_error_code;

UTest case_721{"loader::Module loads, resolves and closes a module", tag{"[loader]"}, [] {
                   const std::string path = dll_path("raw_dll");
                   auto opened = Module::open(path.c_str());
                   expect(fatal(static_cast<bool>(opened.ok())));
                   Module module = static_cast<Module &&>(*opened);

                   expect(static_cast<bool>(module.is_open()));
                   expect(static_cast<bool>(module.native() != nullptr));
                   expect(fatal(static_cast<bool>(module.path() != nullptr)));
                   expect(static_cast<bool>(std::string(module.path()) == path));

                   auto *symbol = module.symbol("raw_add");
                   expect(fatal(static_cast<bool>(symbol != nullptr)));
                   auto fn = reinterpret_cast<int (*)(int, int)>(symbol);
                   expect(static_cast<bool>(fn(2, 3) == 5));

                   expect(static_cast<bool>(module.close().ok()));
                   expect(static_cast<bool>(!(module.is_open())));
                   expect(static_cast<bool>(module.native() == nullptr));
                   expect(static_cast<bool>(module.symbol("raw_add") == nullptr));
                   expect(static_cast<bool>(module.close() == CallError::NOT_LOADED));
               }};

UTest case_1518{"loader::Module reports missing modules and symbols", tag{"[loader]"}, [] {
                    auto missing = Module::open("abix-definitely-missing-module");
                    expect(static_cast<bool>(!(missing.ok())));
                    expect(static_cast<bool>(missing.error() == to_error_code(CallError::LOAD_FAILED)));

                    auto opened = Module::open(dll_path("raw_dll").c_str());
                    expect(fatal(static_cast<bool>(opened.ok())));
                    expect(static_cast<bool>(opened->symbol("abix_definitely_missing_symbol") == nullptr));
                    expect(static_cast<bool>(opened->symbol(nullptr) == nullptr));
                }};

UTest case_2000{"loader::Module is movable and leaves the source closed", tag{"[loader]"}, [] {
                    const std::string path = dll_path("raw_dll");
                    auto opened = Module::open(path.c_str());
                    expect(fatal(static_cast<bool>(opened.ok())));

                    Module first = static_cast<Module &&>(*opened);
                    Module second = std::move(first);
                    expect(static_cast<bool>(!(first.is_open())));
                    expect(static_cast<bool>(first.path() == nullptr));
                    expect(static_cast<bool>(first.symbol("raw_add") == nullptr));

                    expect(fatal(static_cast<bool>(second.is_open())));
                    expect(fatal(static_cast<bool>(second.path() != nullptr)));
                    expect(static_cast<bool>(std::string(second.path()) == path));
                    expect(static_cast<bool>(second.symbol("raw_add") != nullptr));

                    Module assigned;
                    assigned = std::move(second);
                    expect(static_cast<bool>(!(second.is_open())));
                    expect(static_cast<bool>(assigned.symbol("raw_add") != nullptr));
                }};

UTest case_2722{"loader::Module accepts every OS option combination", tag{"[loader]"}, [] {
                    const std::string path = dll_path("raw_dll");
                    for (unsigned bits = 0; bits < 8U; ++bits) {
                        Options options;
                        options.lazy = (bits & 1U) != 0;
                        options.global = (bits & 2U) != 0;
                        options.nodelete = (bits & 4U) != 0;

                        auto opened = Module::open(path.c_str(), options);
                        expect(fatal(static_cast<bool>(opened.ok())));
                        expect(static_cast<bool>(opened->symbol("raw_add") != nullptr));
                        expect(static_cast<bool>(opened->close().ok()));
                    }
                }};

UTest case_3242{"loader::Module rejects empty paths", tag{"[loader]"}, [] {
                    expect(static_cast<bool>(!(Module::open(nullptr).ok())));
                    expect(static_cast<bool>(!(Module::open("").ok())));
                }};

struct AllocatorProbe {
    size_t allocations = 0;
    size_t frees = 0;
};

void *probe_alloc(size_t size, size_t align, void *ctx) noexcept {
    auto *probe = static_cast<AllocatorProbe *>(ctx);
    ++probe->allocations;
    return std::malloc(size);
}

void probe_free(void *p, void *ctx) noexcept {
    auto *probe = static_cast<AllocatorProbe *>(ctx);
    ++probe->frees;
    std::free(p);
}

UTest case_3907{"loader::Module uses the injected allocator for its path copy", tag{"[loader]"}, [] {
                    AllocatorProbe probe;
                    AllocatorOps allocator{probe_alloc, probe_free, &probe};

                    auto opened = Module::open(dll_path("raw_dll").c_str(), Options{}, allocator);
                    expect(fatal(static_cast<bool>(opened.ok())));
                    expect(static_cast<bool>(probe.allocations > 0));

                    expect(static_cast<bool>(opened->close().ok()));
                    expect(static_cast<bool>(probe.frees == probe.allocations));
                }};

UTest case_4327{"loader::Module rejects an incomplete allocator", tag{"[loader]"}, [] {
                    AllocatorOps empty;
                    expect(static_cast<bool>(!(Module::open(dll_path("raw_dll").c_str(), Options{}, empty).ok())));
                }};
