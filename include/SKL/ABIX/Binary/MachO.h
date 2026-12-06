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
#ifndef SKL_ABIX_BINARY_MACHO_H
#define SKL_ABIX_BINARY_MACHO_H

// Mach-O format probe. Parsing lives in `abix-binary`
// (src/SKL/ABIX/Binary/Binary.cpp).

#include "SKL/ABIX/Binary/BinaryImage.h"

namespace skl::abix::binary {

inline bool is_macho(const uint8_t *data, size_t size) noexcept {
    if (data == nullptr || size < 4) return false;
    const uint32_t magic = detail::read_u32(data, 0);
    return magic == 0xFEEDFACFu || magic == 0xFEEDFACEu;
}

}   // namespace skl::abix::binary

#endif   // SKL_ABIX_BINARY_MACHO_H
