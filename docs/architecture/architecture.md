# Architecture

<p align="center">
  <a href="architecture_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [Layers](#layers)
- [One source of ABI truth](#one-source-of-abi-truth)
- [Identity](#identity)
- [Metadata modes](#metadata-modes)
- [Execution model](#execution-model)
- [Repository layout](#repository-layout)

</details>

> The authoritative design map and invariants live in [`../../ARCHITECTURE.md`](../../.agents/ARCHITECTURE.md).

ABIX turns the ABI into an explicit, machine-readable object and keeps a single source of ABI truth across the toolchain and the runtime.

## Layers

```mermaid
graph TD
    LE["Language Ecosystem<br/>C / C++ / Rust / Zig / ..."] --> AMC
    AMC["AMC<br/>ABI Toolchain / Driver"] --> IR
    IR["ABIX IR<br/>ABI Semantic Representation"] --> ART[".abix<br/>ABI Artifact"]
    IR --> RT["ABIX Runtime<br/>Native Binding"]
    ART --> CI["CI / Package / Tools"]
    RT --> NB["Native Binary"]
```

- **ABIX IR** — the language-independent ABI model: types, fields, functions, parameters, symbols, hashes, compatibility and mapping records.
- **`.abix`** — the serialized, canonical artifact. See [`abix.md`](../abix/abix.md).
- **AMC** — extracts ABI from a language AST, projects/compares modules and generates native code. See [`amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md) and the [AMC repository](https://github.com/Sukanle/AMC).
- **ABIX Runtime** — consumes the ABI: registry, binding, dispatch, adaptation. See [`runtime.md`](runtime.md).

## Runtime Interaction

The following sequence shows how a typical inspect/diff operation flows through the system layers:

```mermaid
sequenceDiagram
    participant User
    participant AMC
    participant ABIX
    participant Binary
    participant Runtime

    User->>AMC: inspect / diff / generate
    AMC->>ABIX: parse / query metadata
    ABIX->>Binary: inspect ABI data
    Binary-->>ABIX: ABI metadata
    ABIX-->>AMC: structured ABI information
    AMC-->>User: result
```

This diagram only shows "who talks to whom"; implementation details live in the specialized documents for each layer.

## One source of ABI truth

> The runtime may use a **projection** of the ABI model, but must not independently redefine ABI semantics.

The same model drives every consumer. In the current workspace ABIX is a set of C++23 module packages plus five stable C ABI libraries. The state owners are split by responsibility; the stateless C++ layer is compiled per consumer and owns no process-wide singleton. The AMC repository owns its artifact libraries and shares exactly one parser across its tools:

| Artifact / package                             | Owner | Responsibility                                                            |
| ---------------------------------------------- | ----- | ------------------------------------------------------------------------- |
| `libstate.so` / `abix.state`                   | ABIX  | allocator table and one RCU domain (`abix_allocator_*`, `abix_runtime_*`) |
| `libruntime-capi.so` / `abix.runtime-capi`     | ABIX  | hash-index build/lookup and slot pool                                     |
| `libinterface-capi.so` / `abix.interface-capi` | ABIX  | interface catalog, lease and discovery                                    |
| `libbinary-capi.so` / `abix.binary-capi`       | ABIX  | ELF / Mach-O / PE parser                                                  |
| `libloader-capi.so` / `abix.loader-capi`       | ABIX  | OS loader, loader backends, resolvers and integrity providers             |
| `abix.rcu`                                     | ABIX  | stateless `DomainProxy` / `DomainGuard` C++ handle                        |
| `abix.proxy`                                   | ABIX  | stateless `View` / `Ref` / `Proxy` / `find_expected` layer                |
| `libabix-format`                               | AMC   | `.abix` v4 read/write, hashing, canonical form, ELF reader                |
| `libabix-abi`                                  | AMC   | `TypeID`/`LayoutHash` comparison, compatibility diff                      |
| `libabix-metadata`                             | AMC   | Metadata Region serialize/parse/materialize, context, query               |
| `libabix-tools`                                | AMC   | Lua contract generation, symbol store                                     |

`amc-core` is an aggregate over the AMC libraries for the executables.

## Identity

ABIX separates four identities that are frequently conflated:

| ID             | Meaning                   | Use                                |
| -------------- | ------------------------- | ---------------------------------- |
| **TypeID**     | semantic type identity    | "is this the same type?"           |
| **LayoutHash** | physical layout identity  | "is the memory layout compatible?" |
| **BuildID**    | binary build identity     | locate the matching artifact       |
| **MetadataID** | metadata content identity | dedup / integrity                  |

Lookup chain: `Binary → BuildID → .abix → MetadataID → TypeID → LayoutHash`. See [`compatibility.md`](compatibility.md).

## Metadata modes

ABIX metadata has three consumption modes, from richest to most compact:

```mermaid
graph TD
    A[".abix (full artifact)"] -->|projection| B["Metadata Region (embedded, pointer-free, mmap-able)"]
    B -->|materialization| C["Runtime Descriptor (pointer-rich, hot path)"]
```

- The **Region** is offset-based and relocation-free; it can be shipped as a file, embedded in an ELF section, or mmap'd by an offline parser.
- The **Runtime Descriptor** is a one-time materialization of the Region at initialization; after that the hot path is close to a static ABI.

See [`metadata_modes.md`](../abix/metadata_modes.md).

## Execution model

ABIX is **not** a VM, RPC framework or universal object runtime. For a compatible native function, ABIX establishes the relationship and then executes through the native ABI:

```mermaid
graph LR
    A[discover] --> B[verify] --> C[identify] --> D[bind] --> E[adapt] --> F["native call"]
```

## Repository layout

```text
ABIX (mcpp workspace)
├── packages/     C++23 module packages (cabi, macros, utils-core, utils, state, rcu, runtime,
│                 runtime-capi, interface, interface-capi, binary, binary-capi, loader,
│                 loader-capi, plugin, proxy, dll, ...)
├── docs/         specification, guides, API and architecture
├── scripts/      ABI surface checks and utilities
├── memory/       migration notes
└── MICS/         reflection submodule
```
