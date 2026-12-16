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
import skl.abix.plugin;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::plugin::DependencyInfo;
using skl::abix::plugin::GraphPlan;
using skl::abix::plugin::GraphRequest;
using skl::abix::plugin::ModuleDescriptor;
using skl::abix::plugin::PluginError;

namespace {

ModuleDescriptor module(std::string name, uint32_t major, uint32_t minor = 0, uint32_t patch = 0) {
    ModuleDescriptor descriptor;
    descriptor.name = std::move(name);
    descriptor.version = {major, minor, patch, 0};
    descriptor.path = descriptor.name + ".so";
    return descriptor;
}

DependencyInfo dependency(std::string name, uint32_t major, uint32_t flags = skl::abix::plugin::dep_required) {
    DependencyInfo info;
    info.name = std::move(name);
    info.minimum = {major, 0, 0, 0};
    info.maximum = {major, 0XFFFFFFFFU, 0XFFFFFFFFU, 0};
    info.flags = flags;
    return info;
}

}   // namespace

UTest graph_dependency_first{"graph resolves dependencies before dependents", tag{"[plugin][graph]"}, [] {
                                 auto leaf = module("leaf", 1);
                                 auto app = module("app", 1);
                                 app.dependencies.push_back(dependency("leaf", 1));

                                 GraphRequest request;
                                 request.available = {app, leaf};
                                 request.roots = {"app"};

                                 GraphPlan plan;
                                 expect(static_cast<bool>(skl::abix::plugin::resolve_graph(request, plan)
                                                          == skl::abix::plugin::PluginError::OK));
                                 expect(static_cast<bool>(plan.order.size() == 2));
                                 expect(static_cast<bool>(plan.order[0].name == "leaf"));
                                 expect(static_cast<bool>(plan.order[1].name == "app"));
                             }};

UTest graph_missing{"graph fails closed for a missing required dependency", tag{"[plugin][graph]"}, [] {
                        auto app = module("app", 1);
                        app.dependencies.push_back(dependency("missing", 1));

                        GraphRequest request;
                        request.available = {app};
                        request.roots = {"app"};

                        GraphPlan plan;
                        expect(static_cast<bool>(skl::abix::plugin::resolve_graph(request, plan)
                                                 == skl::abix::plugin::PluginError::DEPENDENCY_MISSING));
                    }};

UTest graph_optional{"graph skips a missing optional dependency", tag{"[plugin][graph]"}, [] {
                         auto app = module("app", 1);
                         app.dependencies.push_back(dependency("missing", 1, skl::abix::plugin::dep_optional));

                         GraphRequest request;
                         request.available = {app};
                         request.roots = {"app"};

                         GraphPlan plan;
                         expect(static_cast<bool>(
                             skl::abix::plugin::resolve_graph(request, plan) == skl::abix::plugin::PluginError::OK));
                         expect(static_cast<bool>(plan.order.size() == 1));
                         expect(static_cast<bool>(plan.warnings.size() == 1));
                     }};

UTest graph_cycle{"graph rejects a dependency cycle", tag{"[plugin][graph]"}, [] {
                      auto a = module("a", 1);
                      auto b = module("b", 1);
                      a.dependencies.push_back(dependency("b", 1));
                      b.dependencies.push_back(dependency("a", 1));

                      GraphRequest request;
                      request.available = {a, b};
                      request.roots = {"a"};

                      GraphPlan plan;
                      expect(static_cast<bool>(skl::abix::plugin::resolve_graph(request, plan)
                                               == skl::abix::plugin::PluginError::DEPENDENCY_CYCLE));
                  }};

UTest graph_version{"graph rejects an out-of-range version", tag{"[plugin][graph]"}, [] {
                        auto leaf = module("leaf", 1);
                        auto app = module("app", 1);
                        app.dependencies.push_back(dependency("leaf", 2));

                        GraphRequest request;
                        request.available = {app, leaf};
                        request.roots = {"app"};

                        GraphPlan plan;
                        expect(static_cast<bool>(skl::abix::plugin::resolve_graph(request, plan)
                                                 == skl::abix::plugin::PluginError::VERSION_MISMATCH));
                    }};

UTest graph_duplicate{"graph rejects duplicate name/version paths", tag{"[plugin][graph]"}, [] {
                          auto first = module("leaf", 1);
                          auto second = module("leaf", 1);
                          second.path = "other/leaf.so";

                          GraphRequest request;
                          request.available = {first, second};
                          request.roots = {"leaf"};

                          GraphPlan plan;
                          expect(static_cast<bool>(skl::abix::plugin::resolve_graph(request, plan)
                                                   == skl::abix::plugin::PluginError::DUPLICATE_MODULE));
                      }};

namespace {

const skl::abix::plugin::PluginManifest static_leaf_manifest{
    skl::abix::plugin::manifest_version,
    0,
    "static_leaf",
    {2, 1, 0, 0},
    nullptr,
    0,
    0,
    nullptr,
    nullptr,
    0,
    0,
};

const skl::abix::plugin::PluginManifest *static_leaf_query() { return &static_leaf_manifest; }

}   // namespace

UTest registry_descriptors{
    "static registry feeds the same graph resolver", tag{"[plugin][registry]"}, [] {
        skl::abix::plugin::StaticRegistry registry;
        const skl::abix::plugin::StaticModule module{"static_leaf", &static_leaf_query, nullptr, nullptr, 0};
        expect(static_cast<bool>(registry.add(&module) == skl::abix::plugin::PluginError::OK));
        expect(static_cast<bool>(registry.add(&module) == skl::abix::plugin::PluginError::DUPLICATE_MODULE));
        expect(static_cast<bool>(registry.find("static_leaf") == &module));

        std::vector<ModuleDescriptor> descriptors;
        expect(static_cast<bool>(registry.descriptors(descriptors) == skl::abix::plugin::PluginError::OK));
        expect(static_cast<bool>(descriptors.size() == 1));
        expect(static_cast<bool>(descriptors[0].name == "static_leaf"));
        expect(static_cast<bool>(descriptors[0].source == skl::abix::plugin::ModuleSource::STATIC_LINK));
        expect(static_cast<bool>(descriptors[0].version.major == 2));
    }};
