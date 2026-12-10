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

export module skl.abix.interface:module.table;
import std.compat;
import skl.abix.error;
import :lease;
import :module.id;
import skl.abix.utils;

export namespace skl::abix::poly {

// Host-owned instance table with the host lock scoped so a loader hook never
// runs under it.
//
// The table mutex only protects the `instance id -> ModuleControl*` mapping and
// a per-entry in-flight count. A caller that needs the control outside the
// table takes a `Reservation`:
//
//     if (auto reservation = table.reserve(id)) {
//         if (!try_acquire_lease(*reservation.control())) return unloaded;
//         ...
//     }
//
// While the reservation is alive the entry cannot be erased, and
// `unregister_module` reports `busy` instead of removing a module whose
// acquire is still running. Because no host lock is held across
// `try_acquire_lease`, a pin/unpin hook that re-enters the host sees the lease
// state machine (`pinning` / `unpinning`) and fails closed instead of
// deadlocking on the host lock.
//
// `unregister_module` stays non-blocking: it begins the unload and reports
// `busy` while any lease, pin/unpin hook or in-flight reservation remains, so
// the caller can retry after in-flight work finishes.
//
// Storage is a fixed array, not std::unordered_map: the module set is bounded
// by MODULE_TABLE_CAPACITY, and this keeps the C/freestanding profile
// free of a container dependency.
class ModuleTable {
public:
    static constexpr size_t capacity() noexcept { return MODULE_TABLE_CAPACITY; }

    // Keeps one table entry alive for the duration of a lookup-then-call
    // sequence. Move-only; the destructor drops the in-flight reference.
    class Reservation {
    public:
        Reservation() noexcept = default;
        Reservation(const Reservation &) = delete;
        Reservation &operator=(const Reservation &) = delete;

        Reservation(Reservation &&other) noexcept { swap(other); }

        Reservation &operator=(Reservation &&other) noexcept {
            if (this != &other) {
                reset();
                swap(other);
            }
            return *this;
        }

        ~Reservation() { reset(); }

        [[nodiscard]] explicit operator bool() const noexcept { return _control != nullptr; }

        [[nodiscard]] ModuleControl *control() const noexcept { return _control; }

        [[nodiscard]] ModuleInstanceId id() const noexcept { return _id; }

        void reset() noexcept;

    private:
        friend class ModuleTable;
        Reservation(ModuleTable *table, ModuleInstanceId id, ModuleControl *control) noexcept
            : _table(table)
            , _id(id)
            , _control(control) {}

        void swap(Reservation &other) noexcept {
            ModuleTable *table = _table;
            _table = other._table;
            other._table = table;

            const ModuleInstanceId id = _id;
            _id = other._id;
            other._id = id;

            ModuleControl *control = _control;
            _control = other._control;
            other._control = control;
        }

        ModuleTable *_table = nullptr;
        ModuleInstanceId _id = INVALID_MODULE_INSTANCE;
        ModuleControl *_control = nullptr;
    };

    ModuleTable() = default;
    ~ModuleTable() = default;
    ModuleTable(const ModuleTable &) = delete;
    ModuleTable &operator=(const ModuleTable &) = delete;
    ModuleTable(ModuleTable &&) = delete;
    ModuleTable &operator=(ModuleTable &&) = delete;

    // Assigns an instance id when the control has none, moves it to `active`
    // and inserts it. Re-registering the same control is
    // `ModuleStatus::already_registered`; a duplicate id is
    // `ModuleStatus::invalid_id`.
    Status register_module(ModuleControl &control) noexcept {
        utils::LockGuard lock(_mutex);
        if (control.id == INVALID_MODULE_INSTANCE) control.id = next_module_instance_id();
        const Entry *existing = find(control.id);
        if (existing != nullptr)
            return existing->control == &control ? ModuleStatus::ALREADY_REGISTERED : ModuleStatus::INVALID_ID;
        if (_count == capacity()) return ModuleStatus::CAPACITY_EXCEEDED;
        if (!activate_module(control)) return ModuleStatus::INVALID_STATE;
        _entries[_count++] = Entry{control.id, &control, 0, true};
        return ModuleStatus::OK;
    }

    // Begins the unload and removes the module once it is quiescent. `busy`
    // means the module is now draining and the caller must retry.
    Status unregister_module(ModuleInstanceId id) noexcept {
        utils::LockGuard lock(_mutex);
        Entry *entry = find(id);
        if (entry == nullptr) return ModuleStatus::NOT_REGISTERED;
        ModuleControl &control = *entry->control;
        if (!begin_unload(control)) return ModuleStatus::INVALID_STATE;
        // A reservation means an acquire is between lookup and its lease
        // commit; the module is not quiescent yet even if no lease is visible.
        if (entry->in_flight != 0 || !module_is_idle(control)) return ModuleStatus::BUSY;
        mark_unloaded(control);
        remove(entry);
        return ModuleStatus::OK;
    }

    // Borrowed pointer for synchronous diagnostics and tests. The pointer is
    // valid until the module is unregistered; a caller that runs a loader hook
    // or holds the pointer across other host calls must `reserve` instead.
    [[nodiscard]] ModuleControl *find_module(ModuleInstanceId id) noexcept {
        utils::LockGuard lock(_mutex);
        const Entry *entry = find(id);
        return entry == nullptr ? nullptr : entry->control;
    }

    // Pins the entry so it cannot be unregistered until the reservation is
    // dropped. Returns an empty reservation for an unknown id.
    [[nodiscard]] Reservation reserve(ModuleInstanceId id) noexcept {
        utils::LockGuard lock(_mutex);
        Entry *entry = find(id);
        if (entry == nullptr) return Reservation();
        ++entry->in_flight;
        return Reservation(this, id, entry->control);
    }

    [[nodiscard]] uint32_t module_count() noexcept {
        utils::LockGuard lock(_mutex);
        return static_cast<uint32_t>(_count);
    }

private:
    friend class Reservation;

    struct Entry {
        ModuleInstanceId id = INVALID_MODULE_INSTANCE;
        ModuleControl *control = nullptr;
        uint32_t in_flight = 0;
        bool used = false;
    };

    Entry *find(ModuleInstanceId id) noexcept {
        for (size_t i = 0; i != _count; ++i) {
            if (_entries[i].used && _entries[i].id == id) return &_entries[i];
        }
        return nullptr;
    }
    const Entry *find(ModuleInstanceId id) const noexcept {
        for (size_t i = 0; i != _count; ++i) {
            if (_entries[i].used && _entries[i].id == id) return &_entries[i];
        }
        return nullptr;
    }

    void remove(Entry *entry) noexcept {
        Entry *last = &_entries[_count - 1];
        if (entry != last) *entry = *last;
        *last = Entry{};
        --_count;
    }

    void release_reservation(ModuleInstanceId id) noexcept {
        utils::LockGuard lock(_mutex);
        Entry *entry = find(id);
        if (entry != nullptr && entry->in_flight != 0) --entry->in_flight;
    }

    utils::Mutex _mutex;
    Entry _entries[MODULE_TABLE_CAPACITY == 0 ? 1 : MODULE_TABLE_CAPACITY]{};
    size_t _count = 0;
};

inline void ModuleTable::Reservation::reset() noexcept {
    if (_table == nullptr) return;
    _table->release_reservation(_id);
    _table = nullptr;
    _id = INVALID_MODULE_INSTANCE;
    _control = nullptr;
}

}   // namespace skl::abix::poly
