#include "test_common.hpp"

#include "SKL/ABIX/DLL/DLL.h"

TEST_CASE("dll.options extensible layout round-trips through Control", "[dll][options]") {
    using namespace skl::abix;
    using dll::LoadOptions;
    using dll::Object;

    static_assert(ABIX_LOAD_OPTIONS_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "options ABI v0.1.0");

    LoadOptions options;
    CHECK(options.abi_version == ABIX_LOAD_OPTIONS_VERSION);
    CHECK(options.struct_size == 0);
    options.loader_id = 7;
    options.resolver = 0x1234;
    options.integrity = 0x5678;

    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str(), options));

    const LoadOptions snapshot = lib.load_options();
    CHECK(snapshot.abi_version == ABIX_LOAD_OPTIONS_VERSION);
    CHECK(snapshot.struct_size == static_cast<uint32_t>(sizeof(LoadOptions)));
    CHECK(snapshot.loader_id == 7);
    CHECK(snapshot.resolver == 0x1234);
    CHECK(snapshot.integrity == 0x5678);

    // reload() without explicit options inherits the stored snapshot.
    REQUIRE(lib.reload(dll_path("math_dll").c_str()));
    CHECK(lib.load_options().loader_id == 7);
}

TEST_CASE("dll.options unknown abi version fails closed", "[dll][options]") {
    using namespace skl::abix;
    using dll::LoadOptions;
    using dll::Object;

    LoadOptions options;
    options.abi_version = ABIX_LOAD_OPTIONS_VERSION + 1;

    Object lib;
    CHECK(lib.load(dll_path("math_dll").c_str(), options) == dll::CallError::invalid);
    CHECK_FALSE(lib.is_loaded());
}

TEST_CASE("dll.options a smaller struct_size fails closed", "[dll][options]") {
    using namespace skl::abix;
    using dll::LoadOptions;
    using dll::Object;

    LoadOptions options;
    options.struct_size = 4;

    Object lib;
    CHECK(lib.load(dll_path("math_dll").c_str(), options) == dll::CallError::invalid);
    CHECK_FALSE(lib.is_loaded());
}

TEST_CASE("dll.options an invalid mode fails closed", "[dll][options]") {
    using namespace skl::abix;
    using dll::LoadOptions;
    using dll::Object;

    LoadOptions options;
    options.mode = static_cast<dll::LoadMode>(9);

    Object lib;
    CHECK(lib.load(dll_path("math_dll").c_str(), options) == dll::CallError::invalid);
    CHECK_FALSE(lib.is_loaded());
}
