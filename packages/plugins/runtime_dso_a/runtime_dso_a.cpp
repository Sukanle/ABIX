module;
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.plugins_runtime_dso_a_runtime_dso_a;

import skl.abix;
import skl.mics.utils;
import skl.abix.runtime;
import skl.abix.interface;

/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Runtime probe DSO A: reports the process-wide RCU domain, pool and module
// counter.


extern "C" SKL_ABIX_DLL_EXPORT void *abix_test_runtime_domain_a(void) {
    return ::abix_runtime_domain_handle(::abix_runtime_process());
}

extern "C" SKL_ABIX_DLL_EXPORT void *abix_test_runtime_pool_a(void) {
    return ::abix_runtime_slot_pool(::abix_runtime_process());
}

extern "C" SKL_ABIX_DLL_EXPORT uint64_t abix_test_runtime_next_id_a(void) {
    return skl::abix::poly::next_module_instance_id();
}