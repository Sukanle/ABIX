module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugins_raw_bad_table_dll_raw_bad_table_dll;

import skl.abix;
import skl.mics.utils;
import skl.abix.runtime;

/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// A module that exports an ABIX table getter returning malformed metadata. It
// exists to prove that `automatic` fails closed instead of treating a broken
// contract as "no contract" and falling back to raw.


extern "C" SKL_ABIX_DLL_EXPORT int raw_bad_value() { return 7; }

extern "C" SKL_ABIX_DLL_EXPORT const skl::abix::runtime::Table *abi_get_table(void) {
    static const skl::abix::runtime::Table table{0U, 0U, 0U, 0U, nullptr};
    return &table;
}