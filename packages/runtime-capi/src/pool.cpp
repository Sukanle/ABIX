#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Runtime.h"

import skl.abix.runtime.capi.types;

namespace {
skl::abix::runtime::SlotPool process_pool;
}

extern "C" void *abix_runtime_slot_pool(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    return &process_pool;
}
