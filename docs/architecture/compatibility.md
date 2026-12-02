# ABI Identity & Compat

<p align="center">
  <a href="compatibility_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [Four identities](#four-identities)
- [ABI diff flow](#abi-diff-flow)
- [Compat kinds](#compatibility-kinds)
- [Load-time cross-module validation](#load-time-cross-module-validation)
- [Source origin](#source-origin)

</details>

ABIX separates identities that are often conflated. Keeping them distinct makes "is this the same type?" and "can I safely use this binary?" precise questions.

## Four identities

| ID             | Meaning                          | Question it answers                    |
| -------------- | -------------------------------- | -------------------------------------- |
| **TypeID**     | semantic type identity (128-bit) | is this the same type?                 |
| **LayoutHash** | physical layout identity         | is the memory layout compatible?       |
| **BuildID**    | binary build identity            | which artifact belongs to this binary? |
| **MetadataID** | metadata content identity        | is this metadata image intact?         |

Lookup chain:

```mermaid
graph LR
    A[Binary] --> B[BuildID] --> C[".abix"] --> D[MetadataID] --> E[TypeID] --> F[LayoutHash]
```

- `TypeID` is name-independent: two modules may spell the same type differently and still share a TypeID. Names are diagnostic only.
- `LayoutHash` covers size, alignment and field offsets/types — the part that actually decides whether a call is safe.
- `BuildID` comes from the ELF `.note.gnu.build-id` (or is injected); it indexes the symbol server.
- `MetadataID` is a hash over the metadata region content (desc + hash + names) and detects tampering.

## ABI diff flow

When comparing two ABIX artifacts, the tool loads both, queries each type and layout, and produces a per-type compatibility report:

```mermaid
sequenceDiagram
    participant User
    participant AMC
    participant OldABIX
    participant NewABIX
    participant Diff

    User->>AMC: compare(old, new)
    AMC->>OldABIX: load
    AMC->>NewABIX: load
    AMC->>Diff: compare ABI
    Diff->>OldABIX: query types/layouts
    Diff->>NewABIX: query types/layouts
    Diff-->>AMC: compatibility result
    AMC-->>User: ABI diff report
```

The diff result classifies each type into one of the compatibility kinds below.

## Compat kinds

`amc compatibility` and `amc query --compatible` classify each type:

| Kind                | Meaning                             |
| ------------------- | ----------------------------------- |
| `identical`         | same TypeID and same LayoutHash     |
| `layout_compatible` | same effective layout               |
| `map_compatible`    | layout differs but a mapping exists |
| `incompatible`      | no safe use without an adapter      |

`amc verify` is stricter: **any** difference — including _added_ types or functions — counts as drift, because widening the ABI surface must be an explicit decision.

## Load-time cross-module validation

When a `runtime::TypeRegistry` registers modules, the same TypeID must resolve to the same LayoutHash:

```mermaid
graph TD
    A["TypeID in ModuleA and ModuleB"] --> B{same layout?}
    B -->|yes| C["compatible, deduplicated"]
    B -->|no| D["layout_conflict (ABI conflict)"]
```

Compatible duplicates are shared; conflicting layouts are rejected. This is the runtime implementation of the ABI boundary.

## Source origin

For go-to-definition, `.abix` may carry an optional, debug-only `sources` section mapping `TypeID → file:line:column`. It is **excluded from `abi_hash`** — declaration sites are diagnostic, not ABI identity.
