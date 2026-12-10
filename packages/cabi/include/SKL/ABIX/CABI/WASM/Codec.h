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
#ifndef SKL_ABIX_CABI_WASM_CODEC_H
#define SKL_ABIX_CABI_WASM_CODEC_H

#include "SKL/ABIX/CABI/Config.h"

/*
 * Canonical value codec for the ABIX WASM profile v1.
 *
 * The region has two logical parts:
 *   - fixed: parameters/fields in signature order, packed;
 *   - data:  UTF-8 bytes and span elements, in parameter order.
 *
 * `abix_wasm_writer` keeps those parts separate while the caller appends values
 * and patches dynamic headers in `abix_wasm_finish`, so a region with several
 * strings/spans still has all headers before all data.
 *
 * Everything here is static inline C11 and has no allocation, no host pointer in
 * the wire shape, no STL, no exceptions and no runtime dependency.
 */

#include <string.h>

#include "SKL/ABIX/CABI/WASM/ABI.h"

#define ABIX_WASM_MAX_DYNAMIC_FIELDS 64U

ABIX_CABI_EXTERN_BEGIN
static inline void abix_wasm_store_u32le(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)((value >> 8) & 0xFFU);
    p[2] = (uint8_t)((value >> 16) & 0xFFU);
    p[3] = (uint8_t)((value >> 24) & 0xFFU);
}

static inline void abix_wasm_store_u64le(uint8_t *p, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        p[i] = (uint8_t)((value >> (i * 8U)) & 0xFFU);
}

static inline uint32_t abix_wasm_load_u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t abix_wasm_load_u64le(const uint8_t *p) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i)
        value |= (uint64_t)p[i] << (i * 8U);
    return value;
}

// Strict UTF-8: rejects overlongs, surrogates, values above U+10FFFF and
// truncated sequences. Profile v1 accepts UTF-8 only.
static inline int abix_wasm_utf8_valid(const uint8_t *data, uint32_t size) {
    uint32_t i = 0;
    while (i < size) {
        const uint8_t c = data[i++];
        if (c < 0x80U) continue;
        if (c >= 0xC2U && c <= 0xDFU) {
            if (i >= size || (data[i] & 0xC0U) != 0x80U) return 0;
            ++i;
        } else if (c == 0xE0U) {
            if (i + 1U >= size || data[i] < 0xA0U || data[i] > 0xBFU || (data[i + 1U] & 0xC0U) != 0x80U) return 0;
            i += 2U;
        } else if ((c >= 0xE1U && c <= 0xECU) || (c >= 0xEEU && c <= 0xEFU)) {
            if (i + 1U >= size || (data[i] & 0xC0U) != 0x80U || (data[i + 1U] & 0xC0U) != 0x80U) return 0;
            i += 2U;
        } else if (c == 0xEDU) {
            if (i + 1U >= size || data[i] < 0x80U || data[i] > 0x9FU || (data[i + 1U] & 0xC0U) != 0x80U) return 0;
            i += 2U;
        } else if (c == 0xF0U) {
            if (i + 2U >= size
                || data[i] < 0x90U
                || data[i] > 0xBFU
                || (data[i + 1U] & 0xC0U) != 0x80U
                || (data[i + 2U] & 0xC0U) != 0x80U)
                return 0;
            i += 3U;
        } else if (c >= 0xF1U && c <= 0xF3U) {
            if (i + 2U >= size
                || (data[i] & 0xC0U) != 0x80U
                || (data[i + 1U] & 0xC0U) != 0x80U
                || (data[i + 2U] & 0xC0U) != 0x80U)
                return 0;
            i += 3U;
        } else if (c == 0xF4U) {
            if (i + 2U >= size
                || data[i] < 0x80U
                || data[i] > 0x8FU
                || (data[i + 1U] & 0xC0U) != 0x80U
                || (data[i + 2U] & 0xC0U) != 0x80U)
                return 0;
            i += 3U;
        } else {
            return 0;
        }
    }
    return 1;
}

typedef struct abix_wasm_dynamic_patch {
    uint32_t header_offset;
    uint32_t data_offset;
    uint32_t length;
} abix_wasm_dynamic_patch;

typedef struct abix_wasm_writer {
    uint8_t *fixed;
    size_t fixed_capacity;
    uint32_t fixed_size;
    uint8_t *data;
    size_t data_capacity;
    uint32_t data_size;
    abix_wasm_dynamic_patch patches[ABIX_WASM_MAX_DYNAMIC_FIELDS];
    uint32_t patch_count;
    abix_wasm_status status;
} abix_wasm_writer;

static inline void abix_wasm_writer_init(
    abix_wasm_writer *writer, uint8_t *fixed, size_t fixed_capacity, uint8_t *data, size_t data_capacity) {
    writer->fixed = fixed;
    writer->fixed_capacity = fixed_capacity;
    writer->fixed_size = 0;
    writer->data = data;
    writer->data_capacity = data_capacity;
    writer->data_size = 0;
    writer->patch_count = 0;
    writer->status = ABIX_WASM_OK;
}

static inline int abix_wasm_writer_ok(const abix_wasm_writer *writer) { return writer->status == ABIX_WASM_OK; }

static inline int abix_wasm_writer_reserve_fixed(abix_wasm_writer *writer, uint32_t size) {
    if (writer->status != ABIX_WASM_OK) return 0;
    if (writer->fixed_size > writer->fixed_capacity || size > writer->fixed_capacity - writer->fixed_size) {
        writer->status = ABIX_WASM_BUFFER_TOO_SMALL;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_writer_reserve_data(abix_wasm_writer *writer, uint32_t size) {
    if (writer->status != ABIX_WASM_OK) return 0;
    if (writer->data_size > writer->data_capacity || size > writer->data_capacity - writer->data_size) {
        writer->status = ABIX_WASM_BUFFER_TOO_SMALL;
        return 0;
    }
    return 1;
}

static inline uint8_t *abix_wasm_writer_fixed(abix_wasm_writer *writer, uint32_t size) {
    if (!abix_wasm_writer_reserve_fixed(writer, size)) return NULL;
    uint8_t *out = writer->fixed + writer->fixed_size;
    writer->fixed_size += size;
    return out;
}

static inline int abix_wasm_write_u32(abix_wasm_writer *writer, uint32_t value) {
    uint8_t *out = abix_wasm_writer_fixed(writer, 4U);
    if (out == NULL) return 0;
    abix_wasm_store_u32le(out, value);
    return 1;
}

static inline int abix_wasm_write_i32(abix_wasm_writer *writer, int32_t value) {
    return abix_wasm_write_u32(writer, (uint32_t)value);
}

static inline int abix_wasm_write_u64(abix_wasm_writer *writer, uint64_t value) {
    uint8_t *out = abix_wasm_writer_fixed(writer, 8U);
    if (out == NULL) return 0;
    abix_wasm_store_u64le(out, value);
    return 1;
}

static inline int abix_wasm_write_i64(abix_wasm_writer *writer, int64_t value) {
    return abix_wasm_write_u64(writer, (uint64_t)value);
}

static inline int abix_wasm_write_bool(abix_wasm_writer *writer, int value) {
    return abix_wasm_write_u32(writer, value != 0 ? 1U : 0U);
}

static inline int abix_wasm_write_f32(abix_wasm_writer *writer, float value) {
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return abix_wasm_write_u32(writer, bits);
}

static inline int abix_wasm_write_f64(abix_wasm_writer *writer, double value) {
    uint64_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return abix_wasm_write_u64(writer, bits);
}

static inline int abix_wasm_write_handle(abix_wasm_writer *writer, abix_wasm_handle handle) {
    if (handle.id == 0U) {
        writer->status = ABIX_WASM_INVALID_HANDLE;
        return 0;
    }
    return abix_wasm_write_u64(writer, handle.id);
}

static inline int abix_wasm_write_error(abix_wasm_writer *writer, abix_wasm_error error) {
    if (error.reserved != 0U) {
        writer->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 16U);
    if (out == NULL) return 0;
    abix_wasm_store_u64le(out, error.domain);
    abix_wasm_store_u32le(out + 8U, (uint32_t)error.value);
    abix_wasm_store_u32le(out + 12U, error.reserved);
    return 1;
}

static inline int abix_wasm_write_interface(abix_wasm_writer *writer, abix_wasm_interface value) {
    uint8_t *out = abix_wasm_writer_fixed(writer, 24U);
    if (out == NULL) return 0;
    abix_wasm_store_u64le(out, value.id_lo);
    abix_wasm_store_u64le(out + 8U, value.id_hi);
    abix_wasm_store_u32le(out + 16U, value.version);
    abix_wasm_store_u32le(out + 20U, value.slot);
    return 1;
}

static inline int abix_wasm_write_event(abix_wasm_writer *writer, abix_wasm_event value) {
    if (value.flags != 0U) {
        writer->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 16U);
    if (out == NULL) return 0;
    abix_wasm_store_u32le(out, value.event_id);
    abix_wasm_store_u32le(out + 4U, value.payload_offset);
    abix_wasm_store_u32le(out + 8U, value.payload_len);
    abix_wasm_store_u32le(out + 12U, value.flags);
    return 1;
}

static inline int abix_wasm_write_shared_span(abix_wasm_writer *writer, abix_wasm_shared_span value) {
    if ((value.flags & ~ABIX_WASM_SHARED_SPAN_FLAGS_MASK) != 0U) {
        writer->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 16U);
    if (out == NULL) return 0;
    abix_wasm_store_u32le(out, value.offset);
    abix_wasm_store_u32le(out + 4U, value.len);
    abix_wasm_store_u32le(out + 8U, value.flags);
    abix_wasm_store_u32le(out + 12U, value.generation);
    return 1;
}

static inline int abix_wasm_write_event_ex(abix_wasm_writer *writer, abix_wasm_event_ex value) {
    if (value.state > (uint32_t)ABIX_WASM_ASYNC_FAILED) {
        writer->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 32U);
    if (out == NULL) return 0;
    abix_wasm_store_u32le(out, value.event_id);
    abix_wasm_store_u32le(out + 4U, value.flags);
    abix_wasm_store_u64le(out + 8U, value.task_id);
    abix_wasm_store_u32le(out + 16U, value.state);
    abix_wasm_store_u32le(out + 20U, value.timeout_ms);
    abix_wasm_store_u32le(out + 24U, value.payload_offset);
    abix_wasm_store_u32le(out + 28U, value.payload_len);
    return 1;
}

static inline int abix_wasm_write_record_desc(abix_wasm_writer *writer, abix_wasm_record_desc value) {
    if (value.kind > (uint32_t)ABIX_WASM_RECORD_OPTIONAL) {
        writer->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 16U);
    if (out == NULL) return 0;
    abix_wasm_store_u32le(out, value.kind);
    abix_wasm_store_u32le(out + 4U, value.flags);
    abix_wasm_store_u32le(out + 8U, value.field_count);
    abix_wasm_store_u32le(out + 12U, value.element_size);
    return 1;
}

static inline int abix_wasm_write_async_token(abix_wasm_writer *writer, abix_wasm_async_token value) {
    if ((value.flags & ~ABIX_WASM_ASYNC_FLAGS_MASK) != 0U || value.reserved != 0U) {
        writer->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, 16U);
    if (out == NULL) return 0;
    abix_wasm_store_u64le(out, value.id);
    abix_wasm_store_u32le(out + 8U, value.flags);
    abix_wasm_store_u32le(out + 12U, value.reserved);
    return 1;
}

static inline int abix_wasm_write_async_completion(abix_wasm_writer *writer, abix_wasm_async_completion value) {
    if (value.state > (uint32_t)ABIX_WASM_ASYNC_FAILED) {
        writer->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    if ((value.state == (uint32_t)ABIX_WASM_ASYNC_FAILED) != (value.status != 0U)) {
        writer->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    if (value.payload_len == 0U && value.payload_offset != 0U) {
        writer->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    return abix_wasm_write_async_token(writer, value.token)
        && abix_wasm_write_u32(writer, value.state)
        && abix_wasm_write_u32(writer, value.status)
        && abix_wasm_write_u32(writer, value.payload_offset)
        && abix_wasm_write_u32(writer, value.payload_len);
}

static inline int abix_wasm_write_pod(abix_wasm_writer *writer, const void *bytes, uint32_t size) {
    if (size != 0U && bytes == NULL) {
        writer->status = ABIX_WASM_INVALID_ARGUMENT;
        return 0;
    }
    uint8_t *out = abix_wasm_writer_fixed(writer, size);
    if (out == NULL) return 0;
    if (size != 0U) memcpy(out, bytes, size);
    return 1;
}

static inline int abix_wasm_write_string(abix_wasm_writer *writer, const uint8_t *utf8, uint32_t len) {
    if (len != 0U && utf8 == NULL) {
        writer->status = ABIX_WASM_INVALID_ARGUMENT;
        return 0;
    }
    if (len != 0U && !abix_wasm_utf8_valid(utf8, len)) {
        writer->status = ABIX_WASM_INVALID_UTF8;
        return 0;
    }
    if (writer->patch_count >= ABIX_WASM_MAX_DYNAMIC_FIELDS) {
        writer->status = ABIX_WASM_TOO_MANY_DYNAMIC_FIELDS;
        return 0;
    }
    if (!abix_wasm_writer_reserve_fixed(writer, 16U) || !abix_wasm_writer_reserve_data(writer, len)) return 0;

    const uint32_t header_offset = writer->fixed_size;
    uint8_t *header = writer->fixed + header_offset;
    abix_wasm_store_u32le(header, 0U);
    abix_wasm_store_u32le(header + 4U, len);
    abix_wasm_store_u32le(header + 8U, ABIX_WASM_ENCODING_UTF8);
    abix_wasm_store_u32le(header + 12U, 0U);
    writer->fixed_size += 16U;

    const uint32_t data_offset = writer->data_size;
    if (len != 0U) memcpy(writer->data + data_offset, utf8, len);
    writer->data_size += len;

    abix_wasm_dynamic_patch *patch = &writer->patches[writer->patch_count++];
    patch->header_offset = header_offset;
    patch->data_offset = data_offset;
    patch->length = len;
    return 1;
}

static inline int abix_wasm_write_span(
    abix_wasm_writer *writer, const void *elements, uint32_t len, uint32_t element_size) {
    if (len != 0U && elements == NULL) {
        writer->status = ABIX_WASM_INVALID_ARGUMENT;
        return 0;
    }
    if (len != 0U && element_size == 0U) {
        writer->status = ABIX_WASM_INVALID_ARGUMENT;
        return 0;
    }
    uint64_t bytes64 = (uint64_t)len * (uint64_t)element_size;
    if (bytes64 > UINT32_MAX) {
        writer->status = ABIX_WASM_BUFFER_TOO_SMALL;
        return 0;
    }
    const uint32_t bytes = (uint32_t)bytes64;
    if (writer->patch_count >= ABIX_WASM_MAX_DYNAMIC_FIELDS) {
        writer->status = ABIX_WASM_TOO_MANY_DYNAMIC_FIELDS;
        return 0;
    }
    if (!abix_wasm_writer_reserve_fixed(writer, 8U) || !abix_wasm_writer_reserve_data(writer, bytes)) return 0;

    const uint32_t header_offset = writer->fixed_size;
    uint8_t *header = writer->fixed + header_offset;
    abix_wasm_store_u32le(header, 0U);
    abix_wasm_store_u32le(header + 4U, len);
    writer->fixed_size += 8U;

    const uint32_t data_offset = writer->data_size;
    if (bytes != 0U) memcpy(writer->data + data_offset, elements, bytes);
    writer->data_size += bytes;

    abix_wasm_dynamic_patch *patch = &writer->patches[writer->patch_count++];
    patch->header_offset = header_offset;
    patch->data_offset = data_offset;
    patch->length = bytes;
    return 1;
}

static inline uint32_t abix_wasm_writer_size(const abix_wasm_writer *writer) {
    return writer->fixed_size + writer->data_size;
}

static inline abix_wasm_status abix_wasm_finish(
    abix_wasm_writer *writer, uint8_t *out, size_t out_capacity, uint32_t *out_size) {
    if (writer->status != ABIX_WASM_OK) return writer->status;
    const uint32_t fixed_size = writer->fixed_size;
    const uint64_t total64 = (uint64_t)fixed_size + (uint64_t)writer->data_size;
    if (total64 > UINT32_MAX) return ABIX_WASM_BUFFER_TOO_SMALL;
    const uint32_t total = (uint32_t)total64;
    if (out == NULL || out_capacity < total) return ABIX_WASM_BUFFER_TOO_SMALL;

    for (uint32_t i = 0; i < writer->patch_count; ++i) {
        const abix_wasm_dynamic_patch *patch = &writer->patches[i];
        const uint32_t offset = patch->length == 0U ? 0U : fixed_size + patch->data_offset;
        abix_wasm_store_u32le(writer->fixed + patch->header_offset, offset);
    }

    if (fixed_size != 0U) memcpy(out, writer->fixed, fixed_size);
    if (writer->data_size != 0U) memcpy(out + fixed_size, writer->data, writer->data_size);
    if (out_size != NULL) *out_size = total;
    return ABIX_WASM_OK;
}

typedef struct abix_wasm_reader {
    const uint8_t *region;
    size_t size;
    uint32_t offset;
    abix_wasm_status status;
} abix_wasm_reader;

static inline void abix_wasm_reader_init(abix_wasm_reader *reader, const uint8_t *region, size_t size) {
    reader->region = region;
    reader->size = size;
    reader->offset = 0;
    reader->status = ABIX_WASM_OK;
}

static inline int abix_wasm_reader_take(abix_wasm_reader *reader, uint32_t size, const uint8_t **out) {
    if (reader->status != ABIX_WASM_OK) return 0;
    if (reader->offset > reader->size || size > reader->size - reader->offset) {
        reader->status = ABIX_WASM_TRUNCATED;
        return 0;
    }
    if (out != NULL) *out = reader->region + reader->offset;
    reader->offset += size;
    return 1;
}

static inline int abix_wasm_read_u32(abix_wasm_reader *reader, uint32_t *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 4U, &p)) return 0;
    *value = abix_wasm_load_u32le(p);
    return 1;
}

static inline int abix_wasm_read_i32(abix_wasm_reader *reader, int32_t *value) {
    uint32_t raw = 0;
    if (!abix_wasm_read_u32(reader, &raw)) return 0;
    *value = (int32_t)raw;
    return 1;
}

static inline int abix_wasm_read_u64(abix_wasm_reader *reader, uint64_t *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 8U, &p)) return 0;
    *value = abix_wasm_load_u64le(p);
    return 1;
}

static inline int abix_wasm_read_i64(abix_wasm_reader *reader, int64_t *value) {
    uint64_t raw = 0;
    if (!abix_wasm_read_u64(reader, &raw)) return 0;
    *value = (int64_t)raw;
    return 1;
}

static inline int abix_wasm_read_bool(abix_wasm_reader *reader, int *value) {
    uint32_t raw = 0;
    if (!abix_wasm_read_u32(reader, &raw)) return 0;
    if (raw > 1U) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    *value = (int)raw;
    return 1;
}

static inline int abix_wasm_read_f32(abix_wasm_reader *reader, float *value) {
    uint32_t bits = 0;
    if (!abix_wasm_read_u32(reader, &bits)) return 0;
    memcpy(value, &bits, sizeof(bits));
    return 1;
}

static inline int abix_wasm_read_f64(abix_wasm_reader *reader, double *value) {
    uint64_t bits = 0;
    if (!abix_wasm_read_u64(reader, &bits)) return 0;
    memcpy(value, &bits, sizeof(bits));
    return 1;
}

static inline int abix_wasm_read_handle(abix_wasm_reader *reader, abix_wasm_handle *handle) {
    if (!abix_wasm_read_u64(reader, &handle->id)) return 0;
    if (handle->id == 0U) {
        reader->status = ABIX_WASM_INVALID_HANDLE;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_error(abix_wasm_reader *reader, abix_wasm_error *error) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    error->domain = abix_wasm_load_u64le(p);
    error->value = (int32_t)abix_wasm_load_u32le(p + 8U);
    error->reserved = abix_wasm_load_u32le(p + 12U);
    if (error->reserved != 0U) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_interface(abix_wasm_reader *reader, abix_wasm_interface *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 24U, &p)) return 0;
    value->id_lo = abix_wasm_load_u64le(p);
    value->id_hi = abix_wasm_load_u64le(p + 8U);
    value->version = abix_wasm_load_u32le(p + 16U);
    value->slot = abix_wasm_load_u32le(p + 20U);
    return 1;
}

static inline int abix_wasm_read_event(abix_wasm_reader *reader, abix_wasm_event *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    value->event_id = abix_wasm_load_u32le(p);
    value->payload_offset = abix_wasm_load_u32le(p + 4U);
    value->payload_len = abix_wasm_load_u32le(p + 8U);
    value->flags = abix_wasm_load_u32le(p + 12U);
    if (value->flags != 0U) {
        reader->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    if (value->payload_len == 0U) {
        if (value->payload_offset != 0U) {
            reader->status = ABIX_WASM_INVALID_OFFSET;
            return 0;
        }
    } else if (value->payload_offset > reader->size || value->payload_len > reader->size - value->payload_offset) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_shared_span(abix_wasm_reader *reader, abix_wasm_shared_span *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    value->offset = abix_wasm_load_u32le(p);
    value->len = abix_wasm_load_u32le(p + 4U);
    value->flags = abix_wasm_load_u32le(p + 8U);
    value->generation = abix_wasm_load_u32le(p + 12U);
    if ((value->flags & ~ABIX_WASM_SHARED_SPAN_FLAGS_MASK) != 0U) {
        reader->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_event_ex(abix_wasm_reader *reader, abix_wasm_event_ex *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 32U, &p)) return 0;
    value->event_id = abix_wasm_load_u32le(p);
    value->flags = abix_wasm_load_u32le(p + 4U);
    value->task_id = abix_wasm_load_u64le(p + 8U);
    value->state = abix_wasm_load_u32le(p + 16U);
    value->timeout_ms = abix_wasm_load_u32le(p + 20U);
    value->payload_offset = abix_wasm_load_u32le(p + 24U);
    value->payload_len = abix_wasm_load_u32le(p + 28U);
    if (value->state > (uint32_t)ABIX_WASM_ASYNC_FAILED) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    if (value->payload_len == 0U) {
        if (value->payload_offset != 0U) {
            reader->status = ABIX_WASM_INVALID_OFFSET;
            return 0;
        }
    } else if (value->payload_offset > reader->size || value->payload_len > reader->size - value->payload_offset) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_record_desc(abix_wasm_reader *reader, abix_wasm_record_desc *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    value->kind = abix_wasm_load_u32le(p);
    value->flags = abix_wasm_load_u32le(p + 4U);
    value->field_count = abix_wasm_load_u32le(p + 8U);
    value->element_size = abix_wasm_load_u32le(p + 12U);
    if (value->kind > (uint32_t)ABIX_WASM_RECORD_OPTIONAL) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_async_token(abix_wasm_reader *reader, abix_wasm_async_token *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    value->id = abix_wasm_load_u64le(p);
    value->flags = abix_wasm_load_u32le(p + 8U);
    value->reserved = abix_wasm_load_u32le(p + 12U);
    if ((value->flags & ~ABIX_WASM_ASYNC_FLAGS_MASK) != 0U || value->reserved != 0U) {
        reader->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_async_completion(abix_wasm_reader *reader, abix_wasm_async_completion *value) {
    if (!abix_wasm_read_async_token(reader, &value->token)) return 0;
    if (!abix_wasm_read_u32(reader, &value->state)
        || !abix_wasm_read_u32(reader, &value->status)
        || !abix_wasm_read_u32(reader, &value->payload_offset)
        || !abix_wasm_read_u32(reader, &value->payload_len))
        return 0;
    if (value->state > (uint32_t)ABIX_WASM_ASYNC_FAILED) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    if ((value->state == (uint32_t)ABIX_WASM_ASYNC_FAILED) != (value->status != 0U)) {
        reader->status = ABIX_WASM_INVALID_VALUE;
        return 0;
    }
    if (value->payload_len == 0U) {
        if (value->payload_offset != 0U) {
            reader->status = ABIX_WASM_INVALID_OFFSET;
            return 0;
        }
    } else if (value->payload_offset > reader->size || value->payload_len > reader->size - value->payload_offset) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_pod(abix_wasm_reader *reader, void *out, uint32_t size) {
    if (size != 0U && out == NULL) {
        reader->status = ABIX_WASM_INVALID_ARGUMENT;
        return 0;
    }
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, size, &p)) return 0;
    if (size != 0U) memcpy(out, p, size);
    return 1;
}

static inline int abix_wasm_read_string(abix_wasm_reader *reader, abix_wasm_str *value) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 16U, &p)) return 0;
    value->offset = abix_wasm_load_u32le(p);
    value->len = abix_wasm_load_u32le(p + 4U);
    value->encoding = abix_wasm_load_u32le(p + 8U);
    value->flags = abix_wasm_load_u32le(p + 12U);

    if (value->encoding != ABIX_WASM_ENCODING_UTF8) {
        reader->status = ABIX_WASM_INVALID_ENCODING;
        return 0;
    }
    if (value->flags != 0U) {
        reader->status = ABIX_WASM_INVALID_FLAGS;
        return 0;
    }
    if (value->len == 0U) {
        if (value->offset != 0U) {
            reader->status = ABIX_WASM_INVALID_OFFSET;
            return 0;
        }
        return 1;
    }
    if (value->offset == 0U || value->offset > reader->size || value->len > reader->size - value->offset) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    if (!abix_wasm_utf8_valid(reader->region + value->offset, value->len)) {
        reader->status = ABIX_WASM_INVALID_UTF8;
        return 0;
    }
    return 1;
}

static inline int abix_wasm_read_span(abix_wasm_reader *reader, abix_wasm_span *value, uint32_t element_size) {
    const uint8_t *p = NULL;
    if (!abix_wasm_reader_take(reader, 8U, &p)) return 0;
    value->offset = abix_wasm_load_u32le(p);
    value->len = abix_wasm_load_u32le(p + 4U);

    if (value->len == 0U) {
        if (value->offset != 0U) {
            reader->status = ABIX_WASM_INVALID_OFFSET;
            return 0;
        }
        return 1;
    }
    if (element_size == 0U || value->offset == 0U || value->offset > reader->size) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    const uint64_t bytes = (uint64_t)value->len * (uint64_t)element_size;
    if (bytes > reader->size - value->offset) {
        reader->status = ABIX_WASM_INVALID_OFFSET;
        return 0;
    }
    return 1;
}

ABIX_CABI_EXTERN_END
#endif   // SKL_ABIX_CABI_WASM_CODEC_H
