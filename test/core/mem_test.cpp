#include "test_common.hpp"

#include "SKL/ABIX/Util/Mem.h"

#include <stdint.h>

namespace {

struct Tracked {
    static int constructed;
    static int destroyed;

    Tracked() noexcept
        : value(7) {
        ++constructed;
    }
    ~Tracked() { ++destroyed; }

    int value;
};

int Tracked::constructed = 0;
int Tracked::destroyed = 0;

}   // namespace

TEST_CASE("39.mem array helpers replace new[]", "[mem]") {
    Tracked::constructed = 0;
    Tracked::destroyed = 0;

    Tracked *items = skl::abix::mem::create_array<Tracked>(3);
    REQUIRE(items != nullptr);
    CHECK(Tracked::constructed == 3);
    for (int i = 0; i < 3; ++i)
        CHECK(items[i].value == 7);

    skl::abix::mem::destroy_array(items, 3);
    CHECK(Tracked::destroyed == 3);

    CHECK(skl::abix::mem::create_array<Tracked>(0) == nullptr);
    skl::abix::mem::destroy_array<Tracked>(nullptr, 0);
}

TEST_CASE("40.mem array allocation rejects overflow", "[mem]") {
    CHECK(skl::abix::mem::alloc_array(SIZE_MAX, 2) == nullptr);
    CHECK(skl::abix::mem::alloc_array(2, SIZE_MAX) == nullptr);
}
