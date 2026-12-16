/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "SKL/ABIX/Plugin/Manifest.h"

static const abix_plugin_dependency dependencies[] = {
    {"leaf", {1, 0, 0, 0}, {1, 0, 0, 0}, {0, 0}, ABIX_DEP_REQUIRED, 0},
};

static const abix_plugin_manifest manifest = {
    ABIX_PLUGIN_MANIFEST_VERSION,
    0,
    "app",
    {1, 0, 0, 0},
    dependencies,
    1,
    0,
    NULL,
    NULL,
    0,
    0,
};

ABIX_DEFINE_PLUGIN_QUERY(&manifest)

ABIX_PLUGIN_API int app_value(void) { return 42; }
