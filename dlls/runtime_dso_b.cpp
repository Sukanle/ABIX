/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Runtime probe DSO B: same probes as A, built from a separate translation unit.

#include "SKL/ABIX/DLL/Export.h"
#include "SKL/ABIX/Interface/Lease.h"
#include "SKL/ABIX/Runtime/ModuleId.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Runtime/RuntimeABI.h"

extern "C" SKL_ABIX_DLL_EXPORT void *abix_test_runtime_domain_b(void) { return &skl::abix::rcu::Domain::instance(); }

extern "C" SKL_ABIX_DLL_EXPORT void *abix_test_runtime_pool_b(void) {
    return ::abix_runtime_slot_pool(::abix_runtime_process());
}

extern "C" SKL_ABIX_DLL_EXPORT uint64_t abix_test_runtime_next_id_b(void) {
    return skl::abix::poly::next_module_instance_id();
}
