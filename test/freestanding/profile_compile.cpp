// Compile-only guard for ABIX_RUNTIME_PROFILE=c. The target is an OBJECT
// library, so this translation unit is never linked; it only proves that the
// public C++ umbrella does not need std::mutex, std::condition_variable,
// std::unordered_map, std::chrono or std::string.
#include "SKL/ABIX/ABIX.h"
#include "SKL/ABIX/Binary/BinaryImage.h"

void abix_freestanding_profile_probe() noexcept {
    skl::abix::poly::ModuleTable table;
    (void)table.module_count();
    (void)table.capacity();

    skl::abix::dll::BoundFunction<int(int, int)> bound;
    (void)bound.valid();

    // The optional BinaryImage layer must also stay free of std::string /
    // std::vector / std::string_view; it uses MICS containers and Text.
    skl::abix::binary::BinaryImage image;
    skl::abix::binary::Text error;
    (void)image.find_region(".abix.metadata");
    (void)error.empty();
}
