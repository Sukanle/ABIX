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
#include "SKL/ABIX/CABI/Loader.h"

import std.compat;
import skl.abix.dll;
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
using skl::abix::dll::Function;
using skl::abix::dll::LoadMode;
using skl::abix::dll::LoadOptions;
using skl::abix::dll::Object;
using skl::abix::loader::Module;

namespace {

constexpr uint32_t kBackendId = 0X7F0D;

struct TestImage {
    Module module;
    uint32_t magic = 0X5A5A;
};

int g_open = 0;
int g_map = 0;
int g_init = 0;
int g_unmap = 0;
int g_symbol = 0;
int g_resolve = 0;

void reset_counters() {
    g_open = 0;
    g_map = 0;
    g_init = 0;
    g_unmap = 0;
    g_symbol = 0;
    g_resolve = 0;
}

TestImage *as_image(abix_loader_image *image) { return reinterpret_cast<TestImage *>(image); }

extern "C" abix_status test_open(void *, const char *path, abix_loader_image **out) {
    if (out != nullptr) *out = nullptr;
    auto module = Module::open(path);
    if (!module) return ABIX_ERROR_IMAGE_INVALID;
    auto *image = new TestImage{static_cast<Module &&>(*module), 0X5A5A};
    ++g_open;
    *out = reinterpret_cast<abix_loader_image *>(image);
    return ABIX_SUCCESS;
}

extern "C" abix_status test_map(void *, abix_loader_image *image) {
    if (as_image(image) == nullptr) return ABIX_ERROR_INVALID;
    ++g_map;
    return ABIX_SUCCESS;
}

extern "C" abix_status test_init(void *, abix_loader_image *image) {
    if (as_image(image) == nullptr) return ABIX_ERROR_INVALID;
    ++g_init;
    return ABIX_SUCCESS;
}

extern "C" abix_status test_unmap(void *, abix_loader_image *image) {
    auto *state = as_image(image);
    if (state != nullptr) {
        (void)state->module.close();
        delete state;
        ++g_unmap;
    }
    return ABIX_SUCCESS;
}

extern "C" abix_status test_symbol(void *, abix_loader_image *image, const char *name, void **fn) {
    ++g_symbol;
    if (fn != nullptr) *fn = nullptr;
    auto *state = as_image(image);
    if (state == nullptr || name == nullptr || fn == nullptr) return ABIX_ERROR_INVALID;
    *fn = state->module.symbol(name);
    return *fn != nullptr ? ABIX_SUCCESS : ABIX_ERROR_NOT_FOUND;
}

extern "C" abix_status test_resolve(void *, abix_loader_image *image, const char *name, void **fn) {
    ++g_resolve;
    if (fn != nullptr) *fn = nullptr;
    auto *state = as_image(image);
    if (state == nullptr || name == nullptr || fn == nullptr) return ABIX_ERROR_INVALID;
    *fn = state->module.symbol(name);
    return *fn != nullptr ? ABIX_SUCCESS : ABIX_ERROR_NOT_FOUND;
}

extern "C" abix_status test_digest(void *, const char *, uint8_t out[32]) {
    if (out != nullptr) memset(out, 0, 32);
    return ABIX_SUCCESS;
}

extern "C" abix_status test_verify(void *, const uint8_t[32], const uint8_t *, size_t) { return ABIX_SUCCESS; }

abix_loader_backend make_backend() {
    abix_loader_backend backend{};
    backend.abi_version = ABIX_LOADER_BACKEND_VERSION;
    backend.struct_size = sizeof(abix_loader_backend);
    backend.open = test_open;
    backend.map = test_map;
    backend.run_initializers = test_init;
    backend.unmap = test_unmap;
    backend.symbol = test_symbol;
    return backend;
}

abix_symbol_resolver make_resolver() {
    abix_symbol_resolver resolver{};
    resolver.abi_version = ABIX_SYMBOL_RESOLVER_VERSION;
    resolver.struct_size = sizeof(abix_symbol_resolver);
    resolver.resolve = test_resolve;
    return resolver;
}

abix_integrity_provider make_integrity() {
    abix_integrity_provider integrity{};
    integrity.abi_version = ABIX_INTEGRITY_PROVIDER_VERSION;
    integrity.struct_size = sizeof(abix_integrity_provider);
    integrity.artifact_digest = test_digest;
    integrity.verify = test_verify;
    return integrity;
}

bool ensure_backend() {
    static const bool registered = [] {
        auto backend = make_backend();
        return abix_loader_registry_register_backend(abix_loader_registry_process(), kBackendId, &backend)
            == ABIX_SUCCESS;
    }();
    return registered;
}

}   // namespace

UTest backend_raw{"dll.load a raw module through a custom backend", tag{"[dll][backend]"}, [] {
                      expect(fatal(ensure_backend()));
                      reset_counters();

                      LoadOptions options;
                      options.mode = LoadMode::RAW;
                      options.loader_id = kBackendId;

                      Object lib;
                      expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options))));
                      expect(static_cast<bool>(lib.is_loaded()));
                      expect(static_cast<bool>(g_open == 1));
                      expect(static_cast<bool>(g_map == 1));
                      expect(static_cast<bool>(g_init == 1));

                      {
                          auto add = lib.resolve_raw<int(int, int)>("raw_add");
                          expect(fatal(static_cast<bool>(add)));
                          expect(static_cast<bool>(*add->call(2, 3) == 5));
                      }

                      expect(fatal(static_cast<bool>(lib.reload(dll_path("raw_dll").c_str()))));
                      expect(static_cast<bool>(lib.load_options().loader_id == kBackendId));
                      expect(static_cast<bool>(g_open == 2));

                      expect(fatal(static_cast<bool>(lib.unload())));
                  }};

UTest backend_contract{"dll.load a contract module through a custom backend", tag{"[dll][backend]"}, [] {
                           expect(fatal(ensure_backend()));
                           reset_counters();

                           LoadOptions options;
                           options.mode = LoadMode::CONTRACT;
                           options.loader_id = kBackendId;

                           Object lib;
                           expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options))));
                           expect(fatal(static_cast<bool>(lib.get_table() != nullptr)));
                           expect(static_cast<bool>(g_symbol > 0));

                           Function<int(int, int)> add(lib, "add");
                           expect(fatal(static_cast<bool>(add.valid())));
                           int out = 0;
                           expect(static_cast<bool>(add.try_call(out, 2, 3) == CallError::NONE));
                           expect(static_cast<bool>(out == 5));
                       }};

UTest backend_resolver{"dll.load a resolver overrides the backend symbol callback", tag{"[dll][backend]"}, [] {
                           expect(fatal(ensure_backend()));
                           reset_counters();

                           auto resolver = make_resolver();
                           auto integrity = make_integrity();
                           LoadOptions options;
                           options.mode = LoadMode::CONTRACT;
                           options.loader_id = kBackendId;
                           options.resolver = reinterpret_cast<uintptr_t>(&resolver);
                           options.integrity = reinterpret_cast<uintptr_t>(&integrity);

                           Object lib;
                           expect(fatal(static_cast<bool>(lib.load(dll_path("math_dll").c_str(), options))));
                           expect(fatal(static_cast<bool>(lib.get_table() != nullptr)));
                           expect(static_cast<bool>(g_resolve > 0));
                           expect(static_cast<bool>(g_symbol == 0));

                           const LoadOptions snapshot = lib.load_options();
                           expect(static_cast<bool>(snapshot.loader_id == kBackendId));
                           expect(static_cast<bool>(snapshot.resolver == reinterpret_cast<uintptr_t>(&resolver)));
                           expect(static_cast<bool>(snapshot.integrity == reinterpret_cast<uintptr_t>(&integrity)));
                       }};

UTest backend_errors{
    "dll.load fails closed for missing or mismatched loaders", tag{"[dll][backend]"}, [] {
        expect(fatal(ensure_backend()));
        reset_counters();

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kBackendId + 1;
        Object missing;
        expect(static_cast<bool>(missing.load(dll_path("raw_dll").c_str(), options) == CallError::LOADER_MISSING));
        expect(static_cast<bool>(!missing.is_loaded()));

        auto bad_resolver = make_resolver();
        bad_resolver.abi_version = ABIX_SYMBOL_RESOLVER_VERSION - 1;
        options.loader_id = kBackendId;
        options.resolver = reinterpret_cast<uintptr_t>(&bad_resolver);
        Object mismatch;
        expect(
            static_cast<bool>(mismatch.load(dll_path("raw_dll").c_str(), options) == CallError::LOADER_ABI_MISMATCH));
        expect(static_cast<bool>(!mismatch.is_loaded()));

        reset_counters();
        LoadOptions contract;
        contract.mode = LoadMode::CONTRACT;
        contract.loader_id = kBackendId;
        Object no_table;
        expect(static_cast<bool>(no_table.load(dll_path("raw_dll").c_str(), contract) == CallError::IMAGE_INVALID));
        expect(static_cast<bool>(!no_table.is_loaded()));
        expect(static_cast<bool>(g_unmap == 1));

        // The built-in OS loader has no injected resolver; a non-zero
        // resolver/integrity without a backend is a configuration error.
        auto resolver = make_resolver();
        options.loader_id = 0;
        options.resolver = reinterpret_cast<uintptr_t>(&resolver);
        Object os;
        expect(static_cast<bool>(os.load(dll_path("math_dll").c_str(), options) == CallError::INVALID));
        expect(static_cast<bool>(!os.is_loaded()));
    }};
