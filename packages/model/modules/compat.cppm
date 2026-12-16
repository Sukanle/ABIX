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

export module skl.abix.model:compat;
import std.compat;
import skl.abix.utils;
import :abi;

export namespace skl::abix::model {

enum class CompatResult : uint32_t {
    IDENTICAL = 0,
    LAYOUT_COMPATIBLE,
    MAP_COMPATIBLE,
    INCOMPATIBLE,
};

// Distinct semantic digests, one canonical engine. Type identity lives in
// `canonical_type_id` (ABI.h); these functions cover the two meanings that must
// stay separate from it:
//
//   * `canonical_layout_hash` — structural layout compatibility (Canonical
//                               Layout Encoding v2). It deliberately excludes
//                               the nominal TypeID: the same TypeID can have
//                               different layouts on different targets, and two
//                               differently named types can share one layout.
//   * `abi_signature_hash`    — call ABI (return/parameter types plus calling
//                               convention/qualifiers). This is not method
//                               identity: `poly::method_signature` is the logical
//                               method identity and does not carry the calling
//                               convention.
inline constexpr uint64_t ABI_SIGNATURE_DOMAIN = 0X4142495349475F31ULL;   // "ABISIG_1"

// Canonical Layout Encoding v2 (CLE v2) — the versioned, structural byte
// encoding shared by ABIX and AMC (ABI-SPEC §11.2). For the same target ABI and
// layout facts, both implementations must produce the same bytes and the same
// hash, even when the source types have different names or spellings.
struct LayoutContext {
    uint32_t arch;
    uint32_t os;
    uint32_t abi;
    uint32_t compiler;
};

inline constexpr uint16_t CANONICAL_LAYOUT_VERSION = 2;
inline constexpr uint64_t canonical_layout_domain = 0X4C41594F55545632ULL;   // "LAYOUTV2"

// Structural layout facts for CLE v2. The nominal TypeID is deliberately not
// part of the encoding: a layout hash answers "what does this object look
// like in memory", not "what is this type called". `kind` and
// `primitive_abi` keep integer/float/pointer kinds distinct.
struct StructuralLayout {
    uint32_t kind;
    uint32_t primitive_abi;
    uint32_t size;
    uint32_t align;
    uint32_t array_count;
    uint32_t field_count;
};

// A field contributes its own structural layout hash, not its nominal TypeID.
// This makes nested records and cross-language pointer fields comparable.
struct StructuralField {
    skl::abix::utils::Hash128 layout_hash;
    uint32_t offset;
    uint32_t flags;
};

// Only ABI-relevant field flags enter the CLE: base/bitfield markers and the
// packed bit offset/width. Visibility and other source-level bits are excluded.
constexpr uint32_t canonical_layout_flags(uint32_t flags) noexcept { return flags & 0XFFFF0003U; }

struct LayoutByteSink {
    uint8_t *out;
    size_t capacity;
    size_t size;
    constexpr bool put(uint8_t byte) noexcept {
        if (size >= capacity) return false;
        out[size++] = byte;
        return true;
    }
    constexpr bool put_u16(uint16_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 8)) && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_u32(uint32_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 24))
            && put(static_cast<uint8_t>(value >> 16))
            && put(static_cast<uint8_t>(value >> 8))
            && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_u64(uint64_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 56))
            && put(static_cast<uint8_t>(value >> 48))
            && put(static_cast<uint8_t>(value >> 40))
            && put(static_cast<uint8_t>(value >> 32))
            && put(static_cast<uint8_t>(value >> 24))
            && put(static_cast<uint8_t>(value >> 16))
            && put(static_cast<uint8_t>(value >> 8))
            && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_hash(skl::abix::utils::Hash128 value) noexcept { return put_u64(value.lo) && put_u64(value.hi); }
};

struct LayoutHashSink {
    utils::CanonicalState state;
    constexpr bool put(uint8_t byte) noexcept {
        state = utils::canonical_hash_byte(state, byte);
        return true;
    }
    constexpr bool put_u16(uint16_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 8)) && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_u32(uint32_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 24))
            && put(static_cast<uint8_t>(value >> 16))
            && put(static_cast<uint8_t>(value >> 8))
            && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_u64(uint64_t value) noexcept {
        return put(static_cast<uint8_t>(value >> 56))
            && put(static_cast<uint8_t>(value >> 48))
            && put(static_cast<uint8_t>(value >> 40))
            && put(static_cast<uint8_t>(value >> 32))
            && put(static_cast<uint8_t>(value >> 24))
            && put(static_cast<uint8_t>(value >> 16))
            && put(static_cast<uint8_t>(value >> 8))
            && put(static_cast<uint8_t>(value));
    }
    constexpr bool put_hash(skl::abix::utils::Hash128 value) noexcept { return put_u64(value.lo) && put_u64(value.hi); }
};

template<typename Sink>
constexpr bool visit_canonical_layout(const LayoutContext &context, const model::StructuralLayout &layout,
    const model::StructuralField *fields, Sink &sink) noexcept {
    constexpr char magic[] = "ABIX-CLE";
    for (size_t i = 0; i < sizeof(magic) - 1; ++i)
        if (!sink.put(static_cast<uint8_t>(magic[i]))) return false;
    if (!sink.put_u16(CANONICAL_LAYOUT_VERSION)) return false;
    if (!sink.put_u32(context.arch)) return false;
    if (!sink.put_u32(context.os)) return false;
    if (!sink.put_u32(context.abi)) return false;
    if (!sink.put_u32(context.compiler)) return false;
    if (!sink.put_u32(layout.kind)) return false;
    if (!sink.put_u32(layout.primitive_abi)) return false;
    if (!sink.put_u32(layout.size)) return false;
    if (!sink.put_u32(layout.align)) return false;
    if (!sink.put_u32(layout.array_count)) return false;
    if (!sink.put_u32(layout.field_count)) return false;
    if (layout.field_count != 0 && fields == nullptr) return false;
    for (uint32_t i = 0; i < layout.field_count; ++i) {
        if (!sink.put_hash(fields[i].layout_hash)) return false;
        if (!sink.put_u32(fields[i].offset)) return false;
        if (!sink.put_u32(canonical_layout_flags(fields[i].flags))) return false;
    }
    return true;
}

// Encode CLE v2 into `out`. Returns the byte count, or 0 when the buffer is too
// small. Compare these bytes (not only the hash) when cross-checking AMC.
constexpr size_t encode_canonical_layout(const LayoutContext &context, const model::StructuralLayout &layout,
    const model::StructuralField *fields, uint8_t *out, size_t capacity) noexcept {
    LayoutByteSink sink{out, capacity, 0};
    return visit_canonical_layout(context, layout, fields, sink) ? sink.size : 0;
}

constexpr skl::abix::utils::Hash128 canonical_layout_hash(const LayoutContext &context,
    const model::StructuralLayout &layout, const model::StructuralField *fields = nullptr) noexcept {
    LayoutHashSink sink{utils::canonical_hash_begin(canonical_layout_domain)};
    if (!visit_canonical_layout(context, layout, fields, sink)) return {};
    return skl::abix::utils::Hash128{sink.state.lo, sink.state.hi};
}

constexpr skl::abix::utils::Hash128 abi_signature_hash(model::TypeId return_type, const model::TypeId *parameters,
    size_t parameter_count, uint32_t calling_convention, uint32_t qualifiers = 0) noexcept {
    utils::CanonicalState state = utils::canonical_hash_begin(ABI_SIGNATURE_DOMAIN);
    state = utils::canonical_hash_u64_be(state, return_type.lo);
    state = utils::canonical_hash_u64_be(state, return_type.hi);
    state = utils::canonical_hash_u64_be(state, static_cast<uint64_t>(parameter_count));
    for (size_t i = 0; parameters && i < parameter_count; ++i) {
        state = utils::canonical_hash_u64_be(state, parameters[i].lo);
        state = utils::canonical_hash_u64_be(state, parameters[i].hi);
    }
    state = utils::canonical_hash_u32_be(state, calling_convention);
    state = utils::canonical_hash_u32_be(state, qualifiers);
    return skl::abix::utils::Hash128{state.lo, state.hi};
}

constexpr bool same_hash(skl::abix::utils::Hash128 lhs, skl::abix::utils::Hash128 rhs) noexcept {
    return lhs.lo == rhs.lo && lhs.hi == rhs.hi;
}

constexpr CompatResult compare(model::TypeId source_id, const model::TypeLayout &source, model::TypeId target_id,
    const model::TypeLayout &target, bool has_map = false) noexcept {
    if (same_hash(source_id, target_id) && same_hash(source.layout_hash, target.layout_hash))
        return CompatResult::IDENTICAL;
    if (same_hash(source.layout_hash, target.layout_hash)) return CompatResult::LAYOUT_COMPATIBLE;
    return has_map ? CompatResult::MAP_COMPATIBLE : CompatResult::INCOMPATIBLE;
}

}   // namespace skl::abix::model
