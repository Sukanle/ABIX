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
#ifndef SKL_ABIX_CABI_STATUS_H
#define SKL_ABIX_CABI_STATUS_H

#include "SKL/ABIX/CABI/Config.h"

/*
 * The one C status enum shared by every ABIX C ABI surface.
 *
 * Values 0..5 are the original owner/lease contract. 0.7.0 appends the loader
 * diagnostics; existing values are never renumbered. A consumer must treat an
 * unknown value as a failure, not as success.
 */
ABIX_CABI_EXTERN_BEGIN

typedef enum abix_status {
    ABIX_SUCCESS = 0,
    ABIX_ERROR_INVALID = 1,
    ABIX_ERROR_NOT_FOUND = 2,
    ABIX_ERROR_STALE_HANDLE = 3,
    ABIX_ERROR_BUSY = 4,
    ABIX_ERROR_UNLOADING = 5,

    /* 0.7.0 loader diagnostics (append-only). */
    ABIX_ERROR_LOADER_MISSING = 6,
    ABIX_ERROR_LOADER_ABI_MISMATCH = 7,
    ABIX_ERROR_METADATA_UNAVAILABLE = 8,
    ABIX_ERROR_IMAGE_INVALID = 9,
    ABIX_ERROR_RESOLVER_MISSING = 10,
    ABIX_ERROR_INTEGRITY_FAILED = 11,
    ABIX_ERROR_OUT_OF_MEMORY = 12
} abix_status;

ABIX_CABI_EXTERN_END

static_assert(ABIX_SUCCESS == 0, "abix_status success value changed");
static_assert(ABIX_ERROR_UNLOADING == 5, "abix_status owner/lease values changed");
static_assert(ABIX_ERROR_LOADER_MISSING == 6, "abix_status loader values changed");
static_assert(ABIX_ERROR_INTEGRITY_FAILED == 11, "abix_status loader values changed");
static_assert(ABIX_ERROR_OUT_OF_MEMORY == 12, "abix_status loader values changed");

#endif   // SKL_ABIX_CABI_STATUS_H
