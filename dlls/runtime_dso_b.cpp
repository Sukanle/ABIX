/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// RT-01 probe: second hidden-visibility DSO, deliberately built from the same
// headers but a different translation unit.

#include "SKL/ABIX/DLL/Export.h"
#include "SKL/ABIX/Interface/Lease.h"
#include "SKL/ABIX/RCU/Domain.h"

extern "C" SKL_ABIX_DLL_EXPORT void *abix_test_runtime_domain_b(void) { return &skl::abix::rcu::Domain::instance(); }

extern "C" SKL_ABIX_DLL_EXPORT uint64_t abix_test_runtime_next_id_b(void) {
    return skl::abix::poly::next_module_instance_id();
}
