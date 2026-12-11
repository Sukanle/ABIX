module;
#include "SKL/ABIX/CABI/Runtime.h"

export module abix.test.rcu_layout_mismatch;

// Test-only layout probe: report a 1024-reader table while this consumer's
// compile-time config still says 4096. The mismatch test does not need a second
// copy of the RCU engine, only the versioned layout record.
extern "C" ABIX_RUNTIME_API const abix_rcu_layout *abix_runtime_rcu_layout(void) {
    static const abix_rcu_layout layout{
        ABIX_RUNTIME_RCU_LAYOUT_VERSION,
        1'024U,
        64U,
        16U,
        8U,
        8U,
    };
    return &layout;
}
