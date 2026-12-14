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

export module skl.abix.test.loader_capi_tests_loader_capi;

import std.compat;
import abix.test.support;
import mcpplibs.mtest;
import skl.abix.error;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

namespace {

extern "C" abix_status test_open(void *, const char *, abix_loader_image **out) {
    if (out != nullptr) *out = nullptr;
    return ABIX_SUCCESS;
}

extern "C" abix_status test_map(void *, abix_loader_image *) { return ABIX_SUCCESS; }

extern "C" abix_status test_unmap(void *, abix_loader_image *) { return ABIX_SUCCESS; }

extern "C" abix_status test_resolve(void *, abix_loader_image *, const char *, void **fn) {
    if (fn != nullptr) *fn = nullptr;
    return ABIX_SUCCESS;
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
    backend.unmap = test_unmap;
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

}   // namespace

UTest loader_capi_version{"loader C ABI reports its version", tag{"[loader][capi]"},
    [] { expect(static_cast<bool>(abix_loader_api_version() == ABIX_LOADER_API_VERSION)); }};

UTest loader_capi_id_name{"backend names map to stable loader ids", tag{"[loader][capi]"}, [] {
                              expect(static_cast<bool>(abix_loader_id_from_name(nullptr) == 0));
                              expect(static_cast<bool>(abix_loader_id_from_name("") == 0));
                              expect(static_cast<bool>(abix_loader_id_from_name("builtin") == 0));
                              expect(static_cast<bool>(abix_loader_id_from_name("os") == 0));
                              const uint32_t first = abix_loader_id_from_name("vendor-aes");
                              expect(static_cast<bool>(first != 0));
                              expect(static_cast<bool>(abix_loader_id_from_name("vendor-aes") == first));
                              expect(static_cast<bool>(abix_loader_id_from_name("vendor-other") != first));
                          }};

UTest loader_capi_status_mapping{
    "C and C++ loader diagnostics share one ErrorCode", tag{"[loader][capi]"}, [] {
        using skl::abix::LOADER_DOMAIN;
        using skl::abix::to_error_code;
        namespace dll = skl::abix::dll;

        expect(static_cast<bool>(
            to_error_code(dll::CallError::LOADER_MISSING) == to_error_code(ABIX_ERROR_LOADER_MISSING)));
        expect(static_cast<bool>(
            to_error_code(dll::CallError::LOADER_ABI_MISMATCH) == to_error_code(ABIX_ERROR_LOADER_ABI_MISMATCH)));
        expect(static_cast<bool>(
            to_error_code(dll::CallError::METADATA_UNAVAILABLE) == to_error_code(ABIX_ERROR_METADATA_UNAVAILABLE)));
        expect(
            static_cast<bool>(to_error_code(dll::CallError::IMAGE_INVALID) == to_error_code(ABIX_ERROR_IMAGE_INVALID)));
        expect(static_cast<bool>(
            to_error_code(dll::CallError::RESOLVER_MISSING) == to_error_code(ABIX_ERROR_RESOLVER_MISSING)));
        expect(static_cast<bool>(
            to_error_code(dll::CallError::INTEGRITY_FAILED) == to_error_code(ABIX_ERROR_INTEGRITY_FAILED)));

        // OUT_OF_MEMORY exists only on the C ABI side; it still uses the same domain.
        expect(static_cast<bool>(to_error_code(ABIX_ERROR_OUT_OF_MEMORY).domain == LOADER_DOMAIN));
        expect(static_cast<bool>(to_error_code(ABIX_ERROR_OUT_OF_MEMORY).value == 12));
    }};

UTest loader_capi_module{"OS module open/symbol/close", tag{"[loader][capi]"}, [] {
                             const std::string path = abix::test::dll_path("plain_c_dll");
                             abix_module *module = nullptr;
                             expect(fatal(abix_module_open(path.c_str(), nullptr, &module) == ABIX_SUCCESS));
                             expect(fatal(module != nullptr));

                             auto *add = reinterpret_cast<int (*)(int, int)>(abix_module_symbol(module, "plain_add"));
                             expect(fatal(add != nullptr));
                             expect(static_cast<bool>(add(2, 3) == 5));
                             expect(static_cast<bool>(abix_module_symbol(module, "no_such_symbol") == nullptr));
                             expect(static_cast<bool>(abix_module_symbol(nullptr, "plain_add") == nullptr));
                             expect(static_cast<bool>(abix_module_symbol(module, nullptr) == nullptr));

                             expect(static_cast<bool>(abix_module_close(module) == ABIX_SUCCESS));
                             expect(static_cast<bool>(abix_module_close(nullptr) == ABIX_ERROR_INVALID));
                         }};

UTest loader_capi_resolver{
    "default DlResolver resolves raw OS symbols", tag{"[loader][capi][resolver]"}, [] {
        const std::string path = abix::test::dll_path("plain_c_dll");
        abix_module *module = nullptr;
        expect(fatal(abix_module_open(path.c_str(), nullptr, &module) == ABIX_SUCCESS));

        const abix_symbol_resolver *resolver = abix_loader_resolver_dl();
        expect(fatal(resolver != nullptr));
        expect(static_cast<bool>(resolver->abi_version == ABIX_SYMBOL_RESOLVER_VERSION));
        expect(static_cast<bool>(resolver->resolve != nullptr));

        void *symbol = nullptr;
        expect(static_cast<bool>(
            resolver->resolve(nullptr, reinterpret_cast<abix_loader_image *>(module), "plain_add", &symbol)
            == ABIX_SUCCESS));
        auto *add = reinterpret_cast<int (*)(int, int)>(symbol);
        expect(fatal(add != nullptr));
        expect(static_cast<bool>(add(2, 3) == 5));

        symbol = reinterpret_cast<void *>(0X1);
        expect(static_cast<bool>(
            resolver->resolve(nullptr, reinterpret_cast<abix_loader_image *>(module), "plain_missing", &symbol)
            == ABIX_ERROR_NOT_FOUND));
        expect(static_cast<bool>(symbol == nullptr));

        expect(static_cast<bool>(abix_module_resolve(module, "plain_add", &symbol) == ABIX_SUCCESS));
        expect(static_cast<bool>(symbol != nullptr));
        expect(static_cast<bool>(abix_module_resolve(module, "plain_missing", &symbol) == ABIX_ERROR_NOT_FOUND));
        expect(static_cast<bool>(symbol == nullptr));
        expect(static_cast<bool>(abix_module_resolve(nullptr, "plain_add", &symbol) == ABIX_ERROR_INVALID));

        expect(static_cast<bool>(abix_module_close(module) == ABIX_SUCCESS));
    }};

UTest loader_capi_options{
    "module options validate abi_version and struct_size", tag{"[loader][capi]"}, [] {
        const std::string path = abix::test::dll_path("plain_c_dll");
        abix_module *module = nullptr;

        abix_module_options options{};
        options.abi_version = ABIX_LOADER_API_VERSION;
        options.struct_size = sizeof(abix_module_options);
        options.lazy = 1;
        expect(fatal(abix_module_open(path.c_str(), &options, &module) == ABIX_SUCCESS));
        expect(fatal(module != nullptr));
        expect(static_cast<bool>(abix_module_close(module) == ABIX_SUCCESS));

        module = reinterpret_cast<abix_module *>(0X1);
        options.abi_version = ABIX_LOADER_API_VERSION - 1;
        expect(static_cast<bool>(abix_module_open(path.c_str(), &options, &module) == ABIX_ERROR_LOADER_ABI_MISMATCH));
        expect(static_cast<bool>(module == nullptr));

        module = reinterpret_cast<abix_module *>(0X1);
        options.abi_version = ABIX_LOADER_API_VERSION;
        options.struct_size = 4;
        expect(static_cast<bool>(abix_module_open(path.c_str(), &options, &module) == ABIX_ERROR_LOADER_ABI_MISMATCH));
        expect(static_cast<bool>(module == nullptr));

        module = reinterpret_cast<abix_module *>(0X1);
        options.struct_size = sizeof(abix_module_options);
        options.reserved = 1;
        expect(static_cast<bool>(abix_module_open(path.c_str(), &options, &module) == ABIX_ERROR_INVALID));
        expect(static_cast<bool>(module == nullptr));
    }};

UTest loader_capi_open_errors{
    "module open fails closed on bad input", tag{"[loader][capi]"}, [] {
        abix_module *module = nullptr;
        expect(static_cast<bool>(abix_module_open(nullptr, nullptr, &module) == ABIX_ERROR_INVALID));
        expect(static_cast<bool>(module == nullptr));
        expect(static_cast<bool>(abix_module_open("", nullptr, &module) == ABIX_ERROR_INVALID));
        expect(static_cast<bool>(abix_module_open("no-such-module.so", nullptr, &module) == ABIX_ERROR_IMAGE_INVALID));
        expect(static_cast<bool>(module == nullptr));
        expect(static_cast<bool>(abix_module_open("no-such-module.so", nullptr, nullptr) == ABIX_ERROR_INVALID));
    }};

UTest loader_capi_registry{
    "registry stores backends, resolvers and integrity providers", tag{"[loader][capi]"}, [] {
        expect(fatal(abix_loader_registry_process() != nullptr));

        abix_loader_registry *registry = nullptr;
        expect(fatal(abix_loader_registry_create(&registry) == ABIX_SUCCESS));
        expect(fatal(registry != nullptr));

        const auto backend = make_backend();
        const auto resolver = make_resolver();
        const auto integrity = make_integrity();

        expect(static_cast<bool>(abix_loader_registry_register_backend(registry, 7, &backend) == ABIX_SUCCESS));
        expect(static_cast<bool>(abix_loader_registry_register_resolver(registry, 7, &resolver) == ABIX_SUCCESS));
        expect(static_cast<bool>(abix_loader_registry_register_integrity(registry, 7, &integrity) == ABIX_SUCCESS));

        const abix_loader_backend *found_backend = nullptr;
        const abix_symbol_resolver *found_resolver = nullptr;
        const abix_integrity_provider *found_integrity = nullptr;
        expect(static_cast<bool>(abix_loader_registry_find_backend(registry, 7, &found_backend) == ABIX_SUCCESS));
        expect(static_cast<bool>(abix_loader_registry_find_resolver(registry, 7, &found_resolver) == ABIX_SUCCESS));
        expect(static_cast<bool>(abix_loader_registry_find_integrity(registry, 7, &found_integrity) == ABIX_SUCCESS));
        expect(fatal(found_backend != nullptr));
        expect(fatal(found_resolver != nullptr));
        expect(fatal(found_integrity != nullptr));
        expect(static_cast<bool>(found_backend->open == test_open));
        expect(static_cast<bool>(found_resolver->resolve == test_resolve));
        expect(static_cast<bool>(found_integrity->verify == test_verify));

        // A duplicate id is refused rather than silently replaced.
        expect(static_cast<bool>(abix_loader_registry_register_backend(registry, 7, &backend) == ABIX_ERROR_BUSY));
        // 0 is the built-in OS loader and is not registered here.
        expect(static_cast<bool>(abix_loader_registry_register_backend(registry, 0, &backend) == ABIX_ERROR_INVALID));
        expect(
            static_cast<bool>(abix_loader_registry_find_backend(registry, 0, &found_backend) == ABIX_ERROR_NOT_FOUND));
        expect(
            static_cast<bool>(abix_loader_registry_find_backend(registry, 99, &found_backend) == ABIX_ERROR_NOT_FOUND));

        auto bad = make_backend();
        bad.abi_version = ABIX_LOADER_BACKEND_VERSION - 1;
        expect(static_cast<bool>(
            abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_LOADER_ABI_MISMATCH));
        bad = make_backend();
        bad.struct_size = 4;
        expect(static_cast<bool>(
            abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_LOADER_ABI_MISMATCH));
        bad = make_backend();
        bad.unmap = nullptr;
        expect(static_cast<bool>(abix_loader_registry_register_backend(registry, 8, &bad) == ABIX_ERROR_INVALID));

        abix_loader_registry_destroy(registry);
        expect(static_cast<bool>(abix_loader_registry_find_backend(nullptr, 7, &found_backend) == ABIX_ERROR_INVALID));
    }};
