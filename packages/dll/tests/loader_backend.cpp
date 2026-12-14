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

export module skl.abix.test.dll_tests_loader_backend;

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
using skl::abix::dll::MetadataRegion;
using skl::abix::dll::Object;
using skl::abix::loader::Module;

namespace {

constexpr uint32_t kBackendId = 0X7F0D;

struct TestImage {
    Module module;
    uint32_t magic = 0X5A5A;
    bool initialized = false;
    inline static constexpr uint8_t kMetadata[4] = {0XAB, 0XCD, 0X0A, 0X0D};
};

std::atomic<int> g_open = 0;
std::atomic<int> g_map = 0;
std::atomic<int> g_init = 0;
std::atomic<int> g_unmap = 0;
std::atomic<int> g_symbol = 0;
std::atomic<int> g_resolve = 0;
std::atomic<bool> g_fail_map = false;
std::atomic<bool> g_fail_init = false;

void reset_counters() {
    g_open = 0;
    g_map = 0;
    g_init = 0;
    g_unmap = 0;
    g_symbol = 0;
    g_resolve = 0;
    g_fail_map = false;
    g_fail_init = false;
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
    return g_fail_map ? ABIX_ERROR_IMAGE_INVALID : ABIX_SUCCESS;
}

extern "C" abix_status test_init(void *, abix_loader_image *image) {
    auto *state = as_image(image);
    if (state == nullptr) return ABIX_ERROR_INVALID;
    ++g_init;
    if (g_fail_init) return ABIX_ERROR_IMAGE_INVALID;
    state->initialized = true;
    return ABIX_SUCCESS;
}

extern "C" abix_status test_metadata(void *, abix_loader_image *image, const uint8_t **data, size_t *len) {
    auto *state = as_image(image);
    if (state == nullptr || data == nullptr || len == nullptr) return ABIX_ERROR_INVALID;
    *data = TestImage::kMetadata;
    *len = sizeof(TestImage::kMetadata);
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
    backend.metadata = test_metadata;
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

UTest backend_metadata{"custom backend exposes a raw metadata region", tag{"[dll][backend][metadata]"}, [] {
                           expect(fatal(ensure_backend()));
                           reset_counters();

                           LoadOptions options;
                           options.mode = LoadMode::RAW;
                           options.loader_id = kBackendId;

                           Object lib;
                           expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options))));
                           const auto region = lib.metadata();
                           expect(fatal(static_cast<bool>(region.size == sizeof(TestImage::kMetadata))));
                           expect(static_cast<bool>(region.data != nullptr));
                           for (size_t i = 0; i < region.size; ++i) {
                               expect(static_cast<bool>(region.data[i] == TestImage::kMetadata[i]));
                           }

                           MetadataRegion required;
                           expect(static_cast<bool>(lib.metadata_region(required)));
                           expect(static_cast<bool>(required.size == region.size));

                           expect(fatal(static_cast<bool>(lib.reload(dll_path("raw_dll").c_str()))));
                           expect(static_cast<bool>(lib.metadata_available()));
                           expect(fatal(static_cast<bool>(lib.unload())));
                           expect(static_cast<bool>(!lib.metadata_available()));
                           expect(static_cast<bool>(lib.metadata_region(required) == CallError::METADATA_UNAVAILABLE));
                       }};

UTest backend_init_failure{
    "initializer failure rolls back and never publishes", tag{"[dll][backend][init]"}, [] {
        expect(fatal(ensure_backend()));
        reset_counters();
        g_fail_init = true;

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kBackendId;

        Object lib;
        expect(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options) == CallError::IMAGE_INVALID));
        expect(static_cast<bool>(!lib.is_loaded()));
        expect(static_cast<bool>(g_open == 1));
        expect(static_cast<bool>(g_map == 1));
        expect(static_cast<bool>(g_init == 1));
        expect(static_cast<bool>(g_unmap == 1));

        // The failed image is gone; a fresh load is a new image.
        g_fail_init = false;
        expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options))));
        expect(static_cast<bool>(lib.metadata_available()));
    }};

UTest backend_map_failure{
    "map failure calls unmap without a grace period", tag{"[dll][backend][map]"}, [] {
        expect(fatal(ensure_backend()));
        reset_counters();
        g_fail_map = true;

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kBackendId;

        Object lib;
        expect(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options) == CallError::IMAGE_INVALID));
        expect(static_cast<bool>(!lib.is_loaded()));
        expect(static_cast<bool>(g_open == 1));
        expect(static_cast<bool>(g_map == 1));
        expect(static_cast<bool>(g_init == 0));
        expect(static_cast<bool>(g_unmap == 1));
    }};

UTest backend_unmap_waits_for_readers{
    "backend unmap waits for the RCU grace period", tag{"[dll][backend][grace]"}, [] {
        expect(fatal(ensure_backend()));
        reset_counters();

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kBackendId;

        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("raw_dll").c_str(), options))));
        // Other tests share the process domain and may leave a deferred image
        // behind, so compare against a baseline instead of an absolute zero.
        const int unmapped_before = g_unmap.load();
        // A bound forces a real grace period on the retire path instead of the
        // batched schedule, so the test can observe the unmap deterministically.
        lib.set_reclaim_timeout_ms(5'000);

        const auto *table = lib.enter_read();
        (void)table;

        std::atomic<bool> reload_ok{false};
        std::thread reloader([&] { reload_ok = static_cast<bool>(lib.reload(dll_path("raw_dll").c_str())); });

        while (static_cast<int>(g_open) < 2)
            std::this_thread::yield();
        // The new image is opened, but retire_image cannot pass the grace period
        // while this thread is still inside the RCU section.
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        expect(static_cast<bool>(g_unmap.load() == unmapped_before));

        lib.exit_read();
        reloader.join();
        expect(fatal(static_cast<bool>(reload_ok)));
        expect(static_cast<bool>(g_unmap.load() > unmapped_before));
        expect(fatal(static_cast<bool>(lib.unload())));
    }};

// ---------------------------------------------------------------------------
// V7-11: a test-only encrypted backend. It never ships in the product; it
// proves that a backend can decrypt bytes, map a private image, run
// initializers, expose a metadata region, resolve symbols and unmap after the
// grace period without ABIX knowing the format.
// ---------------------------------------------------------------------------
namespace {

constexpr uint32_t kEncryptedBackendId = 0X7F0E;
constexpr uint8_t kEncryptedMask = 0X5A;
constexpr char kEncryptedPlain[] = "ABIX-ENCRYPTED-IMAGE-v1";
constexpr size_t kEncryptedPlainSize = sizeof(kEncryptedPlain);

std::atomic<int> g_enc_open = 0;
std::atomic<int> g_enc_map = 0;
std::atomic<int> g_enc_init = 0;
std::atomic<int> g_enc_unmap = 0;
std::atomic<bool> g_enc_truncate = false;
uint8_t g_enc_key = kEncryptedMask;

struct EncryptedImage {
    std::vector<uint8_t> plain;
    bool mapped = false;
    bool initialized = false;
};

EncryptedImage *as_encrypted(abix_loader_image *image) { return reinterpret_cast<EncryptedImage *>(image); }

int encrypted_host_add(int a, int b) { return a + b; }

void reset_encrypted() {
    g_enc_open = 0;
    g_enc_map = 0;
    g_enc_init = 0;
    g_enc_unmap = 0;
    g_enc_truncate = false;
    g_enc_key = kEncryptedMask;
}

extern "C" abix_status encrypted_open(void *ctx, const char *, abix_loader_image **out) {
    if (out != nullptr) *out = nullptr;
    ++g_enc_open;
    const uint8_t key = ctx != nullptr ? *static_cast<const uint8_t *>(ctx) : kEncryptedMask;
    auto *image = new EncryptedImage;
    image->plain.resize(kEncryptedPlainSize);
    // Encode, then decrypt with the caller-provided key. A wrong key leaves a
    // different plaintext and must fail closed before the image is published.
    for (size_t i = 0; i < kEncryptedPlainSize; ++i) {
        image->plain[i] = static_cast<uint8_t>(kEncryptedPlain[i]) ^ kEncryptedMask;
        image->plain[i] ^= key;
    }
    if (g_enc_truncate) image->plain.resize(kEncryptedPlainSize / 2);
    if (image->plain.size() != kEncryptedPlainSize
        || memcmp(image->plain.data(), kEncryptedPlain, kEncryptedPlainSize) != 0) {
        delete image;
        return ABIX_ERROR_IMAGE_INVALID;
    }
    *out = reinterpret_cast<abix_loader_image *>(image);
    return ABIX_SUCCESS;
}

extern "C" abix_status encrypted_map(void *, abix_loader_image *image) {
    auto *state = as_encrypted(image);
    if (state == nullptr) return ABIX_ERROR_INVALID;
    state->mapped = true;
    ++g_enc_map;
    return ABIX_SUCCESS;
}

extern "C" abix_status encrypted_init(void *, abix_loader_image *image) {
    auto *state = as_encrypted(image);
    if (state == nullptr || !state->mapped) return ABIX_ERROR_INVALID;
    state->initialized = true;
    ++g_enc_init;
    return ABIX_SUCCESS;
}

extern "C" abix_status encrypted_unmap(void *, abix_loader_image *image) {
    auto *state = as_encrypted(image);
    if (state != nullptr) {
        delete state;
        ++g_enc_unmap;
    }
    return ABIX_SUCCESS;
}

extern "C" abix_status encrypted_symbol(void *, abix_loader_image *image, const char *name, void **fn) {
    if (fn != nullptr) *fn = nullptr;
    auto *state = as_encrypted(image);
    if (state == nullptr || !state->initialized || name == nullptr || fn == nullptr) return ABIX_ERROR_INVALID;
    if (strcmp(name, "enc_add") != 0) return ABIX_ERROR_NOT_FOUND;
    *fn = reinterpret_cast<void *>(&encrypted_host_add);
    return ABIX_SUCCESS;
}

extern "C" abix_status encrypted_metadata(void *, abix_loader_image *image, const uint8_t **data, size_t *len) {
    auto *state = as_encrypted(image);
    if (state == nullptr || data == nullptr || len == nullptr) return ABIX_ERROR_INVALID;
    *data = state->plain.data();
    *len = state->plain.size();
    return ABIX_SUCCESS;
}

bool ensure_encrypted_backend() {
    static const bool registered = [] {
        abix_loader_backend backend{};
        backend.abi_version = ABIX_LOADER_BACKEND_VERSION;
        backend.struct_size = sizeof(abix_loader_backend);
        backend.ctx = &g_enc_key;
        backend.open = encrypted_open;
        backend.map = encrypted_map;
        backend.run_initializers = encrypted_init;
        backend.unmap = encrypted_unmap;
        backend.symbol = encrypted_symbol;
        backend.metadata = encrypted_metadata;
        return abix_loader_registry_register_backend(abix_loader_registry_process(), kEncryptedBackendId, &backend)
            == ABIX_SUCCESS;
    }();
    return registered;
}

}   // namespace

UTest encrypted_backend{"encrypted backend decrypts, maps, resolves and unmaps", tag{"[dll][backend][encrypted]"}, [] {
                            expect(fatal(ensure_encrypted_backend()));
                            reset_encrypted();

                            LoadOptions options;
                            options.mode = LoadMode::RAW;
                            options.loader_id = kEncryptedBackendId;

                            Object lib;
                            expect(fatal(static_cast<bool>(lib.load("encrypted-image", options))));
                            expect(static_cast<bool>(g_enc_open == 1));
                            expect(static_cast<bool>(g_enc_map == 1));
                            expect(static_cast<bool>(g_enc_init == 1));

                            {
                                auto add = lib.resolve_raw<int(int, int)>("enc_add");
                                expect(fatal(static_cast<bool>(add)));
                                expect(static_cast<bool>(*add->call(2, 3) == 5));
                            }

                            const auto region = lib.metadata();
                            expect(fatal(static_cast<bool>(region.size == kEncryptedPlainSize)));
                            expect(static_cast<bool>(memcmp(region.data, kEncryptedPlain, kEncryptedPlainSize) == 0));

                            lib.set_reclaim_timeout_ms(5'000);
                            expect(fatal(static_cast<bool>(lib.unload())));
                            expect(static_cast<bool>(g_enc_unmap == 1));
                        }};

UTest encrypted_reload{"encrypted backend reloads and retires the old image", tag{"[dll][backend][encrypted]"}, [] {
                           expect(fatal(ensure_encrypted_backend()));
                           reset_encrypted();

                           LoadOptions options;
                           options.mode = LoadMode::RAW;
                           options.loader_id = kEncryptedBackendId;

                           Object lib;
                           expect(fatal(static_cast<bool>(lib.load("encrypted-image", options))));
                           lib.set_reclaim_timeout_ms(5'000);
                           expect(fatal(static_cast<bool>(lib.reload("encrypted-image"))));
                           expect(static_cast<bool>(g_enc_open == 2));
                           expect(static_cast<bool>(g_enc_init == 2));
                           expect(static_cast<bool>(g_enc_unmap == 1));
                           expect(static_cast<bool>(lib.metadata_available()));
                       }};

UTest encrypted_bad_key{
    "encrypted backend fails closed on a wrong key or truncation", tag{"[dll][backend][encrypted]"}, [] {
        expect(fatal(ensure_encrypted_backend()));
        reset_encrypted();
        g_enc_key = 0XFF;

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kEncryptedBackendId;

        Object wrong_key;
        expect(static_cast<bool>(wrong_key.load("encrypted-image", options) == CallError::IMAGE_INVALID));
        expect(static_cast<bool>(!wrong_key.is_loaded()));
        expect(static_cast<bool>(g_enc_unmap == 0));

        reset_encrypted();
        g_enc_truncate = true;
        Object truncated;
        expect(static_cast<bool>(truncated.load("encrypted-image", options) == CallError::IMAGE_INVALID));
        expect(static_cast<bool>(!truncated.is_loaded()));
    }};

// ---------------------------------------------------------------------------
// V7-07 integration: a backend that maps a standard image and exposes only
// `image_view`. ABIX's built-in ImageResolver supplies the symbols.
// ---------------------------------------------------------------------------
namespace {

constexpr uint32_t kMemoryBackendId = 0X7F0F;
std::atomic<int> g_memory_unmap = 0;

struct MemoryImage {
    std::vector<uint8_t> bytes;
    bool mapped = false;
};

void mem_put16(std::vector<uint8_t> &bytes, size_t offset, uint16_t value) {
    bytes[offset] = static_cast<uint8_t>(value & 0XFFU);
    bytes[offset + 1] = static_cast<uint8_t>((value >> 8) & 0XFFU);
}

void mem_put32(std::vector<uint8_t> &bytes, size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<uint8_t>((value >> (i * 8)) & 0XFFU);
}

void mem_put64(std::vector<uint8_t> &bytes, size_t offset, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<uint8_t>((value >> (i * 8)) & 0XFFU);
}

void mem_put_dynamic(std::vector<uint8_t> &bytes, size_t offset, int64_t tag, uint64_t value) {
    mem_put64(bytes, offset, static_cast<uint64_t>(tag));
    mem_put64(bytes, offset + 8, value);
}

// A minimal ELF64 mapped image with one exported symbol at RVA 0x600.
std::vector<uint8_t> make_memory_elf() {
    std::vector<uint8_t> bytes(0X2000, 0);
    bytes[0] = 0X7F;
    bytes[1] = 'E';
    bytes[2] = 'L';
    bytes[3] = 'F';
    bytes[4] = 2;
    bytes[5] = 1;
    bytes[6] = 1;
    mem_put16(bytes, 16, 3);
    mem_put16(bytes, 18, 0X3E);
    mem_put32(bytes, 20, 1);
    mem_put64(bytes, 32, 0X40);
    mem_put16(bytes, 54, 56);
    mem_put16(bytes, 56, 2);

    mem_put32(bytes, 0X40, 1);
    mem_put32(bytes, 0X44, 5);
    mem_put64(bytes, 0X60, 0X1000);
    mem_put64(bytes, 0X68, 0X1000);

    mem_put32(bytes, 0X78, 2);
    mem_put32(bytes, 0X7C, 6);
    mem_put64(bytes, 0X80, 0X200);
    mem_put64(bytes, 0X88, 0X200);
    mem_put64(bytes, 0X98, 0X50);
    mem_put64(bytes, 0XA0, 0X50);

    mem_put_dynamic(bytes, 0X200, 4, 0X300);
    mem_put_dynamic(bytes, 0X210, 5, 0X400);
    mem_put_dynamic(bytes, 0X220, 6, 0X500);
    mem_put_dynamic(bytes, 0X230, 10, 0X100);
    mem_put_dynamic(bytes, 0X240, 0, 0);

    mem_put32(bytes, 0X300, 1);
    mem_put32(bytes, 0X304, 2);
    mem_put32(bytes, 0X308, 1);

    const char name[] = "\0mem_target";
    for (size_t i = 0; i < sizeof(name); ++i)
        bytes[0X400 + i] = static_cast<uint8_t>(name[i]);

    mem_put32(bytes, 0X500 + 24, 1);
    bytes[0X500 + 24 + 4] = 0X12;
    mem_put16(bytes, 0X500 + 24 + 6, 1);
    mem_put64(bytes, 0X500 + 24 + 8, 0X600);
    return bytes;
}

extern "C" abix_status memory_open(void *, const char *, abix_loader_image **out) {
    if (out != nullptr) *out = nullptr;
    auto *image = new MemoryImage;
    image->bytes = make_memory_elf();
    *out = reinterpret_cast<abix_loader_image *>(image);
    return ABIX_SUCCESS;
}

extern "C" abix_status memory_map(void *, abix_loader_image *image) {
    auto *state = reinterpret_cast<MemoryImage *>(image);
    if (state == nullptr) return ABIX_ERROR_INVALID;
    state->mapped = true;
    return ABIX_SUCCESS;
}

extern "C" abix_status memory_unmap(void *, abix_loader_image *image) {
    auto *state = reinterpret_cast<MemoryImage *>(image);
    if (state != nullptr) {
        delete state;
        ++g_memory_unmap;
    }
    return ABIX_SUCCESS;
}

extern "C" abix_status memory_view(void *, abix_loader_image *image, const void **base, size_t *size) {
    auto *state = reinterpret_cast<MemoryImage *>(image);
    if (state == nullptr || base == nullptr || size == nullptr) return ABIX_ERROR_INVALID;
    *base = state->bytes.data();
    *size = state->bytes.size();
    return ABIX_SUCCESS;
}

bool ensure_memory_backend() {
    static const bool registered = [] {
        abix_loader_backend backend{};
        backend.abi_version = ABIX_LOADER_BACKEND_VERSION;
        backend.struct_size = sizeof(abix_loader_backend);
        backend.open = memory_open;
        backend.map = memory_map;
        backend.unmap = memory_unmap;
        backend.image_view = memory_view;
        return abix_loader_registry_register_backend(abix_loader_registry_process(), kMemoryBackendId, &backend)
            == ABIX_SUCCESS;
    }();
    return registered;
}

}   // namespace

UTest memory_backend_image_view{
    "backend image_view feeds the built-in ImageResolver", tag{"[dll][backend][image]"}, [] {
        expect(fatal(ensure_memory_backend()));
        g_memory_unmap = 0;

        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kMemoryBackendId;

        Object lib;
        expect(fatal(static_cast<bool>(lib.load("memory-image", options))));
        expect(static_cast<bool>(lib.find_symbol("mem_target") != nullptr));
        expect(static_cast<bool>(lib.find_symbol("definitely_missing") == nullptr));
        expect(static_cast<bool>(!lib.metadata_available()));

        lib.set_reclaim_timeout_ms(5'000);
        expect(fatal(static_cast<bool>(lib.unload())));
        expect(static_cast<bool>(g_memory_unmap == 1));
    }};

// ---------------------------------------------------------------------------
// V7-14: detached signature verification before open/decrypt.
// ---------------------------------------------------------------------------
namespace {

std::atomic<int> g_integrity_digest = 0;
std::atomic<int> g_integrity_verify = 0;
std::atomic<bool> g_integrity_digest_fail = false;
std::atomic<bool> g_integrity_verify_fail = false;
constexpr uint8_t kGoodSignature[] = {0XAA, 0XBB, 0XCC, 0XDD};

extern "C" abix_status integrity_digest(void *, const char *, uint8_t out[32]) {
    ++g_integrity_digest;
    if (out != nullptr) memset(out, 0X11, 32);
    return g_integrity_digest_fail ? ABIX_ERROR_INTEGRITY_FAILED : ABIX_SUCCESS;
}

extern "C" abix_status integrity_verify(void *, const uint8_t digest[32], const uint8_t *signature, size_t length) {
    ++g_integrity_verify;
    if (g_integrity_verify_fail || digest == nullptr || signature == nullptr) return ABIX_ERROR_INTEGRITY_FAILED;
    if (length != sizeof(kGoodSignature)) return ABIX_ERROR_INTEGRITY_FAILED;
    return memcmp(signature, kGoodSignature, sizeof(kGoodSignature)) == 0 ? ABIX_SUCCESS : ABIX_ERROR_INTEGRITY_FAILED;
}

abix_integrity_provider make_verifier() {
    abix_integrity_provider provider{};
    provider.abi_version = ABIX_INTEGRITY_PROVIDER_VERSION;
    provider.struct_size = sizeof(abix_integrity_provider);
    provider.artifact_digest = integrity_digest;
    provider.verify = integrity_verify;
    return provider;
}

void reset_integrity() {
    g_integrity_digest = 0;
    g_integrity_verify = 0;
    g_integrity_digest_fail = false;
    g_integrity_verify_fail = false;
}

}   // namespace

UTest integrity_before_open{"integrity verifies the artifact before the backend opens it", tag{"[dll][integrity]"}, [] {
                                expect(fatal(ensure_encrypted_backend()));
                                reset_encrypted();
                                reset_integrity();

                                auto provider = make_verifier();
                                LoadOptions options;
                                options.mode = LoadMode::RAW;
                                options.loader_id = kEncryptedBackendId;
                                options.integrity = reinterpret_cast<uintptr_t>(&provider);
                                options.signature = kGoodSignature;
                                options.signature_size = sizeof(kGoodSignature);

                                Object lib;
                                expect(fatal(static_cast<bool>(lib.load("encrypted-image", options))));
                                expect(static_cast<bool>(g_integrity_digest == 1));
                                expect(static_cast<bool>(g_integrity_verify == 1));
                                expect(static_cast<bool>(g_enc_open == 1));

                                lib.set_reclaim_timeout_ms(5'000);
                                expect(fatal(static_cast<bool>(lib.unload())));
                            }};

UTest integrity_failure_skips_open{
    "a bad signature never reaches the backend open", tag{"[dll][integrity][failure]"}, [] {
        expect(fatal(ensure_encrypted_backend()));
        reset_encrypted();
        reset_integrity();

        auto provider = make_verifier();
        const uint8_t bad_signature[] = {0X00, 0X00, 0X00, 0X00};
        LoadOptions options;
        options.mode = LoadMode::RAW;
        options.loader_id = kEncryptedBackendId;
        options.integrity = reinterpret_cast<uintptr_t>(&provider);
        options.signature = bad_signature;
        options.signature_size = sizeof(bad_signature);

        Object lib;
        expect(static_cast<bool>(lib.load("encrypted-image", options) == CallError::INTEGRITY_FAILED));
        expect(static_cast<bool>(!lib.is_loaded()));
        expect(static_cast<bool>(g_integrity_digest == 1));
        expect(static_cast<bool>(g_integrity_verify == 1));
        expect(static_cast<bool>(g_enc_open == 0));

        reset_encrypted();
        reset_integrity();
        g_integrity_digest_fail = true;
        Object digest_failure;
        expect(static_cast<bool>(digest_failure.load("encrypted-image", options) == CallError::INTEGRITY_FAILED));
        expect(static_cast<bool>(g_integrity_verify == 0));
        expect(static_cast<bool>(g_enc_open == 0));
    }};

UTest integrity_os_loader{"the built-in OS loader can use an integrity provider", tag{"[dll][integrity]"}, [] {
                              reset_integrity();
                              auto provider = make_verifier();
                              LoadOptions options;
                              options.mode = LoadMode::RAW;
                              options.integrity = reinterpret_cast<uintptr_t>(&provider);
                              options.signature = kGoodSignature;
                              options.signature_size = sizeof(kGoodSignature);

                              Object lib;
                              expect(fatal(static_cast<bool>(lib.load(dll_path("plain_c_dll").c_str(), options))));
                              expect(static_cast<bool>(g_integrity_digest == 1));
                              expect(static_cast<bool>(g_integrity_verify == 1));

                              lib.set_reclaim_timeout_ms(5'000);
                              expect(fatal(static_cast<bool>(lib.unload())));
                          }};
