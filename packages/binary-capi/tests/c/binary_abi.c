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
#include <stdint.h>

#include <SKL/ABIX/CABI/Binary.h>

int main(void) {
    const uint8_t elf[] = {0x7F, 'E', 'L', 'F'};

    if (abix_binary_abi_version() == 0) return 1;
    if (!abix_binary_is_elf(elf, sizeof(elf))) return 2;
    if (abix_binary_is_pe(elf, sizeof(elf))) return 3;

    const abix_binary_parse_result result = abix_binary_parse(elf, sizeof(elf));
    if (result.image != NULL) return 4;
    if (result.error.data == NULL || result.error.size == 0) return 5;

    return 0;
}
