#include "test_common.hpp"

#include "SKL/ABIX/CABI/InterfaceLifecycle.h"
#include "dlls/interface_plugin.h"

TEST_CASE("interface C ABI discovers, registers, leases and unregisters", "[interface][cabi]") {
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("interface_dll").c_str()));

    abix_module_control *control = abix_module_control_create();
    abix_interface_catalog *catalog = abix_interface_catalog_create();
    REQUIRE(control != nullptr);
    REQUIRE(catalog != nullptr);
    abix_module_control_set_name(control, "interface_dll");

    CHECK(abix_interface_lifecycle_version() == ABIX_INTERFACE_LIFECYCLE_VERSION);
    CHECK(abix_interface_catalog_module_capacity() == 64);
    CHECK(abix_interface_catalog_interface_capacity() == 512);

    REQUIRE(abix_module_discover(lib.module(), lib.module_path(), control, catalog) == ABIX_SUCCESS);
    CHECK(abix_interface_catalog_module_count(catalog) == 1);
    CHECK(abix_interface_catalog_interface_count(catalog) == 1);
    CHECK(abix_module_control_instance(control) != 0);

    const abix_interface_id id{interface_plugin::counter_interface.lo, interface_plugin::counter_interface.hi};
    abix_interface_binding binding{};
    REQUIRE(abix_interface_find(catalog, id, interface_plugin::counter_interface_version, &binding) == ABIX_SUCCESS);
    CHECK(binding.method_count == 1);
    CHECK(binding.methods != nullptr);
    CHECK(binding.module_instance == abix_module_control_instance(control));

    CHECK(abix_lease_count(control) == 0);
    REQUIRE(abix_lease_acquire(control) == ABIX_SUCCESS);
    CHECK(abix_lease_count(control) == 1);
    // Unloading while a lease is held is refused; the catalog entry stays.
    CHECK(abix_interface_unregister(catalog, abix_module_control_instance(control)) == ABIX_ERROR_BUSY);
    CHECK(abix_interface_catalog_module_count(catalog) == 1);
    REQUIRE(abix_lease_release(control) == ABIX_SUCCESS);
    CHECK(abix_lease_count(control) == 0);
    CHECK(abix_wait_idle(control, 100) == ABIX_SUCCESS);

    REQUIRE(abix_interface_unregister(catalog, abix_module_control_instance(control)) == ABIX_SUCCESS);
    CHECK(abix_interface_catalog_module_count(catalog) == 0);
    CHECK(abix_interface_find(catalog, id, 0, &binding) == ABIX_ERROR_NOT_FOUND);

    abix_interface_catalog_destroy(catalog);
    abix_module_control_destroy(control);
}
