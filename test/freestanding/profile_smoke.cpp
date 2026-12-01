// Runtime smoke for ABIX_RUNTIME_PROFILE=c. This executable deliberately avoids
// std::mutex / std::condition_variable / std::unordered_map / std::chrono and is
// linked with -nostdlib++ in the CMake target.
#include <stdio.h>

#include "SKL/ABIX/Interface/Lease.h"
#include "SKL/ABIX/Interface/Module.h"
#include "SKL/ABIX/Interface/ModuleTable.h"

using namespace skl::abix::poly;

namespace {

int failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            printf("[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

int pins = 0;
int unpins = 0;

bool pin_module(ModuleControl &) noexcept {
    ++pins;
    return true;
}

void unpin_module(ModuleControl &) noexcept { ++unpins; }

}   // namespace

int main() {
    ModuleControl control;
    control.pin = &pin_module;
    control.unpin = &unpin_module;

    CHECK(activate_module(control));
    {
        ModuleLease lease = acquire_lease(control);
        CHECK(lease.valid());
        CHECK(module_lease_count(control) == 1);
        CHECK(pins == 1);
    }
    CHECK(module_lease_count(control) == 0);
    CHECK(unpins == 1);
    CHECK(wait_for_idle_ms(control, 0));
    CHECK(begin_unload(control));
    CHECK(wait_for_idle(control));
    mark_unloaded(control);
    CHECK(module_state(control) == ModuleState::unloaded);

    ModuleTable table;
    ModuleControl second;
    second.pin = &pin_module;
    second.unpin = &unpin_module;
    CHECK(table.register_module(second) == ModuleStatus::ok);
    CHECK(table.module_count() == 1);
    {
        auto reservation = table.reserve(second.id);
        CHECK(static_cast<bool>(reservation));
        CHECK(table.unregister_module(second.id) == ModuleStatus::busy);
    }
    CHECK(table.unregister_module(second.id) == ModuleStatus::ok);
    CHECK(table.module_count() == 0);

    static InterfaceMethod methods[] = {
        InterfaceMethod{InterfaceMethodHash{1, 2}, 0, 0, 0},
    };
    static InterfaceManifestEntry entry{
        InterfaceId{3, 4},
        1,
        0,
        methods,
        1,
        0,
    };
    static ModuleManifest manifest{
        abix_manifest_version,
        1,
        0,
        1,
        &entry,
        0,
        0,
        nullptr,
    };
    CHECK(validate_manifest(&manifest) == ManifestStatus::ok);

    ModuleManifest bad = manifest;
    bad.manifest_version = abix_manifest_version + 1;
    CHECK(validate_manifest(&bad) == ManifestStatus::unsupported_version);

    bad = manifest;
    bad.interfaces = nullptr;
    CHECK(validate_manifest(&bad) == ManifestStatus::invalid_interface);

    if (failures != 0) {
        printf("freestanding smoke: %d failure(s)\n", failures);
        return 1;
    }
    printf("freestanding smoke: ok\n");
    return 0;
}
