<p align="center">
  <img src="assets/abix-wordmark.svg" alt="ABIX" width="320">
</p>

<p align="center">
  <strong>Native ABI as a first-class, verifiable object.</strong><br>
  <sub>An ABI semantic layer for describing, identifying, verifying and evolving native binary interfaces.</sub>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue.svg" alt="License: Apache-2.0"></a>
  <a href="https://github.com/Sukanle/ABIX/actions/workflows/ci.yml"><img src="https://github.com/Sukanle/ABIX/actions/workflows/ci.yml/badge.svg?branch=devel" alt="CI"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-23-00599C.svg" alt="C++23 modules">
  <img src="https://img.shields.io/badge/build-mcpp-4C8C4A.svg" alt="Built with mcpp">
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-4C8C4A.svg" alt="Platforms: Linux | macOS | Windows">
  <img src="https://img.shields.io/badge/status-0.7.1-orange.svg" alt="Status: 0.7.1 (unstable)">
</p>

<p align="center">
  <a href="README_ZH.md">中文</a> · English
</p>

<details>
<summary>Contents</summary>

- [Why ABIX?](#why-abix)
- [A Small Example](#a-small-example)
- [Native, Not a VM](#native-not-a-vm)
- [The ABIX Model](#the-abix-model)
- [ABIX Interface](#abix-interface)
- [ABIX IR](#abix-ir)
- [AMC](#amc)
- [Self-Hosting](#self-hosting)
- [Architecture](#architecture)
- [What ABIX Is Not](#what-abix-is-not)
- [Competitive Landscape](#competitive-landscape)
- [Ecosystem](#ecosystem)
- [Project Structure](#project-structure)
- [Getting Started](#getting-started)
- [Documentation](#documentation)
- [Current Status](#current-status)
- [Roadmap](#roadmap)
- [Contributing](#contributing)
- [Community](#community)
- [License](#license)

</details>

---

ABIX is an **ABI semantic layer** for describing, identifying, verifying and evolving native binary interfaces. It makes ABI information explicit and machine-readable, independent of any particular compiler or language implementation.

```mermaid
graph TD
    A[Native Ecosystem<br>C / C++ / Rust / Zig / ...] --> B[AMC<br>ABI Toolchain]
    B --> C[ABIX IR]
    C --> D[.abix]
    C --> E[Tooling]
    C --> F[Runtime]
    D --> G[ABI verification<br>ABI diff / analysis<br>Code generation]
    F --> H[Native binding<br>Native execution<br>ABI adaptation]
```

ABIX is currently implemented with **C++ as its first host language**; the Rust provider and Zig backend are delivered by the AMC toolchain, and the ABI model itself is designed to stay language-independent.

---

## Why ABIX?

In native software the ABI is usually an implicit consequence of the compiler, target platform, calling convention, data layout, CRT, linker, binary format and language implementation. It exists, but it is hard to inspect, compare, verify and reuse as an independent artifact.

ABIX makes it explicit:

```mermaid
graph TD
    subgraph Traditional
        A1[Source] --> A2[Compiler] --> A3[Binary] --> A4[ABI exists implicitly]
    end
    subgraph ABIX
        B1[Source / Binary] --> B2[AMC] --> B3[ABIX IR] --> B4[.abix] --> B5[ABI is an explicit object]
    end
```

Once ABI is an object, it can be consumed across the toolchain:

```mermaid
graph TD
    A[ABIX] --> B[Build]
    A --> C[CI]
    A --> D[Runtime]
    B --> E[Package Manager]
    C --> F[ABI Diff Verification]
    D --> G[Native Binding / Adaptation]
    E --> H[Developer Tools]
    F --> H
    G --> H
```

---

## A Small Example

Suppose a library exposes:

```cpp
struct Foo {
    int id;
    double value;
};

int add(int a, int b);
```

The native ABI contains more than the source declaration:

```mermaid
graph TD
    Foo --> F1[size]
    Foo --> F2[alignment]
    Foo --> F3[field offsets]
    Foo --> F4[field types]
    Foo --> F5[layout identity]
    add --> A1[symbol]
    add --> A2[return type]
    add --> A3[parameter types]
    add --> A4[calling convention]
    add --> A5[ABI identity]
```

ABIX records these facts in a machine-readable model, so an ABI change becomes directly observable instead of a crash after loading a binary (illustrative output):

```text
$ amc diff foo-v1.abix foo-v2.abix

ABI BREAK

Foo
 └── field: value
      offset: 8 → 16

LayoutHash
  old: 7e...
  new: 91...

Result: incompatible
```

For a runnable, copyable C++ → ABIX → Rust/Zig project, see [`example/cross_language/`](example/cross_language/). It builds one native library and runs C++, Rust and Zig consumers against the same `.abix` artifact.

---

## Native, Not a VM

ABIX is not a virtual machine, an RPC framework, or a universal object runtime. For a compatible native function the intended execution path is:

```mermaid
graph TD
    A[Application] -->|native call| B[Native Binary]
```

ABIX may participate in **discover / verify / identify / bind / adapt**, but it does not continuously interpret or dispatch compatible calls.

> **Establish the ABI relationship dynamically, then execute through the native ABI.**

---

## The ABIX Model

ABIX is centered on a small set of concepts:

```mermaid
graph TD
    A[ABIX] --> B[ABI Semantic Model]
    B --> C[Type]
    B --> D[Function]
    B --> E[Module]
    C --> F[Layout]
    D --> G[Parameters]
    E --> H[Target / ABI]
    F --> I[Type Identity]
    F --> J[Layout Identity]
```

The model describes existing native binary contracts. It does not replace C++, Rust or C with a new universal runtime type system.

Type identity is a 128-bit `TypeID`; layout identity is a separate `LayoutHash`; the module-level artifact identity is the `ABIHash`. Interface identity is a separate `InterfaceId` and is covered in the next section. See [ABI identity & compatibility](docs/architecture/compatibility.md).

---

## ABIX Interface

ABIX also provides an **interface contract layer** for non-intrusive polymorphism across shared-library and language boundaries. A provider type is never modified: a generated adapter receives the object handle as its first argument, and the consumer resolves stable slots once at bind time.

- **Interface identity** is a content hash over the interface name, version and ordered method signatures. It is separate from `TypeID` / `LayoutHash` / `ABIHash` and never feeds them.
- **Method identity** is `(interface_id, slot)`; `bind()` verifies the recorded signature and reports `signature_mismatch` instead of calling an incompatible adapter.
- **Static and dynamic discovery**: an in-process `InterfaceRegistry`, module manifests with leases for plugins, and an Owner ABI for cross-module ownership.
- **Proxy**: `UniqueInterfaceProxy<Traits>` turns a contract into `shape.area()`; after one `bind()` the call is a native indirect call.

```cpp
using namespace skl::abix::poly;
constexpr auto i32 = skl::abix::model::canonical_type_id("prim:i32");

struct ShapeTraits {
    static constexpr skl::mics::util::array signatures = {method_signature("area", i32, nullptr, 0)};
    static constexpr InterfaceId id = interface_id("Shape", 1, signatures);
    static constexpr uint32_t version = 1;
    struct alignas(8) Slots {
        uint32_t area;
    };
    alignas(8) static constexpr Slots slots = skl::mics::util::make_iota<Slots, signatures.size(), 0>();
};

class Shape : public UniqueInterfaceProxy<ShapeTraits> {
    using Base = UniqueInterfaceProxy<ShapeTraits>;

public:
    using Base::Base;
    int area() const noexcept { return this->template call<int (*)(const void *)>(ShapeTraits::slots.area); }
};

Shape shape(registry, &square, square_id);   // i32 / registry / square / square_id come from the provider
int area = shape.area();                     // plain native indirect call
```

See [`docs/abix/interface.md`](docs/abix/interface.md) for the contract, proxy, discovery, lease and Owner ABI APIs.

---

## ABIX IR

The ABIX Intermediate Representation is the common representation shared by language tooling and the runtime:

```mermaid
graph TD
    A[Language AST] --> B[Language Adapter]
    B --> C[ABIX IR]
    C --> D[.abix]
    C --> E[Code generation]
    C --> F[ABI analysis]
    C --> G[Runtime binding]
```

The IR focuses on ABI semantics rather than source-level detail. Its serialized form is the `.abix` artifact:

- [`docs/abix/abix.md`](docs/abix/abix.md) — the canonical `.abix` artifact
- [`docs/abic/abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md) — the `.abic.toml` build configuration (AMC repository)
- [`docs/abix/metadata_modes.md`](docs/abix/metadata_modes.md) — the three metadata modes
- [`docs/abix/interface.md`](docs/abix/interface.md) — the ABIX Interface layer (non-intrusive polymorphism)
- [`docs/abix/std.md`](docs/abix/std.md) — ABIX-STD cross-language ABI primitives
- [`docs/abix/wasm-profile.md`](docs/abix/wasm-profile.md) — WASM projection profile; a restricted profile, not a 32-bit target

---

## AMC

**AMC — ABI Meta Compiler** is the toolchain entry point.

```mermaid
graph TD
    A[AMC] --> B[Parse]
    A --> C[Generate]
    A --> D[Analyze]
    B --> E[ABIX IR]
    C --> E
    D --> E
```

Typical workflows:

```bash
# Build ABI metadata from sources
amc build -c package.abic.toml -B build

# Inspect / query
amc inspect build/build/package.abix
amc query  build/build/package.abix --type Foo --layout
amc context build/build/package.abix --format llm

# Compare, verify and generate
amc diff  v1.abix v2.abix
amc verify -c package.abic.toml -B build
amc generate build/build/package.abix -l rust -o gen/
```

AMC is an extensible toolchain, not a language-specific compiler: frontends extract ABI from a language AST, ABIX IR stays the common representation. The `amc-cpp` frontend/backend links Clang/LLVM; `amc-rust` provides a Rust provider (frontend + backend), and `amc-zig` is a backend-only projection. `amc-dump`, the optional LLDB plugin and `amc-mcp` expose the same artifact to debuggers and AI agents. See the AMC repository's [`docs/amc/amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md).

---

## Self-Hosting

ABIX 0.1.0 is self-hosting for its own public ABI: it describes its public ABI with its own model, and uses that to build and verify the next version.

```mermaid
graph TD
    A[ABIX 0.1.0] --> B[Describe itself]
    B --> C[Verify / Bind]
    C --> D[Build next ABI]
    D --> E[ABIX 0.1.x]
    E -->|describes itself| E
```

This separates the **stable bootstrap ABI** from **internal implementation** (runtime internals, data structures, synchronization, caches) so the implementation can evolve while its external contract stays explicit. See [`docs/getting-started/self-hosting.md`](docs/getting-started/self-hosting.md).

---

## Architecture

```mermaid
graph TD
    A[Language Ecosystem<br>C / C++ / Rust / Zig / ...] --> B[AMC<br>ABI Toolchain / Driver]
    B --> C[ABIX IR<br>ABI Semantic Representation]
    C --> D[.abix<br>ABI Artifact]
    C --> E[ABIX Runtime<br>Native Binding]
    D --> F[CI]
    D --> G[Package Manager]
    D --> H[Tools]
    E --> I[Native Binary]
```

The core architectural rule:

> **There should be one source of ABI truth.** The runtime may use a projection of the ABI model, but must not independently redefine ABI semantics.

The current workspace keeps one process-wide state owner and five stable C ABI libraries:

| C ABI artifact         | Package               | Owns                                                            |
| ---------------------- | --------------------- | --------------------------------------------------------------- |
| `libstate.so`          | `abix.state`          | allocator and RCU domain (`abix_allocator_*`, `abix_runtime_*`) |
| `libruntime-capi.so`   | `abix.runtime-capi`   | hash-index build/lookup and the slot pool                       |
| `libinterface-capi.so` | `abix.interface-capi` | interface catalog, lease and discovery                          |
| `libbinary-capi.so`    | `abix.binary-capi`    | ELF / Mach-O / PE parser                                        |
| `libloader-capi.so`    | `abix.loader-capi`    | OS module loader, backends, resolvers and integrity providers   |

The C++ layer is a set of per-domain modules, not a second ABI: `abix.rcu` is a stateless `DomainProxy` handle, `abix.proxy` owns the pure View/Ref/Proxy and `find_expected` layer, and `abix.utils-core`/`abix.utils` separate stateless primitives from allocator-aware helpers. Types, templates and `constexpr` identities stay in modules; only the C ABI libraries cross a stable binary boundary. The AMC toolchain owns the `libabix-format` / `libabix-abi` / `libabix-metadata` / `libabix-tools` artifact libraries, so every AMC consumer shares exactly one `.abix` / Metadata Region parser.

---

## What ABIX Is Not

| System                   | ABIX's boundary                                          |
| ------------------------ | -------------------------------------------------------- |
| VM / Interpreter         | Compatible calls remain native                           |
| RPC framework            | No network transport is required                         |
| Universal object model   | Does not define a new object universe                    |
| Debug information format | ABI semantics are separate from source/debug information |
| C ABI wrapper            | Does not reduce every interface to `void*`               |
| Compiler replacement     | AMC builds on language/compiler ecosystems               |
| Reflection-only system   | ABI identity and compatibility are first-class           |

ABIX works alongside existing compiler, linker, debugger, build-system and language ecosystems rather than replacing them.

---

## Competitive Landscape

ABIX has no single one-to-one competitor. The problems it solves are scattered across ABI analysis (libabigail), package management (Conan, vcpkg), FFI (bindgen), component models (COM, Wasm Component Model), RPC/IDL (gRPC/Protobuf), and build systems (CMake/Bazel). ABIX unifies these native binary lifecycle capabilities onto a single ABI/IR.

| What others solve    | What ABIX adds                     |
| -------------------- | ---------------------------------- |
| ABI analysis / diff  | ABI IR / contract / verification   |
| Package / build      | ABI metadata as first-class object |
| Source-oriented FFI  | Binary-oriented binding            |
| Wire-level contracts | Native binary boundary semantics   |

For a detailed analysis see [docs/development/competitors.md](docs/development/competitors.md).

---

## Ecosystem

ABIX is designed as an open foundation for native binary interoperability.

AMC provides tooling around ABIX, while higher-level applications can be built independently across areas such as:

- ABI governance and CI
- Cross-language interoperability
- Native plugin systems
- Package and binary management
- IDE and LSP integration
- AI-assisted development
- Robotics and runtime systems

The project aims to support both community-driven and commercial adoption while keeping the core ABI technology broadly reusable and interoperable.

For details see [docs/ecosystem/ecosystem.md](docs/ecosystem/ecosystem.md). For project sustainability, see [docs/ecosystem/sustainability.md](docs/ecosystem/sustainability.md).

---

## Project Structure

```text
ABIX (mcpp workspace)
├── packages/              C++23 module packages
│   ├── cabi/              C23 C ABI headers
│   ├── macros/            macro-only header
│   ├── config/            compile-time constants
│   ├── utils-core/        atomics, hash, log, sync (stateless)
│   ├── utils/             allocator-aware mem / owned text; re-exports utils-core
│   ├── state/             allocator + RCU domain; C ABI state owner
│   ├── rcu/               stateless DomainProxy / DomainGuard handle
│   ├── error/             Status / ErrorCode
│   ├── std/               freestanding data types
│   ├── model/             ABI model and canonical encodings
│   ├── metadata/          metadata descriptors and registries
│   ├── loader/            OS module loader
│   ├── loader-capi/       loader, backend, resolver and integrity C ABI
│   ├── plugin/            plugin manifest, dependency graph and transactional reload
│   ├── lifetime/          lifetime policies
│   ├── runtime/           runtime types and C++ wrappers
│   ├── runtime-capi/      hash-index / lookup / slot-pool C ABI
│   ├── proxy/             View / Ref / Proxy / DomainProxy / find_expected
│   ├── interface/         interface lifecycle C++ modules
│   ├── interface-capi/    interface lifecycle C ABI
│   ├── dll/               dynamic library lifecycle
│   ├── binary/            binary image model
│   ├── binary-capi/       binary parser C ABI
│   ├── bridge/            MICS reflection bridge
│   ├── abix/              umbrella module
│   ├── plugins/           19 shared plugin fixtures
│   ├── test-support/      shared test helpers
│   └── test-anchor/       builds plugin fixtures for tests
├── docs/                  specification, guides, API, architecture
├── memory/                migration notes
└── scripts/               ABI surface checks and utilities
```

---

## Getting Started

### Requirements

- C++23 modules
- [mcpp](https://github.com/mcpp-community/mcpp)
- a supported native toolchain (GCC or Clang on Linux/macOS, MSVC or clang-cl on Windows)
- Python 3 for plugin fixtures and generated sources

The separate [AMC project](https://github.com/Sukanle/AMC) additionally requires LLVM/Clang, fmt, toml++, Python, and optionally Rust/Zig for cross-language providers.

### Build

```bash
git clone <repository>
cd ABIX
mcpp build
mcpp test
```

Single package:

```bash
mcpp build -p abix.runtime
mcpp test -p abix.dll
```

### MICS dependency

MICS is not vendored as a submodule. By default mcpp resolves the `skl.mics` package from the package index (`skl.mics = "0.1.2"` in the root `[workspace.dependencies]`). A local MICS checkout is never picked up automatically; for local MICS development, explicitly override the workspace dependency in the root `mcpp.toml`:

```toml
[workspace.dependencies]
skl.mics = { path = "../MICS/packages/mics", override = true }
```

### AMC

AMC is an independent repository: <https://github.com/Sukanle/AMC>. It consumes an installed ABIX runtime package (or fetches ABIX automatically into its own `dependencies/` directory). The ABIX root neither contains nor builds AMC.

### Runtime build contract: no exceptions, no RTTI

ABIX runtime is built as an **explicit-control-flow layer**:

- ABIX's own runtime tests and DLL plugins are compiled with `-fno-exceptions -fno-rtti` by default (`ABIX_RUNTIME_NO_EXCEPTIONS=ON`, `ABIX_RUNTIME_NO_RTTI=ON`; MSVC: `/EHs-c- /GR-`).
- ABIX headers do not use `throw` / `catch`, `dynamic_cast` or `typeid`. Failures are returned through `CallError` / status values, and logging is an optional diagnostic sink.
- ABIX runtime targets therefore carry no C++ exception landing pads or RTTI metadata: control flow is explicit, with no exception/RTTI machinery on the runtime path. Test executables still link Catch2, which may carry its own RTTI/exception metadata; that is test-framework overhead, not ABIX runtime code.
- **AMC is different.** AMC is the LLVM/Clang/fmt/toml++ toolchain and keeps C++ exceptions and RTTI enabled by default; its `try/catch` error handling and LLVM integration are not part of the no-exception runtime contract.
- `abix.state` and the per-domain `*-capi` libraries are the only process-wide owners; the C++ modules do not force compile flags on consumers. The no-exception/no-RTTI contract is enforced for ABIX's own build targets; a host application may choose its own policy.
- Public runtime headers use `SKL/ABIX/Util/Atomic.h` instead of `std::atomic`, and the optional `BinaryImage` headers use MICS containers plus an owned `Text` type instead of `std::string` / `std::vector`. Ordinary `new` / `delete` is only redirected by the opt-in, static-only `abix-new-bridge` target; see [`docs/abix/new-bridge.md`](docs/abix/new-bridge.md) for its mandatory deployment requirements.

This is ABIX's **no-extra-overhead / explicit-control-flow contract**: runtime failures are ordinary return values, not hidden unwinding paths.

Set `ABIX_RUNTIME_NO_EXCEPTIONS=OFF` or `ABIX_RUNTIME_NO_RTTI=OFF` only when debugging or integrating a toolchain that requires those features; doing so intentionally weakens the ABIX runtime contract.

### Package composition

ABIX is a workspace of C++23 module packages. A host links the modules it needs plus the C ABI libraries that own process state:

```toml
[dependencies]
abix.abix = { path = "packages/abix" }        # umbrella: dll, runtime, interface, proxy
abix.proxy = { path = "packages/proxy" }     # View / Ref / Proxy / DomainProxy
abix.state = { path = "packages/state" }     # allocator + RCU domain
abix.loader-capi = { path = "packages/loader-capi" } # OS loader + backend/resolver registry
```

The C ABI artifacts are self-contained and export only `abix_*`:

| Artifact               | Exports                                                        |
| ---------------------- | -------------------------------------------------------------- |
| `libstate.so`          | `abix_allocator_*`, `abix_runtime_*`                           |
| `libruntime-capi.so`   | `abix_hash_index_*`, `abix_lookup_*`, `abix_runtime_slot_pool` |
| `libinterface-capi.so` | `abix_interface_*`, `abix_lease_*`, `abix_module_*`            |
| `libbinary-capi.so`    | `abix_binary_*`                                                |
| `libloader-capi.so`    | `abix_module_*`, `abix_loader_*`                               |

Each capi package also commits an exact `abi/exports.txt`. mcpp applies it as an ELF version script or a Mach-O exported-symbols list, so removing a listed C symbol fails the build. On MSVC the C ABI headers' `__declspec(dllexport)` declarations are authoritative; mcpp uses those and reports that `exports` is ignored for that row.

The C++ layer is stateless by construction:

- `abix.rcu` is a static module with `DomainProxy` / `DomainGuard`; it calls `libstate` through the versioned C ABI.
- `abix.proxy` owns `contract::View`, `NullContract`, `LookupResult`, `poly::InterfaceRef` / `Proxy` and `find_expected`; it is compiled by the consumer.
- `abix.runtime` owns the table/hash-index types and inline wrappers; the algorithms live in `libruntime-capi`.
- `abix.interface` keeps the lifecycle modules and re-exports `abix.proxy`.

```cpp
import skl.abix.proxy;
import skl.abix.rcu;

auto domain = skl::abix::proxy::DomainProxy::process();
skl::abix::proxy::DomainGuard guard(domain);

const auto view = skl::abix::contract::View::from_table(table);
const auto index = skl::abix::proxy::find_expected(view, "add", sig, version);
```

The `contract` package is gone; its types and tests moved into `abix.proxy`. Existing code that imported `skl.abix.contract` should import `skl.abix.proxy` (the `skl::abix::contract` namespace is preserved for the value types).

`View` is non-owning: keep the module open for as long as the table or any resolved entry is used. `abix.lifetime` provides the same publish/acquire/reclaim shape for four policies:

| Module                       | Policy         | Reload/unload safety                            |
| ---------------------------- | -------------- | ----------------------------------------------- |
| `skl.abix.lifetime:rcu`      | `RcuSlot`      | Full grace period; update waits, then reclaims  |
| `skl.abix.lifetime:rwlock`   | `RwLockSlot`   | Full; writer blocks until current readers leave |
| `skl.abix.lifetime:refcount` | `RefCountSlot` | Fails with `busy` while any call is active      |
| `skl.abix.lifetime:none`     | `UnsafeSlot`   | None; the caller owns all synchronisation       |

`RcuSlot` needs the RCU domain at link time; link `abix.state` (or use the umbrella). The other policies need no runtime state. `abix.dll` keeps the RCU-protected `dll::Object` / `dll::Function` semantics.

> **Migration note:** the current workspace replaced the CMake target names with packages. `ABIX::runtime` / `libabix-runtime-rcu` / `libabix-runtime-pool` / `libabix-runtime-search` / `libabix-interface-abi` are historical; use `abix.state`, `abix.runtime-capi`, `abix.interface-capi`, `abix.binary-capi` and `abix.loader-capi`. The `v0.6.0` tag keeps the CMake package.

### Try it

Build and install AMC separately first (see the [AMC repository](https://github.com/Sukanle/AMC)), then use `amc`:

```bash
# Build an .abix artifact from an AMC fixture (AMC_SOURCE_DIR is an AMC checkout)
amc build -c "$AMC_SOURCE_DIR/tests/fixtures/amc_test.abic.toml" -B build/demo

# Inspect it
amc inspect build/demo/build/amc_test.abix

# Query a type and its layout
amc query build/demo/build/amc_test.abix --type AmcTestFoo --layout

# LLM-friendly ABI context
amc context build/demo/build/amc_test.abix --format llm
```

For the first complete walkthrough see [`docs/getting-started/getting-started.md`](docs/getting-started/getting-started.md).

---

## Documentation

### Start Here

- [Getting Started](docs/getting-started/getting-started.md)
- [Architecture](docs/architecture/architecture.md)
- [ABIX Specification](.agents/ABI-SPEC.md)
- [`.abix` — Canonical ABI Artifact](docs/abix/abix.md)

### Core Concepts

- [ABI Identity & Compat](docs/architecture/compatibility.md)
- [`.abic` — ABI Configuration](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md)
- [Metadata Modes](docs/abix/metadata_modes.md)
- [ABIX Interface](docs/abix/interface.md)
- [ABIX-STD](docs/abix/std.md)
- [WASM projection profile](docs/abix/wasm-profile.md)
- [Self-Hosting](docs/getting-started/self-hosting.md)

### Languages

- [Cross-language ABI projections](https://github.com/Sukanle/AMC/blob/main/docs/lang/README.md)
- [C++](https://github.com/Sukanle/AMC/blob/main/docs/lang/cpp.md)
- [Rust](https://github.com/Sukanle/AMC/blob/main/docs/lang/rust.md)
- [Zig](https://github.com/Sukanle/AMC/blob/main/docs/lang/zig.md)

### Runtime

- [Runtime Overview](docs/architecture/runtime.md)
- [API Reference](docs/abix/api.md)
- [Performance & Benchmarks](docs/benchmark/benchmark.md)

### AMC Toolchain

- [AMC documentation](https://github.com/Sukanle/AMC/blob/main/docs/README.md)
- [AMC toolchain and CLI](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md)
- [Language Plugins](.agents/LANGUAGE-PLUGIN.md)
- [MCP: ABI Metadata for AI agents](https://github.com/Sukanle/AMC/blob/main/docs/ai/MCP.md)

### Project & Development

- [Roadmap](docs/development/roadmap.md) · [authoritative roadmap](.agents/ROADMAP.md)
- [Testing](docs/development/testing.md)
- [Design Notes](docs/development/design-notes.md)
- [Contributing](CONTRIBUTING.md)
- [Agent Instructions](.agents/AGENTS.md)

---

## Current Status

**ABIX 0.7.1** — an unstable, pre-1.0 cross-language preview. The ABI model, the canonical `.abix` artifact, the AMC toolchain and the process-wide runtime support library are usable in real engineering:

- **ABI model and artifact**: `TypeID` / `LayoutHash` / `ABIHash`, canonical hashing, canonical layout encoding, and the `.abix` reader/writer (packed format version `400000`, CLE v2).
- **ABI workflow**: inspection, query, context, diff, compatibility classification, verification, adapter generation and `.abic.toml` configuration.
- **Metadata**: three modes, an embedded pointer-free Metadata Region, `.abix.meta`, a symbol server, and ELF / Mach-O / PE inspection.
- **Runtime**: type/function registry, native DLL binding, RCU hot reload, and the BinaryImage capability layer.
- **Interface**: non-intrusive contracts, proxies, static/dynamic discovery, leases and the Owner ABI.
- **AI tooling**: `amc context --format llm`, `amc-mcp`, structured `abix.error/1` errors, and an optional LLDB plugin.
- **Language providers**: C++ frontend/backend, Rust frontend/backend, and a Zig backend-only projection, delivered by the AMC toolchain.
- **Aue**: an experimental Lua boundary layer with differential conformance tests.

`ABIX 0.7.1` is a packaging patch on `ABIX 0.7.0`, the loader-and-plugin release, additive on 0.6.0. It adds the C ABI loader (`abix_module_open` / `abix_module_symbol` / `abix_module_close` and `abix.loader-capi`), third-party loader backends, resolvers and integrity providers, custom and encrypted images with RCU-safe unmap and detached signature verification, and the plugin graph (manifest, dependency resolution, static registry, transactional reload and graph diff). The repository ships the C++23 `mcpp` module workspace: `abix.state` (allocator + RCU), `abix.runtime-capi`, `abix.interface-capi`, `abix.binary-capi`, `abix.loader-capi`, `abix.plugin`, and the stateless per-domain C++ module set (`abix.rcu`, `abix.proxy`, `abix.runtime`, `abix.interface`). The `Function::call` / `LockGuard` fast paths remain inline. Linux, macOS (verified on real Apple Silicon) and Windows (MSYS2 UCRT64) are supported. The `.abix` container remains `400000`; the 0.6.0 runtime/table/manifest layouts, sonames and hot paths are unchanged.

Current focus:

- strengthening the ABIX specification and compatibility rules
- improving AMC usability and diagnostics
- language / toolchain integration (more frontends, broader bindings)
- ABI compatibility analysis and regression cases
- documentation, examples and benchmarks
- external validation and adoption

---

## Roadmap

ABIX releases are project stages, not feature lists:

- **ABIX 0.1.0 — Foundation, self-hosting and toolchain** (released, pre-1.0/unstable)
- **ABIX 0.2.0 — Cross-language** (released; the Rust provider and Zig backend are delivered)
- **ABIX 0.2.1 — Maintenance** (fix existing behavior, add tests/docs; no public ABI change)
- **ABIX 0.2.2 — Built-in type IDs** (predefined canonical primitive TypeId constants)
- **ABIX 0.2.3 — Runtime-only package** (installable `ABIX::runtime` without AMC/LLVM/fmt; host-owned diagnostics)
- **ABIX 0.2.4 — No-exception runtime** (ABIX runtime without exceptions or RTTI; AMC keeps both)
- **ABIX 0.3.0 — Ecosystem** (AMC split into an independent project, Interface devirtualization, LSP, package management; advanced MCP/agent tools under discussion)
- **ABIX 0.4.0 — Process-wide runtime, breaking ABIX-STD layouts and advanced cross-language contracts** (RCU layout validation and caller-scoped call batches)
- **ABIX 0.5.0 — Loader API cleanup and raw mode** (released; `Status` + `LoadOptions`, `find_symbol`, `resolve_raw`, explicit contract / raw / automatic modes)
- **ABIX 0.6.0 — Super refactor: packed internal ABIs, compiled slow paths, C ABI reset** (released; CABI organization, `abix.state` / `*-capi` packages on mcpp, P1 handles, `LoadOptions` layout, MICS 0.6.0 baseline)
- **ABIX 0.7.0 — Third-party loader backend, custom images and plugin graph** (released; additive on 0.6.0; loader C ABI, custom images and integrity, plugin graph; mcpp C++23 workspace on Linux, macOS and Windows)
- **ABIX 0.7.1 — Packaging patch** (current; released; package manifests use index version dependencies so Form A archives do not emit dependency source-override warnings; no API or ABI change)

```mermaid
graph LR
    A[ABIX Core] --> B[AMC]
    B --> C[ABI-aware Toolchain]
    C --> D[Native ABI Ecosystem]
    B --> E[C / C++]
    B --> F[Rust]
    B --> G[Zig]
    B --> H[other language frontends]
```

The roadmap prioritises interoperability and real-world usage over adding runtime features. See [`docs/development/roadmap.md`](docs/development/roadmap.md) and the authoritative [`ROADMAP.md`](.agents/ROADMAP.md).

---

## Contributing

Contributions are welcome: language frontends, ABI extraction, IR design, code generation, runtime integration, compatibility testing, build-system integration, documentation, examples and benchmarks.

See [`CONTRIBUTING.md`](CONTRIBUTING.md).

---

## Community

If ABIX is useful to you: star the repository, open issues and discussions, share experiments and use cases, or contribute documentation and code. External feedback is especially valuable while the model and toolchain are still evolving.

---

## License

See [`LICENSE`](LICENSE).

## Third-Party Notices

ABIX uses third-party components under their respective licenses:

- **{fmt}** — MIT License, Copyright (c) 2012 - present, Victor Zverovich and {fmt} contributors.

See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for the full notices.
