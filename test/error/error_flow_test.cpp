#include "test_common.hpp"

#include "SKL/ABIX/Error/Mapping.h"

#include <string>

TEST_CASE("error_flow.load_reports_explicitly", "[error][dll]") {
    using skl::abix::dll::CallError;
    using skl::abix::dll::Object;

    Object lib;
    const std::string path = dll_path("math_dll");

    skl::abix::Status error{CallError::invalid};
    REQUIRE(lib.load(path.c_str(), error));
    CHECK(error == CallError::none);
    CHECK(lib.unload());

    error = CallError::none;
    CHECK(!lib.load("/nonexistent/abix/error_flow_test", error));
    CHECK(error == CallError::load_failed);
}

TEST_CASE("error_flow.reload_reports_explicitly", "[error][dll]") {
    using skl::abix::dll::CallError;
    using skl::abix::dll::Object;

    Object lib;
    const std::string path = dll_path("math_dll");
    skl::abix::Status error{CallError::invalid};

    REQUIRE(lib.load(path.c_str(), error));
    REQUIRE(error == CallError::none);

    REQUIRE(lib.reload(path.c_str(), error));
    CHECK(error == CallError::none);

    // A failed reload leaves the previous image in place.
    error = CallError::none;
    CHECK(!lib.reload("/nonexistent/abix/error_flow_test", error));
    CHECK(error == CallError::load_failed);
    CHECK(lib.is_loaded());
}

TEST_CASE("error_flow.resolve_reports_explicitly", "[error][dll]") {
    using skl::abix::dll::CallError;
    using skl::abix::dll::Function;
    using skl::abix::dll::Object;

    Object lib;
    const std::string path = dll_path("math_dll");
    skl::abix::Status error{CallError::invalid};
    REQUIRE(lib.load(path.c_str(), error));

    Function<int(int, int)> add;
    CHECK(add.try_resolve(lib, "add") == CallError::none);
    CHECK(add.valid());

    CHECK(add.try_resolve(lib, "missing") == CallError::not_found);
    CHECK(!add.valid());

    Function<double(double, double)> wrong_signature;
    CHECK(wrong_signature.try_resolve(lib, "add") == CallError::sig_mismatch);
    CHECK(!wrong_signature.valid());

    Function<int(int, int)> compat;
    CHECK(compat.resolve(lib, "missing") == CallError::not_found);
}

TEST_CASE("error_flow.unload_is_explicit_and_codes_survive", "[error][lifecycle]") {
    using namespace skl::abix;
    using skl::abix::dll::CallError;
    using skl::abix::dll::Function;
    using skl::abix::dll::Object;

    const ErrorCode saved = to_error_code(CallError::stale_handle);
    CHECK(saved.domain == call_domain);
    CHECK(saved.value == static_cast<int32_t>(CallError::stale_handle));
    CHECK(is_canonical(saved));
    CHECK(!is_success(saved));

    {
        Object lib;
        const std::string path = dll_path("math_dll");
        skl::abix::Status error{CallError::invalid};
        REQUIRE(lib.load(path.c_str(), error));
        REQUIRE(error == CallError::none);

        Function<int(int, int)> add;
        REQUIRE(add.try_resolve(lib, "add") == CallError::none);

        CHECK(!lib.unload(error));
        CHECK(error == CallError::stale_handle);

        // The handle keeps the module alive; the saved code is already independent
        // of it and stays comparable after the object goes away.
        CHECK(*add.call(2, 3) == 5);
    }

    CHECK(saved.domain == call_domain);
    CHECK(saved.value == static_cast<int32_t>(CallError::stale_handle));
    CHECK(is_canonical(saved));
    CHECK(!is_success(saved));
}
