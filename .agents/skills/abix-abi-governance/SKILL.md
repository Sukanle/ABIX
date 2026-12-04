---
name: abix-abi-governance
description: Use when the user needs ABI artifacts, ABI diff/compatibility/verification, CI gates, or cross-language projections with AMC and ABIX. Covers the build-time workflow, identity semantics, compatibility policy, metadata modes, and what AMC does not do.
---

# ABIX ABI Governance

## Objective

Make ABI evolution explicit and verifiable: produce an `.abix` artifact for a target, compare it with a baseline, classify the change, and gate the release. This is a **build-time** workflow; AMC is not a runtime dependency.

## Scope and boundary

| Layer                | Owns                                                                                                               |
| -------------------- | ------------------------------------------------------------------------------------------------------------------ |
| ABIX                 | ABI model, identities, runtime projection, Interface, DLL binding, STD, RCU                                        |
| AMC (separate repo)  | Source/binary extraction, `.abix`, diff, compatibility, verify, generate, language providers, metadata region, MCP |
| `.abix`              | Canonical artifact for one target                                                                                  |
| Generated projection | C++/Rust/Zig/Lua headers/adapters, metadata descriptors                                                            |

If AMC is not installed, do not invent commands or flags. Verify the current AMC CLI in its repository or `--help`. The commands below are the documented workflow, not a guarantee for an older/newer AMC build.

## Identity model

| Identity                   | Answers                                     | Notes                                                         |
| -------------------------- | ------------------------------------------- | ------------------------------------------------------------- |
| `TypeID`                   | Is this the same type?                      | Nominal for user-defined types; ABI descriptor for primitives |
| `LayoutHash`               | Is the memory layout compatible?            | Name-independent; Canonical Layout Encoding v2                |
| `SignatureHash` / call ABI | Do these function signatures agree?         | Method identity vs call ABI are distinct                      |
| `ABIHash`                  | What is the module-level artifact identity? | Artifact-level                                                |
| `BuildID`                  | Which binary does this artifact belong to?  | ELF `.note.gnu.build-id` or injected                          |
| `MetadataID`               | Is the metadata image intact?               | Hash over the metadata region                                 |

Do not collapse these into one value. A type can keep its `TypeID` while its layout changes; a method's logical identity does not prove that two calling conventions are interchangeable.

## Workflow

### 1. Define the public surface

Create an `.abic.toml` with the package identity, import flags/files/symbols, and export output. Keep the surface intentional: expose the stable ABI, not every internal type.

```toml
[package]
name = "math_api"
version = "1.0"

[[import]]
language = "cpp"
flags = ["-std=c++17"]
files = ["math_api.hpp"]
symbols = ["math::add", "math::Point"]

[[export]]
output = "build/math_api.abix"
```

### 2. Build the artifact

```bash
amc build -c math_api.abic.toml -B build
```

This produces the artifact (and, depending on configuration, a metadata sidecar). Build one artifact **per target**; ABI widths and formats are resolved for that target.

### 3. Inspect and query

```bash
amc inspect build/build/math_api.abix
amc query build/build/math_api.abix --type math::Point --layout
amc query build/build/math_api.abix --function math::add --format json
amc context build/build/math_api.abix --format llm
```

`amc context --format llm` is the dense, index-addressable form for AI consumption. It is still grounded in the artifact, not a substitute for it.

### 4. Compare

```bash
amc diff v1.abix v2.abix
amc compatibility v1.abix v2.abix       # exit 1 when incompatible
```

Classification:

| Kind                | Meaning                             | Policy                                         |
| ------------------- | ----------------------------------- | ---------------------------------------------- |
| `identical`         | Same `TypeID` and `LayoutHash`      | Accept                                         |
| `layout_compatible` | Same effective layout               | Accept, document                               |
| `map_compatible`    | Layout differs but a mapping exists | Accept only with a generated adapter and tests |
| `incompatible`      | No safe use without an adapter      | Block or version the boundary                  |

### 5. Verify the frozen contract

```bash
amc verify -c math_api.abic.toml -B build
amc verify v1.abix v2.abix --format diagnostics
```

`amc verify` is stricter than `amc compatibility`: **any** difference, including added types or functions, counts as drift, because widening the ABI surface must be an explicit decision.

### 6. Generate

```bash
amc generate build/build/math_api.abix -l cpp -o generated.hpp
amc generate build/build/math_api.abix -l rust -o gen/
amc generate build/build/math_api.abix -l zig  -o gen/
```

Generated C++ can include descriptors for `runtime::TypeRegistry`; other backends project the same artifact. For cross-language data, use ABIX-STD boundary types and `[[adapt]]` / `[[view]]` rather than exposing STL layouts.

### 7. Metadata region and symbol server

```bash
amc metadata build/build/math_api.abix -o math_api.abixmeta
amc metadata --verify math_api.abixmeta
amc metadata --from-elf libfoo.so --format json
amc publish libfoo.so --root ~/.abix/symbols
amc fetch libfoo.so -o libfoo.abixmeta
```

Metadata modes:

| Mode           | TypeDescriptor   | Names                  | `.abix`             | Use                          |
| -------------- | ---------------- | ---------------------- | ------------------- | ---------------------------- |
| Debug          | 72 B with `name` | Embedded `.abix.names` | Optional            | Development / step debugging |
| RelWithDebInfo | 56 B, no `name`  | Standalone `.abix`     | Archive             | Staging / crash analysis     |
| Release        | 56 B, no `name`  | None                   | Archive recommended | Production                   |

RelWithDebInfo and Release binaries are bit-identical; the difference is whether the `.abix` is archived.

## CI policy

A minimal gate:

1. Build the artifact for every supported target.
2. Compare against the baseline artifact for that target.
3. Fail on `incompatible`; require review for `map_compatible` and added surface.
4. Run `amc verify` against the frozen contract.
5. Archive the artifact and the diff report.
6. Publish/retain symbol metadata for release binaries.

Do not compare artifacts from different targets as if they were the same ABI. Do not use a Linux baseline to approve a Windows release.

## What AMC/ABIX does not do

- It does not resolve packages or dependencies (Conan/vcpkg do).
- It does not define a wire format for network RPC (gRPC/Protobuf do).
- It does not replace the compiler, linker, or debug information.
- It does not enforce safety annotations at runtime; v0.3.x safety metadata is advisory.
- It does not turn a content hash into a security boundary; signed artifacts/manifests are a separate design.

## Output: ABI impact report

```markdown
# ABI Impact — <library> <old> → <new>

## Artifacts

- Baseline:
- Candidate:
- Target/compiler:

## Result

- Classification: identical / layout_compatible / map_compatible / incompatible
- Breaking changes:
- Additions:
- Removed:

## Evidence

- `amc diff`:
- `amc compatibility`:
- `amc verify`:
- Tests:

## Decision

- Accept / adapt / version / block
- Required actions:
- Owner:
```

## References

- [`references/amc-workflow.md`](references/amc-workflow.md) — command-by-command workflow and configuration notes.
- [`references/ci-policy.md`](references/ci-policy.md) — pipeline and gate template.
- `docs/getting-started/getting-started.md` — the documented walkthrough.
- `docs/abix/abix.md` — artifact format.
- `docs/architecture/compatibility.md` — identity and compatibility semantics.
- `docs/abix/metadata_modes.md` — metadata modes.
- `docs/abix/safety.md` — advisory safety metadata.
- AMC repository: <https://github.com/Sukanle/AMC>
