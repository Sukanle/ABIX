# Interface Standalone Modes

This reference answers one question: **what do I need to include and link?**

## Include matrix

| Header                               | Provides                                                                                                                              | Pulls loader/runtime?                    | Use for                                  |
| ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------- | ---------------------------------------- |
| `SKL/ABIX/Interface/Contract.h`      | `InterfaceId`, `InterfaceMethod`, `InterfaceImplementation`, `InterfaceStatus`, `interface_id`, `method_signature`, `interface_entry` | No (model + MICS + error diagnostics)    | Every Interface use                      |
| `SKL/ABIX/Interface/Catalog.h`       | `InterfaceCatalog<Capacity>`, `OwningInterfaceCatalog`                                                                                | No                                       | Binding-time registry                    |
| `SKL/ABIX/Interface/Ref.h`           | `InterfaceRef<MaxMethods>`, `query_interface`, `InterfaceSlotCache`, `InterfaceSlotTable`                                             | No                                       | Raw resolve / slot cache                 |
| `SKL/ABIX/Interface/Proxy.h`         | `UniqueInterfaceProxy<Traits>`, `SharedInterfaceProxy<Traits>`                                                                        | No                                       | Per-object proxy                         |
| `SKL/ABIX/Interface/Declaration.h`   | `SKL_ABIX_INTERFACE_DECLARE` macro sugar                                                                                              | No                                       | Simple value-parameter contracts         |
| `SKL/ABIX/Interface/Module.h`        | `ModuleManifest`, `InterfaceManifestEntry`, `SKL_ABIX_DEFINE_MODULE_QUERY`, `validate_manifest`                                       | No (uses `Util/Config.h`)                | Provider manifest                        |
| `SKL/ABIX/Interface/Lease.h`         | `ModuleControl`, `ModuleLease`, lifecycle helpers                                                                                     | Allocator ABI                            | Module lifetime                          |
| `SKL/ABIX/Interface/ModuleCatalog.h` | `ModuleCatalog`, `BoundInterface`, `bind_interface`                                                                                   | Allocator ABI                            | Discovered module registry               |
| `SKL/ABIX/Interface/ModuleTable.h`   | Host instance table                                                                                                                   | Runtime module id                        | Host-side module table                   |
| `SKL/ABIX/Interface/Owner.h`         | Owner ABI: `handle`, `ref`, `guard`                                                                                                   | Allocator ABI                            | Cross-module ownership                   |
| `SKL/ABIX/Interface/Discovery.h`     | `discover_module`                                                                                                                     | `DLL/Object.h`, `Runtime/ModuleId.h`     | Load + validate + register               |
| `SKL/ABIX/Interface/Interface.h`     | Umbrella                                                                                                                              | Yes: includes `Discovery.h` and the rest | Convenience when linking `ABIX::runtime` |

`Contract.h` through `Declaration.h` are the strict in-process set. `Module.h` adds the manifest without the loader. `Lease.h` / `Owner.h` / `ModuleCatalog.h` use the process-wide allocator ABI; they need the runtime support library (or an equivalent allocator implementation). `Discovery.h` is the loader layer and needs the platform module handle and runtime module id.

## Link matrix

| Mode                                   | Link                          | Why                                                                          |
| -------------------------------------- | ----------------------------- | ---------------------------------------------------------------------------- |
| In-process contract, hand-written      | MICS headers only             | `Contract.h` uses `SKL/MICS/Util/Array.h`; catalog/ref/proxy are header-only |
| In-process contract, installed package | `ABIX::runtime` (simplest)    | Brings headers, MICS, and runtime support; no AMC                            |
| Shared-library discovery               | `ABIX::runtime`               | Allocator, RCU, pool, module-id support                                      |
| AMC-generated                          | `ABIX::runtime`               | Generated metadata/adapters plus runtime                                     |
| Cross-language                         | `ABIX::runtime` + AMC outputs | ABIX-STD + projected bindings                                                |

`ABIX::runtime` is an umbrella over `libabix-runtime-rcu` and `libabix-runtime-pool`; it does not force exceptions/RTTI flags on the consumer. `ABIX::ABIX` is a convenience aggregate for the runtime. `ABIX::c` is the C consumer target (`CAPI.h`).

## CMake recipes

### Runtime package

```cmake
find_package(ABIX 0.4 CONFIG REQUIRED COMPONENTS runtime)
target_link_libraries(app PRIVATE ABIX::runtime)
```

### Header-only in-process (vendored or installed headers)

```cmake
# Prefer a real package target when one is available. If you must stay
# header-only, add both include roots; the contract headers need MICS.
target_include_directories(app PRIVATE
    /path/to/ABIX/include
    /path/to/MICS/include)
target_compile_features(app PRIVATE cxx_std_17)
```

### Provider shared library

```cmake
add_library(renderer_plugin SHARED renderer_plugin.cpp)
target_link_libraries(renderer_plugin PRIVATE ABIX::runtime)
set_target_properties(renderer_plugin PROPERTIES CXX_VISIBILITY_PRESET hidden)
```

The provider exports one fixed entry, `abix_module_query_v1`, via `SKL_ABIX_DEFINE_MODULE_QUERY`. Do not export the adapter table or the concrete object layout unless the contract explicitly requires it.

## Version and package notes

- ABIX CMake package version is `SameMinorVersion`: a `0.4.x` request accepts `0.4.y`, rejects `0.3.x` and `0.5.x`.
- The v0.4.0 ABIX-STD layout is a breaking boundary; old artifacts/generated bindings must be regenerated.
- The runtime shared libraries carry a `SOVERSION`; check the installed package's current value rather than hard-coding it.
- The package installs headers under `include/SKL/ABIX`, keeps the `SKL/...` include layout, and resolves MICS in `ABIXConfig.cmake`.

## What you lose without AMC

- `[[interface]]` / `[[implements]]` / `[[expose]]` / `[[adapt]]` generation.
- Clang AST extraction of types, fields, layouts, and function signatures.
- `.abix` artifacts, Metadata Region, `TypeTraits`, layout validation, compatibility reports, generated adapters.
- Rust/Zig/Lua projections.
- The C++-spelling → canonical-name mapping (`prim:i32`, pointer spellings, template aliases).

For simple contracts, hand-written `Traits` + `method_signature` is fine. For complex signatures, use AMC (or carefully copy its exact signature arrays) to avoid identity drift.
