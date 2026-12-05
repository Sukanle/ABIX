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
#ifndef SKL_ABIX_CABI_CONFIG_H
#define SKL_ABIX_CABI_CONFIG_H

/*
 * Shared CABI spelling helpers.
 *
 * Every CABI header wraps its declarations in the same C-linkage bracket. The
 * macros keep that bracket out of each header and make the C11-only boundary
 * easy to audit: the only `extern "C"` text in the tree is here.
 */

#ifndef __cplusplus
#  if __STDC_VERSION__ < 202'311L
#    include <assert.h>
#  endif
#  define ABIX_CABI_EXTERN_BEGIN
#  define ABIX_CABI_EXTERN_END
#else
#  define ABIX_CABI_EXTERN_BEGIN extern "C" {
#  define ABIX_CABI_EXTERN_END }
#endif

#endif /* SKL_ABIX_CABI_CONFIG_H */
