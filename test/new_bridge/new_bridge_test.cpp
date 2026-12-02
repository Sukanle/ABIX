// Standalone probe for the opt-in operator new/delete bridge.
//
// The bridge is process-wide and the allocator table is set-once, so this test
// is one process and installs its allocator before touching operator new.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <cstdio>
#include <new>

#if defined(_WIN32)
#  include <malloc.h>
#endif

#include "SKL/ABIX/Util/Allocator.h"

namespace {

uint64_t g_allocations = 0;
uint64_t g_deallocations = 0;
uint64_t g_live = 0;
volatile uintptr_t g_sink = 0;   // keeps the allocation from being elided

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::printf("[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

void *allocate_aligned(size_t size, size_t align) noexcept {
    if (size == 0) size = 1;
    if (align < sizeof(void *)) align = sizeof(void *);
#if defined(_WIN32)
    return _aligned_malloc(size, align);
#else
    // __builtin_malloc stays available under -ffreestanding, where <stdlib.h>
    // does not declare malloc. Keep our own alignment header so the test's
    // allocator supports over-aligned operator new as well.
    void *raw = __builtin_malloc(size + align - 1 + sizeof(void *));
    if (raw == nullptr) return nullptr;
    const uintptr_t base = reinterpret_cast<uintptr_t>(raw) + sizeof(void *);
    const uintptr_t aligned = (base + (align - 1)) & ~static_cast<uintptr_t>(align - 1);
    reinterpret_cast<void **>(aligned)[-1] = raw;
    return reinterpret_cast<void *>(aligned);
#endif
}

void free_aligned(void *p) noexcept {
#if defined(_WIN32)
    if (p) _aligned_free(p);
#else
    if (p) __builtin_free(reinterpret_cast<void **>(p)[-1]);
#endif
}

void *bridge_allocate(void * /*context*/, size_t size, size_t align) noexcept {
    void *p = allocate_aligned(size, align);
    if (p != nullptr) {
        ++g_allocations;
        ++g_live;
    }
    return p;
}

void bridge_deallocate(void * /*context*/, void *p) noexcept {
    if (p == nullptr) return;
    ++g_deallocations;
    --g_live;
    free_aligned(p);
}

struct alignas(64) Aligned {
    uint64_t value = 0;
};

}   // namespace

int main() {
    abix_allocator allocator{};
    allocator.abi_version = ABIX_ALLOCATOR_ABI_VERSION;
    allocator.struct_size = sizeof(abix_allocator);
    allocator.allocate = &bridge_allocate;
    allocator.deallocate = &bridge_deallocate;

    const abix_allocator_result installed = ::abix_allocator_set(&allocator);
    CHECK(installed == ABIX_ALLOCATOR_OK);
    if (installed != ABIX_ALLOCATOR_OK) return 1;

    int *scalar = new int(42);
    g_sink = reinterpret_cast<uintptr_t>(scalar);
    CHECK(scalar != nullptr);
    CHECK(g_live == 1);
    CHECK(*scalar == 42);
    delete scalar;
    CHECK(g_live == 0);

    int *array = new int[4]{1, 2, 3, 4};
    g_sink = reinterpret_cast<uintptr_t>(array);
    CHECK(array != nullptr);
    CHECK(g_live == 1);
    CHECK(array[3] == 4);
    delete[] array;
    CHECK(g_live == 0);

#if !defined(ABIX_NEW_BRIDGE_FREESTANDING)
    // std::nothrow itself is a libstdc++ symbol; the freestanding smoke avoids
    // it while the normal test still covers the nothrow overloads.
    int *nothrow_value = new (std::nothrow) int(7);
    g_sink = reinterpret_cast<uintptr_t>(nothrow_value);
    CHECK(nothrow_value != nullptr);
    CHECK(g_live == 1);
    delete nothrow_value;
    CHECK(g_live == 0);
#endif

    Aligned *aligned = new Aligned{};
    g_sink = reinterpret_cast<uintptr_t>(aligned);
    CHECK(aligned != nullptr);
    CHECK(g_live == 1);
    CHECK((reinterpret_cast<uintptr_t>(aligned) & 63u) == 0);
    delete aligned;
    CHECK(g_live == 0);

    CHECK(g_allocations == g_deallocations);
    CHECK(g_live == 0);

    if (failures != 0) {
        std::printf("new bridge: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("new bridge: ok\n");
    return 0;
}
