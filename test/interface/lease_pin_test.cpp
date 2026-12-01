/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include "test_common.hpp"

#include "SKL/ABIX/Interface/Discovery.h"

namespace {

bool g_pin_reentry_allowed = true;
bool g_unpin_reentry_allowed = true;

bool reentrant_pin(skl::abix::poly::ModuleControl &control) {
    g_pin_reentry_allowed = skl::abix::poly::try_acquire_lease(control);
    return true;
}

void reentrant_unpin(skl::abix::poly::ModuleControl &control) {
    g_unpin_reentry_allowed = skl::abix::poly::try_acquire_lease(control);
}

}   // namespace

TEST_CASE("lease.reentrant_acquire_during_pin_and_unpin_fails_closed", "[lease][pin][reentrancy]") {
    skl::abix::poly::ModuleControl control;
    control.name = "reentrant-pin";
    control.pin = &reentrant_pin;
    control.unpin = &reentrant_unpin;
    REQUIRE(skl::abix::poly::activate_module(control));

    auto lease = skl::abix::poly::acquire_lease(control);
    REQUIRE(lease.valid());
    CHECK_FALSE(g_pin_reentry_allowed);
    CHECK(g_unpin_reentry_allowed);   // still true until unpin runs

    lease.release();
    CHECK_FALSE(g_unpin_reentry_allowed);
    CHECK(skl::abix::poly::module_lease_count(control) == 0);
}

#if defined(__linux__)
#  include <dlfcn.h>
#  include <unistd.h>

#  include <filesystem>

TEST_CASE("lease.pin_keeps_the_loaded_mapping_after_file_replacement", "[lease][pin][dso]") {
    namespace fs = std::filesystem;
    const fs::path source = dll_path("math_dll");
    const fs::path replacement = dll_path("version_dll");
    if (!fs::exists(source) || !fs::exists(replacement)) {
        WARN("math_dll/version_dll are missing, skip the pin replacement test");
        return;
    }

    const fs::path dir = fs::temp_directory_path() / ("abix-pin-" + std::to_string(::getpid()));
    const fs::path probe = dir / ("libpin_probe" + source.extension().string());
    std::error_code ec;
    fs::create_directories(dir, ec);
    REQUIRE_FALSE(ec);
    fs::copy_file(source, probe, fs::copy_options::overwrite_existing, ec);
    REQUIRE_FALSE(ec);

    skl::abix::dll::Object lib;
    REQUIRE(lib.load(probe.c_str()));
    void *original_table = lib.resolve("abi_get_table");
    REQUIRE(original_table != nullptr);

    skl::abix::poly::ModuleControl control;
    control.name = "pin-probe";
    skl::abix::poly::bind_module_platform(control, lib);
    REQUIRE(skl::abix::poly::activate_module(control));

    // Atomically replace what the path resolves to while the original mapping
    // is still loaded. A path-based re-dlopen would now observe version_dll.
    fs::remove(probe, ec);
    REQUIRE_FALSE(ec);
    fs::copy_file(replacement, probe, fs::copy_options::overwrite_existing, ec);
    REQUIRE_FALSE(ec);

    {
        auto lease = skl::abix::poly::acquire_lease(control);
        REQUIRE(lease.valid());
        REQUIRE(control.pin_state != nullptr);
        CHECK(dlsym(control.pin_state, "abi_get_table") == original_table);
    }

    CHECK(lib.unload());
    fs::remove(probe, ec);
    fs::remove(dir, ec);
}

#else

TEST_CASE("lease.pin_keeps_the_loaded_mapping_after_file_replacement", "[lease][pin][dso]") {
    WARN("file-replacement pin validation is Linux-only");
}

#endif
