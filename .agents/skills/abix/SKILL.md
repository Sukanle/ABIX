---
name: abix
description: Entry point for learning, analyzing, or adopting ABIX. Use when the user asks what ABIX is, wants the ABIX component map, needs a source-grounded reading path, or is unsure which ABIX capability fits a native C/C++/Rust/Zig problem. Routes to component selection, Interface, refactoring, and ABI governance skills.
---

# ABIX — Entry Point

## Objective

Build a correct, source-grounded model of ABIX, then route to the **smallest relevant component**. Do not answer component questions from general ABI knowledge alone. The repository is the authority; cite it when a claim matters.

## 60-second model

ABIX makes the native ABI an explicit, machine-readable, verifiable object:

```text
Source / Binary
      │
      ▼
AMC (separate build-time toolchain)
      │
      ▼
ABIX IR ──────────────► .abix / Metadata Region
      │
      └──────────────► ABIX Runtime ──► native call
```

- **ABIX** (this repository) provides the ABI model, identities, metadata runtime, native DLL binding, Interface contract layer, RCU lifecycle, ABIX-STD boundary types, binary inspection, and utilities.
- **AMC** is a separate repository and build-time toolchain: extraction, `.abix` generation, diff/verify/generate, language providers, MCP.
- **`.abix`** is the canonical serialized ABI artifact.
- ABIX establishes the ABI relationship at discovery/binding time; compatible calls then execute through the native ABI.

ABIX is **not** a VM, interpreter, RPC framework, universal object model, debug-information format, C ABI wrapper, compiler replacement, or pure reflection system.

## Layer map

| Layer                      | Responsibility                                            | Must not do                                           |
| -------------------------- | --------------------------------------------------------- | ----------------------------------------------------- |
| Language frontend / plugin | Parse a language and map it onto ABI facts                | Define ABI semantics                                  |
| AMC                        | Drive frontends, project, compare, verify, generate       | Become a runtime dependency                           |
| ABIX IR / model            | Identity, layout, functions, symbols, compatibility, maps | Become a multi-language type-mapping database         |
| `.abix` / Metadata Region  | Canonical, pointer-free serialization                     | Depend on absolute addresses                          |
| ABIX Runtime               | Consume ABI, bind, adapt, execute natively                | Redefine ABI semantics or introduce per-call dispatch |

Non-negotiable invariants:

1. **One source of ABI truth.** The runtime may project/cache the model but must not redefine it.
2. **Native execution.** Dynamic work belongs at discovery, binding, verification, and adaptation construction.
3. **No universal object model.** ABIX describes existing native types and binary contracts.
4. **Names are not identity.** `TypeID` and `LayoutHash` decide identity and layout; names are diagnostic.
5. **Keep identities separate.** `TypeID`, `LayoutHash`, `ABIHash`, `BuildID`, `MetadataID`, and `InterfaceId` answer different questions.
6. **Interfaces are contracts, not vtables.** `InterfaceId` never participates in `TypeID` / `LayoutHash` / `ABIHash`.

## Component catalog

Use this as a map, not a sales sheet. Detailed headers, dependencies, and "skip when" conditions are in [`references/component-map.md`](references/component-map.md).

| Component              | Public surface                                                                              | What it owns                                                                             | Typical use                                                                              |
| ---------------------- | ------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| ABI model and identity | `include/SKL/ABIX/Model/` (`ABI.h`, `Compat.h`, `Map.h`); namespace `skl::abix::model`      | `TypeId`, `LayoutHash`, canonical layout/ABI hashes, compatibility, field maps           | Compute/compare identities, validate layouts, build tooling                              |
| Metadata runtime       | `include/SKL/ABIX/Metadata/`, `include/SKL/ABIX/Runtime/TypeRegistry.h`                     | Module descriptors, versioned type registry, metadata projection                         | Runtime type lookup/validation; registering generated metadata                           |
| DLL binding            | `include/SKL/ABIX/DLL/` (`Object.h`, `Function.h`, `Export.h`), `Runtime/Closure.h`         | Stable C export table, typed function handles, closures, module load                     | Call C-style shared-library function tables; plugin ABI                                  |
| Interface              | `include/SKL/ABIX/Interface/`; namespace `skl::abix::poly`, owner ABI in `skl::abix::owner` | Interface identity, method slots, catalogs, proxies, module manifests, leases, owner ABI | Cross-DLL/cross-language non-intrusive polymorphism and plugins                          |
| ABIX-STD               | `include/SKL/ABIX/STD/`                                                                     | Native boundary primitives: span, string view, optional, result, owned views, callbacks  | Native in-process data crossing a foreign-language/toolchain boundary; not JSON/HTTP/RPC |
| RCU lifecycle          | `include/SKL/ABIX/RCU/`                                                                     | Epoch-based readers/writers and reclamation                                              | Safely unload modules while calls are in flight                                          |
| Binary capability      | `include/SKL/ABIX/Binary/` (`BinaryImage.h`, ELF, Mach-O, PE)                               | Format/target/sections/exports/capability queries                                        | Offline binary inspection and metadata-region lookup                                     |
| Bridge                 | `include/SKL/ABIX/Bridge/`                                                                  | Reflection-assisted adapter/dynamic invocation                                           | Dynamic call/adaptation demos and MICS integration                                       |
| Error and utilities    | `include/SKL/ABIX/Error/`, `include/SKL/ABIX/Util/`                                         | Status/error identity, hashing, logging, allocator, atomics                              | Shared runtime plumbing                                                                  |
| AMC (separate repo)    | `amc`, `amc-cpp`, `amc-rust`, `amc-zig`, `amc-dump`, `amc-mcp`                              | Build-time extraction, `.abix`, diff/verify/generate, language providers                 | ABI CI, cross-language bindings, artifact generation                                     |

**Boundary check for ABIX-STD:** ABIX-STD is not a serialization or transport layer and has no JSON/HTTP dependency. If cross-language data already crosses via JSON/HTTP/gRPC/Protobuf, keep that contract; ABIX-STD applies only when the call itself is a native in-process ABI call and you need borrowed/owned views instead of a serialized payload.

## Choose by symptom

| Symptom / need                                             | Start with                                   |
| ---------------------------------------------------------- | -------------------------------------------- |
| "Adding a virtual method breaks our plugin ABI"            | `abix-interface`                             |
| "We need C++/Rust/Zig plugins without forcing inheritance" | `abix-interface`                             |
| "Is library v2 ABI-compatible with v1?"                    | `abix-abi-governance`                        |
| "We want an ABI baseline in CI"                            | `abix-abi-governance`                        |
| "We load `.so`/`.dll` and call exported C functions"       | DLL binding, then `abix-component-selection` |
| "We need safe hot reload / unload while calls are running" | RCU + Interface lease or `dll::Object`       |
| "We pass strings/vectors across languages"                 | ABIX-STD + AMC projection                    |
| "We need runtime type validation from generated metadata"  | Metadata runtime + `runtime::TypeRegistry`   |
| "We need to inspect ELF/Mach-O/PE offline"                 | Binary capability                            |
| "We are not sure whether to adopt ABIX at all"             | `abix-component-selection`                   |
| "We need to migrate an existing codebase"                  | `abix-refactor`                              |

## Learning path

A 60–90 minute path that ends with a component decision is in [`references/learning-path.md`](references/learning-path.md). The short version:

1. `README.md` — Why ABIX, ABIX model, ABIX Interface, project structure.
2. `.agents/ABI-SPEC.md` §3–§12 — the normative model and identities.
3. `docs/abix/interface.md` — Interface quick start and API.
4. `docs/abix/without_amc.md` — what works without AMC and what changes.
5. `docs/architecture/compatibility.md` + `docs/abix/abix.md` — artifact and compatibility semantics.
6. The ABI governance workflow in `abix-abi-governance` if the user needs CI.

## External-AI analysis protocol

Use this order for any adoption/selection task. Do not skip to a recommendation.

1. **Establish repository facts.** Languages, build system, targets, shared libraries, plugin mechanism, public headers, current ABI/versioning process.
2. **Locate the boundary.** Process boundary, DLL boundary, language boundary, SDK boundary, or no boundary at all. ABIX only pays off where a native binary contract exists.
3. **Classify the need.** Describe, identify, verify, bind, discover, own, unload, project, or inspect.
4. **Match the smallest component.** Use the catalog above; check prerequisites and "skip when" conditions.
5. **Check constraints.** Toolchain, runtime dependencies, no-exception/no-RTTI policy, platform support, cross-language needs, hot reload, security model.
6. **Propose a proof of concept.** One boundary, one contract, one verification step. Avoid a repository-wide rewrite.
7. **Define evidence.** What test, artifact, benchmark, or diff proves the recommendation.
8. **State unknowns.** If a fact is not in the repository, say so; do not infer it from general ABI knowledge.

Report format:

```text
Facts (source):
- ...

Inferences:
- ...

Unknowns / assumptions:
- ...

Recommended component set:
- ...

Why not the alternatives:
- ...

Proof of concept:
- ...

Verification / exit criteria:
- ...
```

## Red lines for external AI

- Do not call ABIX a VM, RPC layer, object system, or drop-in compiler replacement.
- Do not merge `TypeID`, `LayoutHash`, `ABIHash`, and `InterfaceId` into one "hash".
- Do not recommend "adopt ABIX" as a whole when one component or no component fits.
- Do not treat AMC as a runtime dependency. AMC runs at build time.
- Do not use STL types across a foreign-language or foreign-toolchain boundary; use ABIX-STD boundary types or explicit marshalling.
- Do not claim the signature hash is a security boundary; it detects accidental drift, not a malicious provider.
- Do not assume Windows/macOS behavior from a Linux result. Check the current platform status and test matrix.
- Do not quote benchmark numbers without platform, compiler, and workload.

## Routing

| Skill                                                              | Use when                                                                |
| ------------------------------------------------------------------ | ----------------------------------------------------------------------- |
| [`abix-component-selection`](../abix-component-selection/SKILL.md) | Choosing between ABIX components or comparing ABIX with alternatives    |
| [`abix-interface`](../abix-interface/SKILL.md)                     | Evaluating/adopting Interface, including standalone use without AMC     |
| [`abix-refactor`](../abix-refactor/SKILL.md)                       | Planning and executing an incremental migration in an existing codebase |
| [`abix-abi-governance`](../abix-abi-governance/SKILL.md)           | ABI artifacts, diff/verify, CI policy, cross-language generation        |

## Evidence

See [`references/evidence-map.md`](references/evidence-map.md) for claim-to-source mappings. When this skill and the repository disagree, the repository wins; update the skill.
