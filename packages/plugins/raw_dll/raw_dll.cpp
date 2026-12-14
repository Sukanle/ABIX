module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugins_raw_dll_raw_dll;

import skl.abix;
import skl.mics.utils;
import skl.abix.runtime;

/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// A plain C-linkage shared library with no ABIX table. It is the raw-mode
// fixture: `Object::load(..., LoadOptions{LoadMode::raw})` must succeed and
// `resolve_raw` must make these symbols callable with only lifecycle checks.


extern "C" SKL_ABIX_DLL_EXPORT int raw_add(int a, int b) { return a + b; }
extern "C" SKL_ABIX_DLL_EXPORT int raw_mul(int a, int b) { return a * b; }
extern "C" SKL_ABIX_DLL_EXPORT const char *raw_name() { return "raw_dll"; }