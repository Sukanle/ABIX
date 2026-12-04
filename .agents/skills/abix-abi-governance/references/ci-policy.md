# ABI CI Policy Template

A starting policy. Adapt thresholds to the project's release model.

## 1. Principles

- One baseline per `(library, target, ABI version)`.
- Compare like with like: same target, compiler family/version, flags, and configuration.
- `compatibility` answers "can this load safely?"; `verify` answers "did the frozen surface change?".
- A widening of the surface is a decision, not an accident.
- Artifacts and reports are retained with the release.

## 2. Pipeline

```text
checkout
  │
  ├─ build library (target matrix)
  │     │
  │     ├─ amc build        -> candidate .abix
  │     ├─ amc verify       -> frozen contract check
  │     └─ amc compatibility baseline candidate
  │
  ├─ tests (unit / integration / plugin)
  │
  ├─ ABI gate
  │     ├─ incompatible      -> fail
  │     ├─ map_compatible    -> require adapter + review
  │     ├─ additions         -> require review / version decision
  │     └─ identical/layout  -> pass
  │
  └─ archive artifact + report + metadata
```

## 3. Gates

| Gate               | Command                                       | Failure action                         |
| ------------------ | --------------------------------------------- | -------------------------------------- |
| Build artifact     | `amc build -c <config> -B <build>`            | Fail build                             |
| Frozen contract    | `amc verify -c <config> -B <build>`           | Fail; require explicit contract update |
| Compatibility      | `amc compatibility <baseline> <candidate>`    | Fail on exit 1 (`incompatible`)        |
| Diff report        | `amc diff <baseline> <candidate> -o <report>` | Attach to release; review map/addition |
| Tests              | project test suite                            | Fail                                   |
| Artifact retention | archive `.abix`, diff, metadata               | Missing artifact = incomplete release  |

## 4. Baseline management

- Store the baseline artifact in the repository, artifact registry, or release assets.
- Name it with library, target, ABI version, and build identity.
- Never overwrite a released baseline; add a new one.
- Keep the source `.abic.toml` and compiler/flags alongside the artifact.
- For binary-only validation, keep the metadata region and symbol mapping.

Example naming:

```text
abi/libfoo/2.3.0/linux-x86_64-gcc13/Release/libfoo.abix
abi/libfoo/2.3.0/windows-x86_64-msvc2022/Release/libfoo.abix
```

## 5. Change policy

| Change                 | Default policy                                               |
| ---------------------- | ------------------------------------------------------------ |
| `identical`            | Pass                                                         |
| `layout_compatible`    | Pass; note in release                                        |
| `map_compatible`       | Require generated adapter + tests + review                   |
| `incompatible`         | Block; bump ABI version or design an adapter                 |
| Added type/function    | Review; `verify` will flag it                                |
| Removed type/function  | Treat as breaking unless proven unused                       |
| Signature change       | Breaking; version the interface/function                     |
| Enum value change      | Review layout and compatibility                              |
| Safety metadata change | Separate from ABI compatibility; do not fold into one answer |

## 6. Platform matrix

Run the gate per target. Do not approve a release from one platform's artifact.

| Platform       | Compiler      | Artifact | Status |
| -------------- | ------------- | -------- | ------ |
| Linux x86_64   | GCC/Clang     |          |        |
| Linux aarch64  | GCC/Clang     |          |        |
| macOS arm64    | Apple Clang   |          |        |
| Windows x86_64 | MSVC / UCRT64 |          |        |

Record the actual supported matrix from the project's current docs; do not assume it.

## 7. Release checklist

- [ ] Artifact built for every supported target.
- [ ] `amc verify` passes or the contract change is approved.
- [ ] `amc compatibility` has no unexplained `incompatible`.
- [ ] `map_compatible` entries have adapters and tests.
- [ ] Added/removed surface is documented.
- [ ] Diff report attached to the release.
- [ ] Metadata mode chosen and archived.
- [ ] Symbol/build-id mapping published if release binaries are distributed.
- [ ] ABI version/deprecation policy updated.

## 8. Failure handling

1. Capture the diff/verify output.
2. Classify the change.
3. Decide: revert, version, adapt, or explicitly accept.
4. Record the decision and owner.
5. Add a regression test for the case.
6. Update the baseline only as part of the release decision.

## 9. What not to do

- Do not compare a debug and a release artifact as if they were the same ABI.
- Do not compare across targets or compilers without recording the difference.
- Do not hand-edit generated TypeIDs/signatures to make a diff pass.
- Do not treat `amc verify` additions as noise; they are surface changes.
- Do not use the Interface signature hash as a release security control.
- Do not archive only the diff report without the artifact that produced it.
