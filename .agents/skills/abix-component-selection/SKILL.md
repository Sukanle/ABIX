---
name: abix-component-selection
description: Use when the user is choosing between ABIX and alternatives, deciding whether to adopt ABIX, or selecting which ABIX components fit a native binary project. Produces an evidence-based fit and selection report, including "no ABIX component" as a valid outcome.
---

# ABIX Component Selection

## Objective

Recommend the **smallest viable component set** for a concrete native-binary problem, with explicit alternatives and exit criteria. "Adopt ABIX" is not a recommendation; a component, an adoption mode, and a proof of concept are.

## Inputs to collect

Ask only for what changes the decision. If the user cannot answer, mark it as an assumption.

| Area           | Questions                                                                                            |
| -------------- | ---------------------------------------------------------------------------------------------------- |
| Languages      | C, C++, Rust, Zig, other? Which compilers and standard libraries?                                    |
| Build          | CMake, Bazel, Meson, custom? Can the build run LLVM/Clang tools?                                     |
| Targets        | Linux, macOS, Windows, embedded, cross-compiled? Which architectures?                                |
| Boundaries     | Shared libraries, plugins, SDK, static libraries, cross-language, process boundary, none?            |
| Contract style | C function table, C++ virtuals, COM-like, custom plugin API, RPC?                                    |
| Versioning     | How are ABI versions declared, tested, and released today?                                           |
| Constraints    | No exceptions/RTTI, no STL across a boundary, allocator/CRT constraints, hot reload, static linking? |
| Operations     | Who owns build tooling? Can CI produce and archive artifacts?                                        |
| Pain           | ABI breaks, plugin crashes, binding drift, unsafe unload, missing metadata, slow integration?        |

## Step 1 — decompose the need

Do not compare products until the capability is named.

| Capability    | Question                                           | ABIX component                                             | Common alternatives                                         |
| ------------- | -------------------------------------------------- | ---------------------------------------------------------- | ----------------------------------------------------------- |
| Describe      | What is this ABI, in a machine-readable form?      | ABI model + AMC `.abix`                                    | DWARF/PDB, custom JSON, libabigail XML                      |
| Identify      | Is this the same type/layout/function?             | `TypeID` / `LayoutHash` / `ABIHash`                        | Compiler name mangling, custom hash, DWARF comparison       |
| Verify        | Did this change break compatibility?               | AMC `diff` / `compatibility` / `verify`                    | libabigail, ABI Compliance Checker, custom tests            |
| Bind          | How does a consumer call a provider?               | DLL binding (`Table` / `Function`)                         | `dlsym`/`GetProcAddress`, generated wrappers, C++ virtuals  |
| Discover      | How does a consumer find implementations?          | Interface `ModuleManifest` / `ModuleCatalog` / `Discovery` | `dlopen` + symbol convention, service locator, COM registry |
| Own / release | Who owns an object and how is it destroyed?        | Interface `Owner` ABI                                      | Reference counting, custom destroy callback, GC             |
| Unload        | How can a module unload while calls are in flight? | RCU + Interface lease / `dll::Object`                      | Refcount, hazard pointers, epoch reclamation, quiescence    |
| Project       | How does another language consume this ABI?        | AMC providers + ABIX-STD                                   | bindgen, cbindgen, SWIG, hand-written FFI                   |
| Pass data     | How do values cross a language/toolchain boundary? | ABIX-STD for native in-process calls                       | JSON/HTTP, Protobuf/FlatBuffers, gRPC, manual C structs     |
| Inspect       | How do we read a binary's ABI offline?             | Binary capability layer                                    | `readelf`/`objdump`, libbfd, custom parser                  |

If the answer is "none of these", ABIX is probably not the right tool.

## Step 2 — shortlist components

Default mappings:

- **Only need ABI compatibility checking** → AMC `.abix` + `diff`/`compatibility`/`verify`. No runtime component. Consider libabigail/ABICC if the problem is only "diff two ELF libraries" and no IR/contract/metadata is needed.
- **Non-intrusive polymorphism or plugin contracts** → Interface. Compare with C++ virtuals, ngcpp/proxy, COM, Wasm Component Model.
- **Cross-language bindings** → AMC language providers + ABIX-STD. Compare with bindgen/SWIG/cbindgen. Interface alone does not generate a foreign-language projection.
- **Stable C function table across DLLs** → DLL binding. Compare with a hand-written C ABI and `dlsym`.
- **Runtime type validation / generated metadata** → Metadata runtime + `runtime::TypeRegistry`. Compare with custom RTTI or generated tables.
- **Safe unload / hot reload** → RCU + Interface lease / `dll::Object`. Compare with refcount/quiescence.
- **Cross-language data types** → ABIX-STD only for native in-process calls. Compare with JSON/HTTP, Protobuf/FlatBuffers (wire), gRPC, and manual C structs (native ABI).
- **Offline binary inspection** → Binary capability. Compare with system binutils if portability/integration is not required.

Boundary rule: if cross-language data already travels through JSON/HTTP, that is a serialization/transport boundary, not an ABIX-STD boundary. Do not add ABIX-STD as a dependency or as a replacement. ABIX-STD applies when the call is a native in-process ABI call and both sides need a shared memory view plus explicit borrow/own/copy semantics. The two layers can coexist.

## Step 3 — hard constraints and disqualifiers

These override scores.

| Constraint                                                       | Consequence                                                                                                       |
| ---------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| No native binary boundary; one C++ toolchain, one type hierarchy | Virtual functions are likely enough; Interface adds ceremony                                                      |
| Cannot add any shared runtime library                            | In-process Interface can be header-only, but dynamic discovery/lease/RCU needs runtime support                    |
| Cannot use LLVM/Clang in the build                               | AMC's C++ frontend may be unavailable; hand-written Interface contracts or another frontend may be required       |
| Must work across a foreign toolchain/language                    | Do not pass STL types; use ABIX-STD or explicit marshalling                                                       |
| Malicious provider protection required                           | The Interface signature hash is not a security boundary; require signed artifacts/manifests and a separate design |
| No dynamic unload                                                | RCU and leases add complexity for no benefit                                                                      |
| Windows/MSVC parity required                                     | Verify current platform and toolchain status; do not infer from Linux                                             |
| Cross-language projection required                               | Interface alone is insufficient; AMC providers and ABIX-STD are part of the scope                                 |
| ABI must stay stable for years                                   | Add artifact versioning, CI verification, and a deprecation policy; ABIX does not replace governance              |

## Step 4 — score the shortlist

Score 1–5 (1 = poor fit, 5 = strong fit). Use weights as a starting point, then explain any override.

| Criterion                | Weight | What "5" means                                             |
| ------------------------ | -----: | ---------------------------------------------------------- |
| Problem fit              |    25% | Solves the named capability directly, not by analogy       |
| Boundary/toolchain match |    20% | Same DLL/language/toolchain boundary as the real system    |
| Integration cost         |    15% | Small, incremental, no build-system rewrite                |
| Runtime cost             |    10% | Native fast path preserved; overhead measured, not assumed |
| ABI/versioning safety    |    10% | Identity, compatibility, and rollback are explicit         |
| Language coverage        |    10% | Covers every language that must cross the boundary         |
| Operational maturity     |     5% | Build, CI, diagnostics, and release process are usable     |
| Exit cost / lock-in      |     5% | Contract can be replaced without rewriting providers       |

Do not sum scores and stop. A high total with a failed hard constraint is a rejection.

## Step 5 — decision patterns

| Situation                                                        | Recommendation                                                                   |
| ---------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| Single C++ codebase, no plugin/DLL/language boundary             | No ABIX component; keep virtual functions                                        |
| Same C++ toolchain, but a plugin boundary with a stable contract | Interface in-process; optional dynamic discovery later                           |
| Cross-DLL plugins, multiple implementations, versions            | Interface + `ModuleManifest` + `ModuleCatalog` + lease                           |
| Plugins can unload while calls are in flight                     | Interface lease + RCU; verify with a stress test                                 |
| Provider owns objects returned to the host                       | Interface + Owner ABI; never `delete` across the boundary                        |
| Only need "did v2 break v1?"                                     | AMC `.abix` baseline + `compatibility`/`verify`                                  |
| Need Rust/Zig consumers of a C++ library                         | AMC projection + ABIX-STD; Interface only if runtime polymorphism is also needed |
| Need a stable C ABI, no rich interfaces                          | DLL binding or a hand-written C table                                            |
| Need network or cross-process calls                              | ABIX is the wrong layer; use an RPC/IDL system                                   |
| Need portable sandboxed components                               | Wasm Component Model is the closer fit; ABIX describes native binaries           |

## Step 6 — deliverable

Use this template. Keep it short enough for a decision meeting.

```markdown
# ABIX Fit Report — <project>

## Context

- Languages/toolchains:
- Targets:
- Binary boundaries:
- Current ABI/versioning process:
- Constraints:

## Capability map

| Need | Evidence | ABIX component | Alternatives |
| ---- | -------- | -------------- | ------------ |

## Candidates

1. <component / alternative> — adoption mode, scope, dependencies
2. <component / alternative> — ...
3. Do nothing / keep current design — cost and risk

## Recommendation

- Component set:
- Adoption mode (in-process / runtime / generate-once / AMC build-time):
- Why not the alternatives:
- What is explicitly out of scope:

## Proof of concept

- One boundary:
- One contract:
- Success criteria:
- Failure criteria / rollback:

## Risks

| Risk | Likelihood | Impact | Mitigation |
| ---- | ---------- | ------ | ---------- |

## Unknowns

- ...
```

## Guardrails

- Compare at the same layer. ABIX IR is not a package manager; Interface is not gRPC; `.abix` is not DWARF.
- Do not recommend Interface merely because it is non-intrusive. Adoption cost is real.
- Do not recommend AMC as a runtime dependency; it is build-time only.
- Do not claim performance without a measurement plan. The repository's benchmark numbers are platform-specific.
- Do not claim security from a content hash. The signature check is drift detection.
- Do not hide the build-time cost of AMC (LLVM/Clang, provider setup, artifact generation).
- State "no ABIX component" when that is the honest answer.

## References

- [`references/decision-matrix.md`](references/decision-matrix.md) — capability-by-capability comparison.
- [`references/evaluation-template.md`](references/evaluation-template.md) — a fuller report template.
- [`../abix/SKILL.md`](../abix/SKILL.md) — component map and invariants.
- [`../abix-interface/SKILL.md`](../abix-interface/SKILL.md) — Interface standalone adoption.
- [`../abix-abi-governance/SKILL.md`](../abix-abi-governance/SKILL.md) — ABI diff/verify/CI.
- `docs/development/competitors.md` — the project's own competitive analysis.
