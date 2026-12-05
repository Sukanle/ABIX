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
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

#include "SKL/ABIX/Loader/Module.h"
#include "dlls/plugin_path.h"

namespace {

using skl::abix::loader::Module;
using skl::abix::loader::Options;

}   // namespace

TEST_CASE("loader::Module loads, resolves and closes a module", "[loader]") {
    const std::string path = dll_path("raw_dll");
    auto opened = Module::open(path.c_str());
    REQUIRE(opened.ok());
    Module module = static_cast<Module &&>(*opened);

    CHECK(module.is_open());
    CHECK(module.native() != nullptr);
    REQUIRE(module.path() != nullptr);
    CHECK(std::string(module.path()) == path);

    auto *symbol = module.symbol("raw_add");
    REQUIRE(symbol != nullptr);
    auto fn = reinterpret_cast<int (*)(int, int)>(symbol);
    CHECK(fn(2, 3) == 5);

    CHECK(module.close().ok());
    CHECK_FALSE(module.is_open());
    CHECK(module.native() == nullptr);
    CHECK(module.symbol("raw_add") == nullptr);
    CHECK(module.close() == skl::abix::dll::CallError::not_loaded);
}

TEST_CASE("loader::Module reports missing modules and symbols", "[loader]") {
    auto missing = Module::open("abix-definitely-missing-module");
    CHECK_FALSE(missing.ok());
    CHECK(missing.error() == skl::abix::to_error_code(skl::abix::dll::CallError::load_failed));

    auto opened = Module::open(dll_path("raw_dll").c_str());
    REQUIRE(opened.ok());
    CHECK(opened->symbol("abix_definitely_missing_symbol") == nullptr);
    CHECK(opened->symbol(nullptr) == nullptr);
}

TEST_CASE("loader::Module is movable and leaves the source closed", "[loader]") {
    const std::string path = dll_path("raw_dll");
    auto opened = Module::open(path.c_str());
    REQUIRE(opened.ok());

    Module first = static_cast<Module &&>(*opened);
    Module second = std::move(first);
    CHECK_FALSE(first.is_open());
    CHECK(first.path() == nullptr);
    CHECK(first.symbol("raw_add") == nullptr);

    REQUIRE(second.is_open());
    REQUIRE(second.path() != nullptr);
    CHECK(std::string(second.path()) == path);
    CHECK(second.symbol("raw_add") != nullptr);

    Module assigned;
    assigned = std::move(second);
    CHECK_FALSE(second.is_open());
    CHECK(assigned.symbol("raw_add") != nullptr);
}

TEST_CASE("loader::Module accepts every OS option combination", "[loader]") {
    const std::string path = dll_path("raw_dll");
    for (unsigned bits = 0; bits < 8U; ++bits) {
        Options options;
        options.lazy = (bits & 1U) != 0;
        options.global = (bits & 2U) != 0;
        options.nodelete = (bits & 4U) != 0;

        auto opened = Module::open(path.c_str(), options);
        REQUIRE(opened.ok());
        CHECK(opened->symbol("raw_add") != nullptr);
        CHECK(opened->close().ok());
    }
}

TEST_CASE("loader::Module rejects empty paths", "[loader]") {
    CHECK_FALSE(Module::open(nullptr).ok());
    CHECK_FALSE(Module::open("").ok());
}

namespace {

struct AllocatorProbe {
    size_t allocations = 0;
    size_t frees = 0;
};

void *probe_alloc(size_t size, size_t align, void *ctx) noexcept {
    auto *probe = static_cast<AllocatorProbe *>(ctx);
    ++probe->allocations;
    return skl::abix::loader::detail::default_alloc(size, align, nullptr);
}

void probe_free(void *p, void *ctx) noexcept {
    auto *probe = static_cast<AllocatorProbe *>(ctx);
    ++probe->frees;
    skl::abix::loader::detail::default_free(p, nullptr);
}

}   // namespace

TEST_CASE("loader::Module uses the injected allocator for its path copy", "[loader]") {
    AllocatorProbe probe;
    skl::abix::loader::AllocatorOps allocator{probe_alloc, probe_free, &probe};

    auto opened = Module::open(dll_path("raw_dll").c_str(), Options{}, allocator);
    REQUIRE(opened.ok());
    CHECK(probe.allocations > 0);

    CHECK(opened->close().ok());
    CHECK(probe.frees == probe.allocations);
}

TEST_CASE("loader::Module rejects an incomplete allocator", "[loader]") {
    skl::abix::loader::AllocatorOps empty;
    CHECK_FALSE(Module::open(dll_path("raw_dll").c_str(), Options{}, empty).ok());
}
