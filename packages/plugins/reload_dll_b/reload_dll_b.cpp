module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugins_reload_dll_b_reload_dll_b;

import skl.abix;
import skl.mics.utils;

// reload_dll_b.cpp - Hot-Reload simulation (new version)

extern "C" int get_version() { return 2; }
extern "C" int helper(int v) { return v + 200; }

// clang-format off
SKL_ABIX_DEFINE_TABLE(
    SKL_ABIX_ENTRY("get_version", get_version),
    SKL_ABIX_ENTRY("helper", helper),
)
// clang-format on