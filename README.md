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
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C.svg" alt="C++17">
  <img src="https://img.shields.io/badge/CMake-3.20%2B-064F8C.svg" alt="CMake 3.20+">
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-4C8C4A.svg" alt="Platforms: Linux | macOS | Windows">
  <img src="https://img.shields.io/badge/status-0.6.0-orange.svg" alt="Status: 0.6.0 (unstable)">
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

The ABIX runtime is a composition of small shared libraries under the `libabix-runtime` umbrella (`ABIX::runtime`): `libabix-runtime-rcu` owns the RCU domain, reader registry and module-instance counter; `libabix-runtime-pool` owns the hash-index buffer recycle pool; `libabix-runtime-search` owns the compiled hash-index build/lookup; `libabix-binary` owns the compiled ELF / Mach-O / PE parser. Types, templates, `constexpr` identities and the hot paths remain header-based. Each DLL boundary is either a state owner or a versioned C ABI, which is what makes two `-fvisibility=hidden` DSOs share one domain without turning the whole library into a DLL. The AMC toolchain owns the `libabix-format` / `libabix-abi` / `libabix-metadata` / `libabix-tools` artifact libraries, so every AMC consumer shares exactly one `.abix` / Metadata Region parser. The runtime layers stay independent: the ABI model and metadata projection, native DLL binding with RCU lifecycle, and the interface contract layer.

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
ABIX
├── include/SKL/ABIX/      ABI model and runtime headers
│   ├── Model/             Model.h ABI.h Bootstrap.h Map.h Compat.h
│   ├── Metadata/          Metadata.h Registry.h Descriptor.h
│   ├── Runtime/           Runtime.h Registry.h Type.h TypeSig.h Search.h Function.h
│   ├── Interface/         Contract.h Proxy.h Registry.h Ref.h Module.h ...
│   ├── DLL/               DLL.h Object.h Function.h FnSig.h Export.h *Ptr.h
│   ├── RCU/               RCU.h Config.h Domain.h Deadline.h
│   ├── Bridge/            Bridge.h Adapter.h Refl.h MICS.h
│   ├── Binary/            BinaryImage.h ELF.h MachO.h PE.h
│   ├── STD/               String.h Span.h Optional.h Result.h Callback.h
│   └── Util/              Util.h Config.h Log.h Atomic.h Hash.h Array.h Mem.h
├── test/                  Catch2 suites grouped by module (core/model/dll/interface/rcu/error/logging/std)
├── bench/                 Google Benchmark suites grouped by module (core/abix/ebr) + chrono probes
├── dlls/                  cross-DLL test plugins and fixtures
├── tools/                 MCP demo, token-cost and test runners
├── scripts/               developer scripts (git hooks, Markdown reflow)
├── src/                   self-hosting ABI inputs
├── docs/                  specification, guides, API, architecture, AI, benchmarks
└── MICS/                  reflection submodule (MICS / HLMD)
```

---

## Getting Started

### Requirements

- C++17 or later
- CMake 3.20+ and Ninja
- Python 3 for the ABIX package/runtime tests
- a supported native toolchain

The separate [AMC project](https://github.com/Sukanle/AMC) additionally requires LLVM/Clang (`clang-cpp`), fmt, toml++, Python, optionally Rust/Zig for the cross-language providers, and Lua 5.4 for the Aue conformance prototype.

> **Platform support:** Linux, macOS and **Windows**. Windows builds use the MSYS2 UCRT64 toolchain (GCC or Clang); see [`CONTRIBUTING.md`](CONTRIBUTING.md#windows-msys2-ucrt64). On macOS, Homebrew LLVM is keg-only; pass `-DCMAKE_PREFIX_PATH="$(brew --prefix llvm)"` when building AMC.

### Build

```bash
git clone <repository>
cd ABIX
cmake -B build/Release -DCMAKE_BUILD_TYPE=Release -G Ninja -S .
cmake --build build/Release --parallel
ctest --test-dir build/Release --output-on-failure
```

### AMC

AMC is an independent repository: <https://github.com/Sukanle/AMC>. It consumes an installed ABIX runtime package (or fetches ABIX automatically into its own `dependencies/` directory). The ABIX root neither contains nor builds AMC.

### Runtime build contract: no exceptions, no RTTI

ABIX runtime is built as an **explicit-control-flow layer**:

- ABIX's own runtime tests and DLL plugins are compiled with `-fno-exceptions -fno-rtti` by default (`ABIX_RUNTIME_NO_EXCEPTIONS=ON`, `ABIX_RUNTIME_NO_RTTI=ON`; MSVC: `/EHs-c- /GR-`).
- ABIX headers do not use `throw` / `catch`, `dynamic_cast` or `typeid`. Failures are returned through `CallError` / status values, and logging is an optional diagnostic sink.
- ABIX runtime targets therefore carry no C++ exception landing pads or RTTI metadata: control flow is explicit, with no exception/RTTI machinery on the runtime path. Test executables still link Catch2, which may carry its own RTTI/exception metadata; that is test-framework overhead, not ABIX runtime code.
- **AMC is different.** AMC is the LLVM/Clang/fmt/toml++ toolchain and keeps C++ exceptions and RTTI enabled by default; its `try/catch` error handling and LLVM integration are not part of the no-exception runtime contract.
- `ABIX::runtime` is an umbrella over two small state-owner support libraries plus the headers, and does not force compile flags on consumers. The no-exception/no-RTTI contract is enforced for ABIX's own build targets; a host application may choose its own policy.
- Public runtime headers use `SKL/ABIX/Util/Atomic.h` instead of `std::atomic`, and the optional `BinaryImage` headers use MICS containers plus an owned `Text` type instead of `std::string` / `std::vector`. Ordinary `new` / `delete` is only redirected by the opt-in, static-only `abix-new-bridge` target; see [`docs/abix/new-bridge.md`](docs/abix/new-bridge.md) for its mandatory deployment requirements.

This is ABIX's **no-extra-overhead / explicit-control-flow contract**: runtime failures are ordinary return values, not hidden unwinding paths.

Set `ABIX_RUNTIME_NO_EXCEPTIONS=OFF` or `ABIX_RUNTIME_NO_RTTI=OFF` only when debugging or integrating a toolchain that requires those features; doing so intentionally weakens the ABIX runtime contract.

### CMake package

Install a runtime-only ABIX package and consume it with `find_package(ABIX CONFIG REQUIRED)`:

```bash
cmake -B build/runtime -DABIX_BUILD_RUNTIME_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/runtime --parallel
cmake --install build/runtime --prefix /opt/abix-runtime
```

```cmake
find_package(ABIX 0.6.0 CONFIG REQUIRED COMPONENTS runtime)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE ABIX::runtime)
```

The package installs `SKL/ABIX`, MICS/HLMD and the CMake package. It does not require AMC, LLVM/Clang, fmt or static libraries. `ABIX::ABIX` is a convenience aggregate for the runtime.

> **v0.6.0 compatibility:** this is the super-refactor release. Internal ABIs are packed `0.3.0`/`0.2.0`/`0.1.0` values, the runtime-side support libraries use `.so.3` (including `libabix-binary` and `libabix-interface-abi`), and the C ABI headers are organized under `SKL/ABIX/CABI/`; every consumer, plugin and generated host must be rebuilt. Requests outside `0.6.x` are rejected. The `.abix` container stays `400000`, but the ABIX table format and module manifest moved from bare `1` to `0.1.0` packed (`100000`), so generated tables/manifests must use the macros. Published `_v1` C ABI names are removed without aliases and old names fail closed. Hash-index build/lookup and the binary parser are compiled C ABI libraries; types, templates, `constexpr` identities and `Function::call`/`LockGuard` remain header-only. v0.7.0 is additive: loader backend, custom images and integrity. See [`CHANGELOG.md`](CHANGELOG.md).

ABIX installs its bundled MICS package by default. Set `-DABIX_INSTALL_BUNDLED_MICS=OFF` when MICS is provided separately. The package config resolves only `MICS`. `ABIX_INSTALL` defaults to ON for a top-level build and OFF when ABIX is added as a subproject.

The artifact libraries (`format`/`abi`/`metadata`/`tools`) are owned by the standalone AMC package and are exported there as `AMC::format`, `AMC::abi`, `AMC::metadata` and `AMC::tools`.

#### Composable targets (v0.6.0)

The loader, contract and lifetime layers are independent of `libabix-runtime`:

```cmake
find_package(ABIX CONFIG REQUIRED COMPONENTS loader contract lifetime wasm)

# OS module only: dlopen/dlsym, no RCU, no ABIX table, no MICS.
target_link_libraries(loader_app PRIVATE ABIX::loader)

# Name+sig table view: no OS loader and no runtime support library.
target_link_libraries(contract_app PRIVATE ABIX::contract)

# rwlock / refcount / none lifetime policies: no runtime link.
target_link_libraries(lifetime_app PRIVATE ABIX::lifetime)

# WASM canonical values, codec and contract id: no runtime/MICS.
target_link_libraries(wasm_bridge PRIVATE ABIX::wasm)

# RcuSlot additionally needs the process-wide RCU domain.
target_link_libraries(rcu_lifetime_app PRIVATE ABIX::lifetime_rcu)

# Full dll::Object / dll::Function layer (still the default).
target_link_libraries(app PRIVATE ABIX::dll)
```

```cpp
#include "SKL/ABIX/Loader/Module.h"

auto module = skl::abix::loader::Module::open("plugin.so");
if (!module) return 1;
auto *fn = reinterpret_cast<int (*)(int, int)>(module->symbol("add"));
if (fn) return fn(1, 2);
```

`ABIX::loader` is a boost::dll-equivalent layer: it does **not** promise reload safety, and modules / symbols are invalid after `close()`. `ABIX::contract` borrows a table and never owns or unloads a module. `ABIX::dll` keeps the existing RCU-protected `dll::Object` semantics and now uses the same OS loader and contract view internally.

The middle layer is loader + contract:

```cpp
#include "SKL/ABIX/Contract/View.h"
#include "SKL/ABIX/DLL/Export.h"
#include "SKL/ABIX/DLL/FnSig.h"
#include "SKL/ABIX/Loader/Module.h"

auto module = skl::abix::loader::Module::open("plugin.so");
if (!module) return 1;
auto *getter =
    reinterpret_cast<const skl::abix::runtime::Table *(*)(void)>(module->symbol(SKL_ABIX_TABLE_GETTER));
const auto *table = getter ? getter() : nullptr;
const auto view = skl::abix::contract::View::from_table(table);

skl::abix::runtime::index_t index = ~skl::abix::runtime::index_t{0};
if (view.find("add", skl::abix::dll::FnSig<int(int, int)>::value, 0, index)
    == skl::abix::contract::LookupResult::ok) {
    auto *fn = reinterpret_cast<int (*)(int, int)>(view.entry(index)->fnptr);
    return fn(1, 2);
}
```

`View` is non-owning: keep the module open for as long as the table or any resolved entry is used.

`ABIX::lifetime` provides the same publish/acquire/reclaim shape for four policies:

| Header                | Policy         | Reload/unload safety                            |
| --------------------- | -------------- | ----------------------------------------------- |
| `Lifetime/Rcu.h`      | `RcuSlot`      | Full grace period; update waits, then reclaims  |
| `Lifetime/RwLock.h`   | `RwLockSlot`   | Full; writer blocks until current readers leave |
| `Lifetime/RefCount.h` | `RefCountSlot` | Fails with `busy` while any call is active      |
| `Lifetime/None.h`     | `UnsafeSlot`   | None; the caller owns all synchronisation       |

`RcuSlot` includes `RCU/Domain.h` and therefore needs the RCU domain at link time: use `ABIX::lifetime_rcu` (which adds `ABIX::runtime`), or link the runtime yourself. The other three headers link nothing beyond `ABIX::lifetime`. `ABIX::dll` still uses the RCU path and keeps `dll::Object`'s existing semantics.

`ABIX::wasm` is the C11/C++17 WASM profile surface: `CABI/WASM/ABI.h` defines the canonical value shapes and `abix_wasm_check_contract`; `CABI/WASM/Codec.h` provides allocation-free encode/decode for scalars, strings, spans, POD, handles, errors, interfaces and events; `CABI/WASM/Contract.h` provides `abix_wasm_contract_id` over the canonical `.wasmcontract` body. It links no runtime or MICS. See [`docs/abix/wasm-profile.md`](docs/abix/wasm-profile.md) and [`docs/abix/wasm-contract.md`](docs/abix/wasm-contract.md).

> **MICS 0.6.0 baseline:** the bundled MICS descriptors (`FieldInfo` / `FnInfo` / `BaseInfo`) changed layout and `cc::tag` moved to `SKL/ABIX/Util/AbiHash.h`. Rebuild every plugin and generated host against the same MICS revision; do not mix old descriptors with the new ones. `ABIX::loader` and `ABIX::contract` do not depend on MICS reflection.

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

**ABIX 0.6.0** — an unstable, pre-1.0 cross-language preview. The ABI model, the canonical `.abix` artifact, the AMC toolchain and the process-wide runtime support library are usable in real engineering:

- **ABI model and artifact**: `TypeID` / `LayoutHash` / `ABIHash`, canonical hashing, canonical layout encoding, and the `.abix` reader/writer (packed format version `400000`, CLE v2).
- **ABI workflow**: inspection, query, context, diff, compatibility classification, verification, adapter generation and `.abic.toml` configuration.
- **Metadata**: three modes, an embedded pointer-free Metadata Region, `.abix.meta`, a symbol server, and ELF / Mach-O / PE inspection.
- **Runtime**: type/function registry, native DLL binding, RCU hot reload, and the BinaryImage capability layer.
- **Interface**: non-intrusive contracts, proxies, static/dynamic discovery, leases and the Owner ABI.
- **AI tooling**: `amc context --format llm`, `amc-mcp`, structured `abix.error/1` errors, and an optional LLDB plugin.
- **Language providers**: C++ frontend/backend, Rust frontend/backend, and a Zig backend-only projection, delivered by the AMC toolchain.
- **Aue**: an experimental Lua boundary layer with differential conformance tests.

`ABIX 0.6.0` is the super-refactor release: it moves slow paths into versioned C ABI libraries, organizes the C surface under `SKL/ABIX/CABI/`, resets the internal ABI versions and keeps the hot paths header-only. `ABIX::loader`, `ABIX::contract`, `ABIX::lifetime` and `ABIX::wasm` can still be consumed independently of `libabix-runtime`; the `Function::call` / `LockGuard` fast paths remain inline. The `.abix` container remains `400000`; the runtime and table/manifest ABI versions are packed and require a rebuild. `ABIX 0.7.0` is additive: third-party loader backend, custom images and integrity.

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
- **ABIX 0.6.0 — Super refactor: packed internal ABIs, compiled slow paths, C ABI reset** (current; CABI organization, P1 handles, `LoadOptions` layout, `libabix-runtime-search` / `libabix-binary`, MICS 0.6.0 baseline)
- **ABIX 0.7.0 — Third-party loader backend and custom images** (planned; additive on 0.6.0)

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
