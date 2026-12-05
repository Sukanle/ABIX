# ABIX Evidence Map

Use this table to ground claims about ABIX. When a claim is not listed, search the repository before asserting it.

| Claim                                                                                    | Evidence                                                                                                                |
| ---------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| ABIX treats the native ABI as an explicit, verifiable object                             | `README.md` "Why ABIX?", "The ABIX Model"; `.agents/ARCHITECTURE.md` §1–§3                                              |
| ABIX is not a VM / interpreter / RPC / universal object model                            | `.agents/AGENTS.md` §1.2–§1.3; `.agents/ARCHITECTURE.md` §4.2–§4.3; `README.md` "What ABIX Is Not"                      |
| Compatible calls stay on the native fast path                                            | `.agents/ARCHITECTURE.md` §4.2; `docs/architecture/runtime.md` "Function Invocation Sequence"                           |
| The runtime must not redefine ABI semantics                                              | `.agents/AGENTS.md` §1.1, §1.4; `.agents/ARCHITECTURE.md` §4.1                                                          |
| `TypeID` is nominal for user-defined types, structural for primitives                    | `.agents/ABI-SPEC.md` §4                                                                                                |
| `LayoutHash` is the physical layout identity and is name-independent                     | `.agents/ABI-SPEC.md` §5                                                                                                |
| `LayoutHash` is Canonical Layout Encoding v2                                             | `.agents/ABI-SPEC.md` §5, §11.2; `docs/abix/without_amc.md` "One engine, distinct identities"                           |
| `TypeID`, `LayoutHash`, `ABIHash`, `BuildID`, `MetadataID` are distinct                  | `docs/architecture/compatibility.md` "Four identities"                                                                  |
| `InterfaceId` is a content hash over name, version, ordered method signatures            | `docs/abix/interface.md` "Why an interface ABI, not a vtable ABI"; `include/SKL/ABIX/Interface/Contract.h`              |
| Interface identity never participates in `TypeID` / `LayoutHash` / `ABIHash`             | `docs/abix/interface.md`; `include/SKL/ABIX/Interface/Contract.h` header comment                                        |
| Interface methods are identified by `(interface_id, slot)` and signature-checked at bind | `docs/abix/interface.md` "Why an interface ABI..."; `Proxy.h` / `Ref.h` API tables                                      |
| Interface `resolve()` is the only lookup; later calls are native indirect calls          | `docs/abix/interface.md` "Quick start", "Binding-time resolution, native call"; `InterfaceRef::lookup_count` diagnostic |
| Interface can be used without AMC                                                        | `docs/abix/without_amc.md` "What works with ABIX alone"                                                                 |
| Contract headers are header-only and do not include `Runtime/*`, `DLL/*`, `RCU/*`        | `docs/abix/without_amc.md`; header include checks in `include/SKL/ABIX/Interface/`                                      |
| `Interface/Interface.h` is the umbrella and also pulls discovery/loader headers          | `include/SKL/ABIX/Interface/Interface.h` includes `Discovery.h`, which includes `DLL/Object.h` and `Runtime/ModuleId.h` |
| Dynamic discovery uses one fixed entry `abix_module_query`                               | `docs/abix/interface.md` "Dynamic discovery across a module boundary"; `Module.h`                                       |
| Module leases keep a module loaded while a binding/object is alive                       | `docs/abix/interface.md` "Lease.h"; `docs/abix/lease.md`                                                                |
| Owner ABI formalizes borrowed / owned / copied and release returns to the creator        | `docs/abix/interface.md` "Owner ABI"; `Owner.h`                                                                         |
| Signature hash detects accidental drift, not a malicious provider                        | `docs/abix/interface.md` "Signature trust model (SIG-02)"; `Contract.h` comment                                         |
| STL types are allowed inside one C++ toolchain but forbidden at a foreign boundary       | `docs/abix/without_amc.md` "STL types..."                                                                               |
| ABIX-STD defines borrow/owned/copy contracts, not a replacement STL                      | `docs/abix/std.md`; `.agents/ABI-SPEC.md` §9.1                                                                          |
| `amc verify` treats any difference, including added types/functions, as drift            | `docs/getting-started/getting-started.md` §5; `docs/architecture/compatibility.md`                                      |
| AMC is a separate repository and build-time toolchain, not a runtime dependency          | `README.md` "AMC"; `docs/getting-started/getting-started.md` §2; `docs/abix/without_amc.md`                             |
| Runtime-only package is `ABIX::runtime` and does not require AMC/LLVM/fmt                | `README.md` "CMake package"; `CMakeLists.txt` `ABIX_BUILD_RUNTIME_ONLY`; `docs/abix/without_amc.md`                     |
| `ABIX::runtime` is an umbrella over `libabix-runtime-rcu` and `libabix-runtime-pool`     | `README.md` "Architecture"; `CMakeLists.txt` runtime targets                                                            |
| C consumers use `ABIX::c` and `SKL/ABIX/CAPI.h`                                          | `CMakeLists.txt` `abix-c`; `CHANGELOG.md` "ABIX::c"; `include/SKL/ABIX/CAPI.h`                                          |
| Runtime is built with no exceptions/RTTI by default                                      | `README.md` "Runtime build contract"; `CMakeLists.txt` options                                                          |
| Debug / RelWithDebInfo / Release metadata modes exist                                    | `docs/abix/metadata_modes.md`                                                                                           |
| RelWithDebInfo and Release binaries are bit-identical                                    | `docs/abix/metadata_modes.md` "Three Modes Overview"                                                                    |
| One `.abix` describes one target (Model B)                                               | `docs/development/type-model.md` "Decision: one artifact per target"                                                    |
| Platform support must be checked, not assumed                                            | `README.md`, `docs/README.md`, `.agents/ROADMAP.md`; platform status has changed across releases                        |
| Benchmark numbers are platform/compiler/workload-specific                                | `docs/benchmark/benchmark.md` §1, §4                                                                                    |
| `docs/ai/ai.md` is positioning, not an API contract                                      | `docs/ai/ai.md` "Positioning Statement"; `docs/README.md` AI section                                                    |

## How to resolve a disagreement

1. Find the normative source in `.agents/ABI-SPEC.md`.
2. Check `.agents/ARCHITECTURE.md` invariants.
3. Check `docs/` for the detailed behavior.
4. Check the implementation only as evidence of the current state.
5. If the implementation and `ABI-SPEC.md` conflict, the specification wins unless the change is explicitly a spec change.

## Claims that need a repository check before use

- Exact platform support for a feature (Linux / macOS / Windows, MSVC / GCC / Clang).
- Exact `.abix` format version and section layout.
- Exact C ABI symbol names and struct layouts.
- Exact benchmark numbers.
- Exact AMC CLI flags and provider capabilities (AMC is a separate repository).
- Whether a specific header is header-only in the current release.
- Whether a generated projection is available for a given language/type.

State the uncertainty rather than guessing.
