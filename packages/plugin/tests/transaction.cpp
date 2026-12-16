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
import abix.test.support;
import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::plugin::GraphRequest;
using skl::abix::plugin::PluginGraph;

namespace {

std::vector<std::string> fixture_paths() {
    return {abix::test::dll_path("plugin_leaf"), abix::test::dll_path("plugin_app")};
}

GraphRequest app_request() {
    GraphRequest request;
    request.roots = {"app"};
    return request;
}

}   // namespace

UTest transaction_load{"plugin graph loads dependencies then the root", tag{"[plugin][transaction]"}, [] {
                           PluginGraph graph;
                           const auto status = graph.load(app_request(), fixture_paths());
                           expect(fatal(static_cast<bool>(status)));

                           const auto snapshot = graph.snapshot();
                           expect(fatal(static_cast<bool>(snapshot != nullptr)));
                           expect(static_cast<bool>(snapshot->generation == 1));
                           expect(static_cast<bool>(snapshot->nodes.size() == 2));
                           expect(static_cast<bool>(snapshot->nodes[0].state->name == "leaf"));
                           expect(static_cast<bool>(snapshot->nodes[1].state->name == "app"));

                           const auto leaf = graph.node("leaf");
                           const auto app = graph.node("app");
                           expect(fatal(static_cast<bool>(leaf && leaf->object)));
                           expect(fatal(static_cast<bool>(app && app->object)));
                           expect(static_cast<bool>(leaf->symbol("leaf_value") != nullptr));
                           expect(static_cast<bool>(app->symbol("app_value") != nullptr));
                       }};

UTest transaction_reload_reuses{"transactional reload reuses an unchanged node", tag{"[plugin][transaction]"}, [] {
                                    PluginGraph graph;
                                    expect(fatal(static_cast<bool>(graph.load(app_request(), fixture_paths()))));
                                    auto before = graph.snapshot();
                                    auto before_app = before->find("app");
                                    expect(fatal(static_cast<bool>(before_app)));

                                    expect(fatal(static_cast<bool>(graph.reload())));
                                    const auto after = graph.snapshot();
                                    expect(static_cast<bool>(after->generation == before->generation + 1));
                                    expect(static_cast<bool>(after->reused("app")));
                                    expect(static_cast<bool>(after->reused("leaf")));
                                    expect(static_cast<bool>(after->find("app") == before_app));
                                    expect(static_cast<bool>(before_app->symbol("app_value") != nullptr));
                                }};

UTest transaction_failure{"a failed prepare leaves the old graph untouched", tag{"[plugin][transaction]"}, [] {
                              PluginGraph graph;
                              expect(fatal(static_cast<bool>(graph.load(app_request(), fixture_paths()))));
                              const auto before = graph.snapshot();

                              PluginGraph broken;
                              const auto missing = broken.load(app_request(), {abix::test::dll_path("plugin_app")});
                              expect(static_cast<bool>(!missing));
                              expect(static_cast<bool>(broken.snapshot() == nullptr));

                              // The healthy graph is independent and still generation 1.
                              expect(static_cast<bool>(graph.generation() == 1));
                              expect(static_cast<bool>(graph.snapshot() == before));
                          }};

UTest transaction_manifest{"plugin query exposes name and dependency metadata", tag{"[plugin][transaction]"}, [] {
                               PluginGraph graph;
                               expect(fatal(static_cast<bool>(graph.load(app_request(), fixture_paths()))));
                               const auto app = graph.node("app");
                               expect(fatal(static_cast<bool>(app != nullptr)));
                               expect(static_cast<bool>(app->manifest != nullptr));
                               expect(static_cast<bool>(app->manifest->dependency_count == 1));
                               expect(static_cast<bool>(strcmp(app->manifest->name, "app") == 0));
                               expect(static_cast<bool>(strcmp(app->manifest->dependencies[0].name, "leaf") == 0));
                           }};

namespace {

const skl::abix::plugin::PluginManifest static_leaf_manifest{
    skl::abix::plugin::manifest_version,
    0,
    "static_leaf",
    {1, 0, 0, 0},
    nullptr,
    0,
    0,
    nullptr,
    nullptr,
    0,
    0,
};

const skl::abix::plugin::PluginManifest *static_leaf_query() { return &static_leaf_manifest; }
int static_leaf_value() { return 7; }

}   // namespace

UTest transaction_static{
    "static modules resolve through the same graph", tag{"[plugin][transaction]"}, [] {
        const skl::abix::plugin::StaticSymbol symbols[] = {
            {"static_value", reinterpret_cast<uintptr_t>(&static_leaf_value)},
        };
        const skl::abix::plugin::StaticModule module{"static_leaf", &static_leaf_query, nullptr, symbols, 1};

        PluginGraph graph;
        expect(static_cast<bool>(graph.static_registry().add(&module) == skl::abix::plugin::PluginError::OK));
        GraphRequest request;
        request.roots = {"static_leaf"};
        expect(fatal(static_cast<bool>(graph.load(request))));

        const auto node = graph.node("static_leaf");
        expect(fatal(static_cast<bool>(node)));
        expect(static_cast<bool>(node->object == nullptr));
        auto *value = reinterpret_cast<int (*)()>(node->symbol("static_value"));
        expect(fatal(static_cast<bool>(value != nullptr)));
        expect(static_cast<bool>(value() == 7));
    }};
