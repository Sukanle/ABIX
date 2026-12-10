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

export module skl.abix.model:bootstrap;
import std.compat;
import skl.abix.conf;

export namespace skl::abix::model {

// These records intentionally use only fixed-width fields and a pointer to
// immutable metadata. They can be emitted into .rodata by a generator.
struct BootRecord {
    uint64_t type_hash;
    uint32_t size;
    uint32_t align;
    const void *metadata;
};

// Serialized form of a record. Pointers are deliberately excluded from the
// wire format; a loader resolves metadata from an artifact-local offset.
struct WireRecord {
    uint64_t type_hash;
    uint32_t size;
    uint32_t align;
};

using Consumer = void (*)(const BootRecord *, uint32_t, void *);

struct BootImage {
    const BootRecord *records;
    uint32_t count;
    uint32_t format_version;
    uint32_t byte_order;
    Consumer consume;
    void *context;
};

enum class BootStatus : uint32_t {
    OK = 0,
    INVALID_IMAGE,
    UNSUPPORTED_FORMAT,
    UNSUPPORTED_BYTE_ORDER,
};

static_assert(sizeof(WireRecord) == 16, "Bootstrap wire record layout changed");
static_assert(sizeof(BootRecord) == sizeof(void *) + 16, "Bootstrap in-process record layout changed");

constexpr bool valid_record(const BootRecord &record) noexcept {
    return record.type_hash != 0 && record.size != 0 && record.align != 0 && record.metadata != nullptr;
}

inline BootStatus abix_bootstrap(const BootImage &image) noexcept {
    if (image.format_version != BOOTSTRAP_FORMAT_VERSION) return BootStatus::UNSUPPORTED_FORMAT;
    if (image.byte_order != BOOTSTRAP_LITTLE_ENDIAN) return BootStatus::UNSUPPORTED_BYTE_ORDER;
    if (image.count != 0 && image.records == nullptr) return BootStatus::INVALID_IMAGE;
    if (image.consume == nullptr) return BootStatus::INVALID_IMAGE;
    for (uint32_t i = 0; i < image.count; ++i) {
        if (!valid_record(image.records[i])) return BootStatus::INVALID_IMAGE;
    }
    image.consume(image.records, image.count, image.context);
    return BootStatus::OK;
}

}   // namespace skl::abix::model
