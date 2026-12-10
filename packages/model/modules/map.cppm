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

export module skl.abix.model:map;
import std.compat;
import :abi;

export namespace skl::abix::model {

enum class Opcode : uint8_t {
    COPY_FIELD = 0,
    CONVERT_INT = 1,
    CONVERT_FLOAT = 2,
    DEFAULT_FIELD = 3,
    RENAME_FIELD = 4,
    SKIP_FIELD = 5,
    ADD_DEFAULT = 6,
    CALL_CONVERTER = 7,
};

struct Operation {
    Opcode opcode;
    uint8_t reserved[3];
    uint32_t source_field_index;
    uint32_t target_field_index;
    uint64_t auxiliary;
};

using Converter = bool (*)(const void *source, void *target, uint64_t auxiliary, void *context) noexcept;

enum class PlanStatus : uint32_t {
    OK = 0,
    INVALID_PLAN,
    INVALID_LAYOUT,
    INVALID_OPERATION,
    CONVERSION_FAILED,
};

template<size_t Capacity = 64>
class MapPlan {
public:
    MapPlan(model::MapInfo info, const Operation *operations, uint32_t operation_count) noexcept
        : _info(info)
        , _operations(operations)
        , _count(operation_count) {}

    PlanStatus apply(const model::TypeLayout &source_layout, const model::TypeLayout &target_layout,
        const model::Field *source_fields, const model::Field *target_fields, void *target, const void *source,
        Converter converter = nullptr, void *context = nullptr) const noexcept {
        if (!_operations || _count > Capacity || !target || !source) return PlanStatus::INVALID_PLAN;
        if (!valid_layout(source_layout, source_fields) || !valid_layout(target_layout, target_fields))
            return PlanStatus::INVALID_LAYOUT;

        for (uint32_t i = 0; i < _count; ++i) {
            const Operation &operation = _operations[i];
            switch (operation.opcode) {
                case Opcode::COPY_FIELD:
                case Opcode::RENAME_FIELD:
                    if (!valid_range(operation.source_field_index, source_layout, source_fields, operation.auxiliary)
                        || !valid_range(operation.target_field_index, target_layout, target_fields, operation.auxiliary)
                        || operation.auxiliary == 0)
                        return PlanStatus::INVALID_OPERATION;
                    memcpy(static_cast<char *>(target) + target_fields[operation.target_field_index].offset,
                        static_cast<const char *>(source) + source_fields[operation.source_field_index].offset,
                        static_cast<size_t>(operation.auxiliary));
                    break;
                case Opcode::DEFAULT_FIELD:
                case Opcode::ADD_DEFAULT:
                    if (!valid_range(operation.target_field_index, target_layout, target_fields, operation.auxiliary)
                        || operation.auxiliary == 0)
                        return PlanStatus::INVALID_OPERATION;
                    memset(static_cast<char *>(target) + target_fields[operation.target_field_index].offset, 0,
                        static_cast<size_t>(operation.auxiliary));
                    break;
                case Opcode::SKIP_FIELD:
                    if (!valid_field(operation.source_field_index, source_layout, source_fields))
                        return PlanStatus::INVALID_OPERATION;
                    break;
                case Opcode::CONVERT_INT:
                case Opcode::CONVERT_FLOAT:
                case Opcode::CALL_CONVERTER:
                    if (!converter
                        || !valid_field(operation.source_field_index, source_layout, source_fields)
                        || !valid_field(operation.target_field_index, target_layout, target_fields)
                        || !converter(
                            static_cast<const char *>(source) + source_fields[operation.source_field_index].offset,
                            static_cast<char *>(target) + target_fields[operation.target_field_index].offset,
                            operation.auxiliary, context))
                        return converter ? PlanStatus::CONVERSION_FAILED : PlanStatus::INVALID_OPERATION;
                    break;
                default: return PlanStatus::INVALID_OPERATION;
            }
        }
        return PlanStatus::OK;
    }

    const model::MapInfo &info() const noexcept { return _info; }
    uint32_t operation_count() const noexcept { return _count; }

private:
    static bool valid_layout(const model::TypeLayout &layout, const model::Field *fields) noexcept {
        return layout.size != 0
            && layout.align != 0
            && (layout.align & (layout.align - 1)) == 0
            && (layout.field_count == 0 || fields != nullptr);
    }

    static bool valid_field(uint32_t index, const model::TypeLayout &layout, const model::Field *fields) noexcept {
        return fields != nullptr && index < layout.field_count && fields[index].offset < layout.size;
    }

    static bool valid_range(
        uint32_t index, const model::TypeLayout &layout, const model::Field *fields, uint64_t bytes) noexcept {
        return valid_field(index, layout, fields)
            && bytes <= layout.size
            && fields[index].offset <= layout.size - bytes;
    }

    model::MapInfo _info;
    const Operation *_operations;
    uint32_t _count;
};

}   // namespace skl::abix::model
