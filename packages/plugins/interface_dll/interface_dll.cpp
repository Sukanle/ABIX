module;
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.plugins_interface_dll_interface_dll;

import skl.abix;
import skl.mics.utils;

/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// A provider that implements one ABIX Interface and discovers it through the
// fixed entry `abix_module_query`. It keeps its object private: the adapter
// receives the opaque handle and the consumer never inspects the layout.

namespace interface_plugin {

inline constexpr skl::abix::poly::InterfaceId counter_interface{0X1F2E3D4CULL, 0X5A6B7C8DULL};
inline constexpr uint32_t counter_interface_version = 1;

struct Counter {
    int base;
};

static Counter g_counter{100};

static int counter_add(const void *self, int value) { return static_cast<const Counter *>(self)->base + value; }

static const skl::abix::poly::InterfaceMethod g_methods[] = {
    {{0XA1, 0XB2}, skl::abix::poly::interface_entry(&counter_add), 0, 0},
};
static const skl::abix::poly::InterfaceManifestEntry g_interfaces[] = {
    {counter_interface, counter_interface_version, 0, g_methods, 1, 0},
};
static const skl::abix::poly::ModuleManifest g_manifest = {
    skl::abix::MANIFEST_VERSION,
    1,
    0,
    1,
    g_interfaces,
    0,
    0,
    nullptr,
};

}   // namespace interface_plugin

SKL_ABIX_DEFINE_MODULE_QUERY(&interface_plugin::g_manifest)

// The provider's object handle. A consumer obtains it and passes it back to the
// interface adapter; it never interprets it.
extern "C" SKL_ABIX_DLL_EXPORT const void *interface_instance(void) { return &interface_plugin::g_counter; }

// A minimal ABIX table so the loader accepts the module; the interface itself is
// discovered through the fixed manifest entry, not the table.
SKL_ABIX_DEFINE_TABLE(SKL_ABIX_ENTRY("interface_instance", interface_instance))