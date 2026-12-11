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

import std.compat;
import skl.abix.metadata;
import skl.abix.model;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::UTest;

using skl::abix::metadata::FieldDescriptor;
using skl::abix::metadata::FunctionDescriptor;
using skl::abix::metadata::ModuleDescriptor;
using skl::abix::metadata::ParameterDescriptor;
using skl::abix::metadata::SymbolDescriptor;
using skl::abix::metadata::TypeDescriptor;
using skl::abix::metadata::view;

UTest lazy_view{
    "ModuleView exposes descriptor arrays without materialising them", [] {
        const FieldDescriptor fields[] = {
            {skl::abix::model::TypeId{1, 2}, 0, 0},
            {skl::abix::model::TypeId{3, 4}, 8, 0},
        };
        const TypeDescriptor types[] = {
            {fields, skl::abix::model::TypeId{1, 2}, skl::abix::model::LayoutHash{9, 10}, 0, 16, 8, 2},
        };
        const ParameterDescriptor parameters[] = {
            {skl::abix::model::TypeId{5, 6}, 0},
        };
        const FunctionDescriptor functions[] = {
            {parameters, skl::abix::model::SignatureHash{11, 12}, skl::abix::model::TypeId{13, 14}, 1, 0, 0},
        };
        const SymbolDescriptor symbols[] = {
            {1, 0}
        };
        const skl::abix::model::TypeDesc canonical_types[] = {};
        const skl::abix::model::TypeLayout canonical_layouts[] = {};
        const ModuleDescriptor module{
            "demo", "1.0", types, canonical_types, canonical_layouts, 1, 1, functions, symbols, 1};

        const auto module_view = view(module);
        expect(fatal(static_cast<bool>(module_view)));
        expect(fatal(static_cast<bool>(module_view.types().size() == 1)));
        expect(fatal(static_cast<bool>(module_view.types().data() == types)));
        expect(fatal(static_cast<bool>(module_view.fields(module_view.types()[0]).size() == 2)));
        expect(fatal(static_cast<bool>(module_view.fields(module_view.types()[0]).data() == fields)));
        expect(fatal(static_cast<bool>(module_view.functions().size() == 1)));
        expect(fatal(static_cast<bool>(module_view.parameters(module_view.functions()[0]).size() == 1)));
        expect(fatal(static_cast<bool>(module_view.symbols().size() == 1)));
        expect(fatal(static_cast<bool>(module_view.symbols().data() == symbols)));

        std::size_t type_count = 0;
        for (const auto &type : module_view.types()) {
            (void)type;
            ++type_count;
        }
        expect(static_cast<bool>(type_count == 1));

        const skl::abix::metadata::ModuleView empty;
        expect(static_cast<bool>(empty.empty()));
        expect(static_cast<bool>(empty.types().empty()));
    }};
