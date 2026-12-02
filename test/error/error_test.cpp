#include "test_common.hpp"

#include <string>
#include <thread>

TEST_CASE("error.call_error_strings_are_stable", "[error][dll]") {
    using skl::abix::dll::CallError;
    using skl::abix::dll::to_string;

    CHECK(std::string(to_string(CallError::none)) == "none");
    CHECK(std::string(to_string(CallError::not_loaded)) == "not_loaded");
    CHECK(std::string(to_string(CallError::not_found)) == "not_found");
    CHECK(std::string(to_string(CallError::sig_mismatch)) == "sig_mismatch");
    CHECK(std::string(to_string(CallError::version_mismatch)) == "version_mismatch");
    CHECK(std::string(to_string(CallError::stale_handle)) == "stale_handle");
    CHECK(std::string(to_string(CallError::table_changed)) == "table_changed");
    CHECK(std::string(to_string(CallError::invalid)) == "invalid");
    CHECK(std::string(to_string(CallError::load_failed)) == "load_failed");
    CHECK(std::string(to_string(CallError::unloading)) == "unloading");
    CHECK(std::string(to_string(CallError::lock_timeout)) == "lock_timeout");
    CHECK(std::string(to_string(static_cast<CallError>(255))) == "unknown");
}

TEST_CASE("error.status_strings_are_stable", "[error][interface]") {
    using skl::abix::poly::InterfaceStatus;
    using skl::abix::poly::ManifestStatus;
    using skl::abix::poly::ModuleStatus;

    CHECK(std::string(skl::abix::poly::to_string(InterfaceStatus::ok)) == "ok");
    CHECK(std::string(skl::abix::poly::to_string(InterfaceStatus::interface_not_found)) == "interface_not_found");
    CHECK(std::string(skl::abix::poly::to_string(InterfaceStatus::signature_mismatch)) == "signature_mismatch");
    CHECK(std::string(skl::abix::poly::to_string(static_cast<InterfaceStatus>(255))) == "unknown");

    CHECK(std::string(skl::abix::poly::to_string(ManifestStatus::ok)) == "ok");
    CHECK(std::string(skl::abix::poly::to_string(ManifestStatus::invalid_binding)) == "invalid_binding");
    CHECK(std::string(skl::abix::poly::to_string(ManifestStatus::too_many_methods)) == "too_many_methods");
    CHECK(std::string(skl::abix::poly::to_string(static_cast<ManifestStatus>(255))) == "unknown");

    CHECK(std::string(skl::abix::poly::to_string(ModuleStatus::ok)) == "ok");
    CHECK(std::string(skl::abix::poly::to_string(ModuleStatus::duplicate_interface)) == "duplicate_interface");
    CHECK(std::string(skl::abix::poly::to_string(ModuleStatus::busy)) == "busy");
    CHECK(std::string(skl::abix::poly::to_string(static_cast<ModuleStatus>(255))) == "unknown");
}
