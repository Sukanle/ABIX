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
#ifndef SKL_ABIX_INTERFACE_REGISTRY_H
#define SKL_ABIX_INTERFACE_REGISTRY_H

#include <stddef.h>

#include "SKL/ABIX/Interface/Contract.h"
#include "SKL/ABIX/Error/Status.h"
#include "SKL/ABIX/Util/Atomic.h"

// Host-tunable interface capacities (CAP-01). These are explicit defaults, not
// hidden maxima: a host with a larger plugin set overrides them in its build.
#ifndef SKL_ABIX_INTERFACE_REGISTRY_CAPACITY
#  define SKL_ABIX_INTERFACE_REGISTRY_CAPACITY 256
#endif
#ifndef SKL_ABIX_INTERFACE_REF_METHODS
#  define SKL_ABIX_INTERFACE_REF_METHODS 64
#endif
#ifndef SKL_ABIX_MODULE_REGISTRY_CAPACITY
#  define SKL_ABIX_MODULE_REGISTRY_CAPACITY 64
#endif
#ifndef SKL_ABIX_MODULE_INTERFACE_CAPACITY
#  define SKL_ABIX_MODULE_INTERFACE_CAPACITY 512
#endif

namespace skl::abix::poly {

// Binding-time registry of interface implementations. Adding and resolving are
// setup work: a linear scan is fine because it never runs on the call path.
// Capacity is fixed and allocation-free, like the type Registry.
//
// `InterfaceCatalog` only borrows provider method tables: it has no
// inline method storage, so a borrowing host pays only for its entries. Use
// `OwningInterfaceCatalog` when the catalog must outlive the caller's table and
// must own a copied table; that choice is explicit so `add()`-only hosts do not
// pay for `Capacity * 4` unused method slots.
//
// Threading: neither type is internally synchronized. `add()` / `add_owned()`
// must be serialized by the caller, and no mutation may race a `find()`. Once
// the registry has been populated and is no longer mutated, concurrent `find()`
// calls are safe; the diagnostic lookup counter is a relaxed atomic so it does
// not introduce a data race on that read-only path.
template<size_t Capacity = SKL_ABIX_INTERFACE_REGISTRY_CAPACITY>
class InterfaceCatalog {
public:
    InterfaceCatalog() noexcept = default;
    InterfaceCatalog(const InterfaceCatalog &) = delete;
    InterfaceCatalog &operator=(const InterfaceCatalog &) = delete;

    static constexpr size_t capacity() noexcept { return Capacity; }
    // A borrowing catalog owns no method storage.
    static constexpr size_t method_capacity() noexcept { return 0; }

    Status add(const InterfaceImplementation &impl) noexcept {
        if (!valid_impl(impl)) return InterfaceStatus::invalid_table;
        // A repeated (concrete_type, interface_id, version) is a conflict, not a
        // silent overwrite: two providers claim the same binding.
        if (find_exact(impl.concrete_type, impl.interface_id, impl.version) != nullptr)
            return InterfaceStatus::duplicate_implementation;
        return append(impl);
    }

    // Resolve a binding. `version == 0` means "any version" and selects the
    // newest registered one; a non-zero version requires an exact match.
    const InterfaceImplementation *find(
        model::TypeId concrete_type, InterfaceId interface_id, uint32_t version = 0) const noexcept {
        util::inc_relaxed(&_lookups);
        if (version == 0) return find_newest(concrete_type, interface_id);
        return find_exact(concrete_type, interface_id, version);
    }

    // Newest registered version for (concrete_type, interface_id), or nullptr.
    const InterfaceImplementation *find_newest(model::TypeId concrete_type, InterfaceId interface_id) const noexcept {
        const InterfaceImplementation *best = nullptr;
        for (size_t i = 0; i < _count; ++i) {
            const auto &entry = _entries[i];
            if (entry.concrete_type != concrete_type || entry.interface_id != interface_id) continue;
            if (best == nullptr || entry.version >= best->version) best = &entry;
        }
        return best;
    }

    // Does any version of (concrete_type, interface_id) exist? Reports the
    // newest so a caller can distinguish "unknown interface" from "wrong
    // version" without a second full scan.
    bool available(model::TypeId concrete_type, InterfaceId interface_id, uint32_t &newest) const noexcept {
        const auto *entry = find_newest(concrete_type, interface_id);
        if (entry == nullptr) return false;
        newest = entry->version;
        return true;
    }

    size_t size() const noexcept { return _count; }
    const InterfaceImplementation *at(size_t index) const noexcept {
        return index < _count ? &_entries[index] : nullptr;
    }
    // Diagnostic only: how many find() calls this registry has served. Lets a
    // test prove that resolve-then-call performs exactly one lookup. The
    // counter is relaxed: it is not a synchronization or ordering primitive.
    size_t lookup_count() const noexcept { return util::load_relaxed(&_lookups); }

protected:
    static constexpr bool valid_impl(const InterfaceImplementation &impl) noexcept {
        return !(impl.interface_id == InterfaceId{}
                 || impl.concrete_type == model::TypeId{}
                 || (impl.method_count != 0 && impl.methods == nullptr));
    }

    // Append a validated, non-duplicate entry. The owning subclass calls this
    // after it has copied the method table.
    Status append(const InterfaceImplementation &impl) noexcept {
        if (_count == Capacity) return InterfaceStatus::capacity_exceeded;
        _entries[_count++] = impl;
        return InterfaceStatus::ok;
    }

    const InterfaceImplementation *find_exact(
        model::TypeId concrete_type, InterfaceId interface_id, uint32_t version) const noexcept {
        for (size_t i = 0; i < _count; ++i) {
            const auto &entry = _entries[i];
            if (entry.concrete_type == concrete_type && entry.interface_id == interface_id && entry.version == version)
                return &entry;
        }
        return nullptr;
    }

private:
    InterfaceImplementation _entries[Capacity == 0 ? 1 : Capacity]{};
    size_t _count = 0;
    mutable size_t _lookups = 0;
};

// Owning variant: `add_owned()` copies the provider's method table into inline
// storage that lives as long as the catalog. It derives from the borrowing
// catalog, so it can be passed anywhere an `InterfaceCatalog<Capacity>` is
// expected.
template<size_t Capacity = SKL_ABIX_INTERFACE_REGISTRY_CAPACITY, size_t MethodCapacity = Capacity * 4>
class OwningInterfaceCatalog : public InterfaceCatalog<Capacity> {
    static_assert(MethodCapacity > 0, "OwningInterfaceCatalog needs method storage");

public:
    static constexpr size_t method_capacity() noexcept { return MethodCapacity; }

    template<size_t MethodCount>
    Status add_owned(const InterfaceImplementation &impl, const InterfaceMethod (&methods)[MethodCount]) noexcept {
        if (impl.method_count > MethodCount) return InterfaceStatus::invalid_table;
        if (!this->valid_impl(impl)) return InterfaceStatus::invalid_table;
        if (this->find_exact(impl.concrete_type, impl.interface_id, impl.version) != nullptr)
            return InterfaceStatus::duplicate_implementation;
        if (this->size() == Capacity) return InterfaceStatus::capacity_exceeded;
        if (_method_count + impl.method_count > MethodCapacity) return InterfaceStatus::capacity_exceeded;

        InterfaceImplementation copy = impl;
        if (impl.method_count != 0) {
            memcpy(&_methods[_method_count], methods, sizeof(InterfaceMethod) * impl.method_count);
            copy.methods = &_methods[_method_count];
            _method_count += impl.method_count;
        }
        return this->append(copy);
    }

private:
    InterfaceMethod _methods[MethodCapacity]{};
    uint32_t _method_count = 0;
};

}   // namespace skl::abix::poly

#endif   // SKL_ABIX_INTERFACE_REGISTRY_H
