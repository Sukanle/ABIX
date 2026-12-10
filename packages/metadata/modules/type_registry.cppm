/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

export module skl.abix.metadata:type.registry;
import std.compat;
import skl.abix.model;
import skl.abix.conf;
import skl.abix.utils;

export namespace skl::abix::metadata {

enum class RegisterStatus : uint32_t {
    OK = 0,
    INVALID_DESCRIPTOR,
    // Reserved for a caller that batches a single module: two records with
    // the same id inside one module are always a malformed module.
    DUPLICATE_TYPE,
    CAPACITY_EXCEEDED,
    // A compatible duplicate: the same TypeID was already registered with an
    // identical LayoutHash. Registration is a no-op and the type is shared.
    ALREADY_REGISTERED,
    // Boundary #1: the same TypeID maps to a different LayoutHash. The two
    // modules disagree about the physical ABI of one semantic type.
    LAYOUT_CONFLICT,
};

struct Bootstrap {
    const model::TypeDesc *desc;
    const model::TypeLayout *layout;
};

struct RegistryEntry {
    const model::TypeDesc *desc;
    const model::TypeLayout *layout;
    uint64_t bootstrap_hash;
};

template<size_t Capacity = METADATA_REGISTRY_CAPACITY>
class TypeRegistry {
public:
    static constexpr size_t capacity() noexcept { return Capacity; }
    using Entry = RegistryEntry;

    RegisterStatus register_type(
        const model::TypeDesc *desc, const model::TypeLayout *layout, uint64_t bootstrap_hash = 0) noexcept {
        if (!valid_descriptor(desc, layout)) return RegisterStatus::INVALID_DESCRIPTOR;
        // Cross-module validation: a shared TypeID is compatible only when it
        // carries the same layout. Compatible duplicates are deduplicated;
        // a layout mismatch is a hard ABI conflict.
        if (const Entry *existing = find_by_id(desc->id)) {
            return same_layout(existing->layout, layout) ? RegisterStatus::ALREADY_REGISTERED
                                                         : RegisterStatus::LAYOUT_CONFLICT;
        }
        if (_count == Capacity) return RegisterStatus::CAPACITY_EXCEEDED;
        _entries[_count++] = {desc, layout, bootstrap_hash};
        return RegisterStatus::OK;
    }

    const Entry *find_by_id(model::TypeId id) const noexcept {
        for (size_t i = 0; i < _count; ++i) {
            if (_entries[i].desc->id.lo == id.lo && _entries[i].desc->id.hi == id.hi) return &_entries[i];
        }
        return nullptr;
    }

    const Entry *at(size_t index) const noexcept { return index < _count ? &_entries[index] : nullptr; }

    size_t size() const noexcept { return _count; }

    // This is the intentionally hand-written Bootstrap Kernel: only its two
    // wire records live here. Runtime type metadata is supplied by generated
    // ModuleDescriptor objects registered through RuntimeRegistry instead.
    // It is initialization-time only and remains single-threaded.
    model::BootStatus bootstrap_self() noexcept {
        static const model::TypeDesc entry_desc{
            {0X524547454E545259ULL, 0x1},
            0, 0, 0
        };
        static const model::TypeLayout entry_layout{
            static_cast<uint32_t>(sizeof(RegistryEntry)), static_cast<uint32_t>(alignof(RegistryEntry)), 0, 0,
            {0x1, 0x1}
        };
        static const Bootstrap entry_metadata{&entry_desc, &entry_layout};

        static const model::TypeDesc metadata_desc{
            {0X424F4F5453545241ULL, 0x1},
            0, 0, 0
        };
        static const model::TypeLayout metadata_layout{
            static_cast<uint32_t>(sizeof(Bootstrap)), static_cast<uint32_t>(alignof(Bootstrap)), 0, 0, {0x2, 0x1}
        };
        static const Bootstrap metadata_metadata{&metadata_desc, &metadata_layout};

        const model::BootRecord records[] = {
            {0X524547454E545259ULL, sizeof(RegistryEntry), alignof(RegistryEntry),    &entry_metadata},
            {0X424F4F5453545241ULL,     sizeof(Bootstrap),     alignof(Bootstrap), &metadata_metadata},
        };
        const model::BootImage image{
            records, 2, BOOTSTRAP_FORMAT_VERSION, BOOTSTRAP_LITTLE_ENDIAN, consume_bootstrap, this};
        return model::abix_bootstrap(image);
    }

    static bool valid_descriptor(const model::TypeDesc *desc, const model::TypeLayout *layout) noexcept {
        if (!desc || !layout || (desc->id.lo == 0 && desc->id.hi == 0)) return false;
        if (layout->size == 0 || layout->align == 0) return false;
        return (layout->align & (layout->align - 1)) == 0;
    }

    // Two layouts describe the same physical ABI when their size, alignment
    // and LayoutHash agree. LayoutHash is the authoritative identity; size and
    // align are checked too so a forged/zero hash cannot silently match.
    static bool same_layout(const model::TypeLayout *lhs, const model::TypeLayout *rhs) noexcept {
        if (!lhs || !rhs) return false;
        return lhs->size == rhs->size && lhs->align == rhs->align && lhs->layout_hash == rhs->layout_hash;
    }

    static void consume_bootstrap(const model::BootRecord *records, uint32_t count, void *context) noexcept {
        auto *registry = static_cast<TypeRegistry *>(context);
        for (uint32_t i = 0; i < count; ++i) {
            const auto *metadata = static_cast<const Bootstrap *>(records[i].metadata);
            if (metadata) registry->register_type(metadata->desc, metadata->layout, records[i].type_hash);
        }
    }

private:
    Entry _entries[Capacity == 0 ? 1 : Capacity]{};
    size_t _count = 0;
};

}   // namespace skl::abix::metadata
