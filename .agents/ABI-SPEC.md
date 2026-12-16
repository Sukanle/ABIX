# ABI-SPEC.md — ABIX ABI Specification

> This is the normative description of what a legal ABIX ABI is. When implementation behaviour conflicts with this document, the implementation is considered incorrect unless the specification is intentionally being changed (see [Precedence](#0-precedence)).

Byte-level encoding lives in [`docs/abix.md`](../docs/abix/abix.md); the build configuration in the AMC repository's [`docs/abic/abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md).

## 0. Precedence

```text
ABI-SPEC.md  >  ARCHITECTURE.md  >  LANGUAGE-PLUGIN.md  >  docs/  >  implementation
```

The implementation is evidence of the current state, not the definition of intended ABI semantics. A change to any rule below is an **ABI semantic change** and must update this document, [`ARCHITECTURE.md`](ARCHITECTURE.md) and tests.

## 1. Scope

This specification defines:

- the ABI semantic model (types, layouts, functions, symbols, modules);
- the identities used to compare and locate ABI facts;
- the compatibility rules;
- the canonical representation and its encoding rules;
- versioning and extension rules.

It does not define a language, an object model, an execution engine, or a debug-information format.

## 2. Terminology

| Term          | Meaning                                                                                               |
| ------------- | ----------------------------------------------------------------------------------------------------- |
| **Type**      | a native type as seen at the ABI: primitive, enum, record, pointer, array, function, namespace, alias |
| **Field**     | a named, offset-addressable member of a record                                                        |
| **Layout**    | size, alignment and field placement of a type                                                         |
| **Function**  | a callable ABI entity with a signature and calling convention                                         |
| **Parameter** | an ordered function input                                                                             |
| **Symbol**    | a named entry point mapping to a type, field or function                                              |
| **Module**    | a set of ABI facts for one artifact                                                                   |
| **Artifact**  | the serialized form of a module (`.abix`)                                                             |

## 3. ABI Model

A module is a set of records:

```text
Module
 ├── identity        package, target, compiler, calling convention
 ├── types[]         + fields[]
 ├── functions[]     + parameters[]
 ├── symbols[]
 ├── hashes[]        TypeID / LayoutHash / SignatureHash / ABIHash
 ├── compatibility[] (comparison results)
 └── maps[]          (field-level mapping between two layouts)
```

## 4. Type Identity (TypeID)

- `TypeID` is a 128-bit value identifying a type semantically.
- `TypeID` is **nominal for user-defined types**: a primitive uses an ABI descriptor, while a record/enum/alias uses its canonical qualified name. Renaming a nominal type therefore changes its `TypeID`.
- `LayoutHash` (§5) is the structural identity. Two differently named types may have the same `LayoutHash`, and compatibility may classify them as `layout_compatible`; that does not make their `TypeID`s equal.
- `TypeID` must be stable across builds, machines and translation units for the same semantic type.
- A zero `TypeID` is invalid.
- Two distinct types must not share a `TypeID` within one module.

The derivation of a `TypeID` depends on how much of the type's semantics is determined by its ABI:

- **Scalar / primitive types** are identified by an **ABI descriptor**: kind, size, alignment, and — where they change the ABI — signedness (integers, and the implementation-defined `char` / `wchar_t`) or floating-point format (IEEE binary16/32/64/128, x87 80-bit, PowerPC double-double, ...). The source spelling is excluded, so `int` / `int32_t`, `long` / `long long` (LP64), and a 64-bit C `double` / Rust `f64` on the same target share one `TypeID`. `bool`, and each character type — `char`, `signed char`, `unsigned char`, `char8_t`, `char16_t`, `char32_t`, `wchar_t` — is a distinct ABI kind; plain `char` and `wchar_t` carry their target-defined signedness, so a signed and an unsigned `char` never merge.
- **Nominal types** (`record`, `enumeration`, `alias`, `namespace_type`) are identified by their canonical qualified name. Two distinct nominal types must not be merged merely because their layouts happen to match; physical equivalence is expressed through `LayoutHash` (§5) instead.

A primitive and a nominal type may still be ABI-compatible; that is decided by `LayoutHash` and the compatibility rules (§12), never by the spelling.

## 5. Layout Identity (LayoutHash)

- `LayoutHash` is a 128-bit value identifying the **physical layout** of a type.
- It is derived from the type kind, primitive ABI descriptor, size, alignment, array count, and each field's **structural layout hash**, offset and ABI flags. It does not contain the nominal `TypeID`.
- Two types with the same structural layout are layout compatible, even if their canonical names (and therefore `TypeID`s) differ.
- Same `TypeID`, different `LayoutHash` is an **ABI conflict**.
- `LayoutHash` must be **independent of the source spelling and nominal name**: two ABI-equal types declared under different names must hash to the same layout. Primitive kinds keep integer/float/pointer distinctions through `primitive_abi`.
- `LayoutHash` is the Canonical Layout Encoding v2 value (§11.2); there is no separate runtime-local layout digest.
- A concrete type with size or alignment zero is invalid.

## 6. Function ABI

A function record carries:

- `owner_type` (zero for a free/namespace function);
- `signature` (`SignatureHash`);
- `return_type` (`TypeID`);
- ordered `parameters[]` with their `TypeID`s;
- `calling_convention`;
- flags.

A function is identified at the ABI by its signature, not its name. Parameter order is significant. A function whose return type is zero is invalid.

### 6.1 Error boundary

A function may carry an optional **error-boundary contract** describing how it reports success/failure and where the result value is carried: the status source (the return value, a parameter, or a field of a returned aggregate), the status value that means success, and where the result is carried. It lets a consumer turn a bare C status code into a typed result (`Result<T, E>`).

The status source is one of:

- `return_value` — the whole return value is the status, and the result is a parameter (or the return value itself);
- `parameter` — a parameter carries the status, and the return value is the result;
- `return_field` — the return value is an aggregate carrying the status in one field and the value in another (the ABIX-STD `Result` layout); the recorded status/value indices are field indices within the returned record. This is how an `abix_result_*` return binds to the error boundary without an out-parameter.

The contract is a **semantic contract, not a layout fact**: it does not change `TypeID`, `LayoutHash` or `ABIHash`, and a module without it is fully valid (every function is then "no declared error boundary"). It never permits a language-native unwinding mechanism (C++ exception, Rust panic) to cross the ABI boundary; the producing side converts it to the declared status.

The error-boundary contract is one current ABIX semantic contract; it is not an ABI-level v1/v2 compatibility series. The `.abic.toml` input mapping is owned by AMC: its v1/v2 schema versions are toolchain concerns and do not create ABIX ABI versions. A reader must not infer ABIX semantics from an input mapping it does not understand; AMC may reject an older mapping and require migration. Within the contract, optional extension records may carry their own version, and a reader may skip an unknown extension version it does not understand.

A status other than `success` is a failure, including an unknown status, and an absent contract must not be inferred.

### 6.2 Error identity

The `[[error]]` contract defines where status and payload travel; it does not define how a failure is identified. When a failure must be stored, compared or transported across a DSO or language boundary, it uses the fixed-layout ABIX `ErrorCode`:

```cpp
struct ErrorCode final {
    std::uint64_t domain;
    std::int32_t value;
    std::uint32_t reserved;   // ErrorCode layout v1: must be 0
};
```

- `sizeof(ErrorCode) == 16`, `alignof(ErrorCode) == 8`; field offsets are `0`, `8`, `12`.
- It is standard-layout and trivially copyable, with no exceptions, RTTI, pointers, strings or allocator.
- `value == 0` is success; a non-zero `value` requires a non-zero `domain`; `domain == 0` may only appear with `value == 0`.
- `reserved` is not part of identity and must be zero in ErrorCode layout v1.
- Unknown values are preserved numerically; they are never folded into success or a generic `unknown` sentinel.
- A saved code stays valid after the producing module unloads; it carries no module handle or owned text.
- Domains use the EPCD-compatible owner/module/local layout: owner bits `63..60`, module bits `59..48`, local bits `47..0`. ABIX uses the SKL owner (`1`), module `0x002` and local ids `1..5` (`call`, `interface`, `module`, `manifest`, `lifecycle`). Allocated ids are permanent.
- The host status enums remain the primary API. `to_error_code()` is a `constexpr`, allocation-free boundary mapping; a subsystem success maps to canonical `success()` (`{0, 0, 0}`).
- EPCD interoperability converts field by field and zeroes `reserved`; ABIX Runtime does not include EPCD.
- Error identity does not change `TypeID`, `LayoutHash` or `ABIHash`.

The normative allocation table, language mapping and lifecycle rules are in [`memory/error-abi.md`](../memory/error-abi.md).

## 7. Symbol Identity

- A `Symbol` maps a name to a type, field or function by index.
- Symbols are a **name → ABI fact** index for humans and tools.
- Symbols are not ABI identity and must not participate in compatibility decisions.

## 8. Calling Convention

- The calling convention is part of the function ABI and must match for two functions to be interchangeable.
- `0` means unspecified/default; concrete frontends assign the language's convention code.
- A calling-convention mismatch is incompatible, even when layouts match.

## 9. Ownership

Ownership is a **contract about how an ABI interaction is used**, not a fixed property of a type: the same type may be borrowed by one function and owned by another. It is declared, never inferred.

A module may carry an optional ownership contract:

- **release policies** — a value type and the entry points that create and release it;
- **per-interaction modes** — for a parameter or return value, one of `borrowed` (non-owning view), `owned` (receiver releases through the declared release entry point) or `copy` (independent data from an explicit copy), plus a reference to the release entry point for `owned` returns.

Rules:

- Ownership is a contract, not a layout fact: it does **not** participate in `TypeID`, `LayoutHash` or `ABIHash`, and it never changes the meaning of an existing record.
- An absent contract means `unspecified`; a reader must not infer `borrowed` or `owned` from the absence of a record.
- An `owned` interaction must reference an available release entry point; a contract without one is rejected rather than assumed safe.
- A module without ownership records is fully valid.

Because it is optional and additive, ownership differences are not part of the compatibility classification; `amc verify` reports them as separate `ownership_changed` drift and never folds them into a single "ABI compatible" answer. Error-boundary differences are reported the same way as `error_boundary_changed`.

### 9.1 ABIX-STD

**ABIX-STD** is the standard cross-language ABI primitive layer. It is not a replacement STL: it defines a small set of ABI types and contracts that different languages can consume without each re-inventing a library interface. The ownership contract above is the ABIX-STD ownership vocabulary.

The three data-passing semantics are:

- **borrow** — a non-owning view; the receiver must not release the data, and it is valid only while the producer keeps it alive;
- **owned** — the receiver takes ownership and releases through the producer's declared release entry point;
- **copy** — independent data produced by an explicit copy.

The first ABIX-STD primitive is a **borrowed span** (`abix_span_i32`): a plain two-field POD `{ const int32_t *data; uint64_t len; }` whose layout is identical in every language. ABIX records concrete instantiations (one span type per element type), not generic parameters; generic instantiation is a frontend concern (see [`LANGUAGE-PLUGIN.md`](LANGUAGE-PLUGIN.md)).

ABIX-STD types are ordinary ABIX types: their `TypeID`/`LayoutHash` come from the shared rules, and the borrow/owned/copy semantics are carried by the ownership contract, never by the layout.

ABIX-STD is organized in three layers, and standardizes **boundary protocols, not container implementations**:

1. **ABIX Core** records ABI facts (layout, pointers, length, alignment, calling convention, type identity) and does not embed any language's containers.
2. **ABIX-STD contracts** define a few composable interoperability contracts.
3. **Language adapters and AMC** map each language's types to a contract and generate thin adapters, copies or conversions at the boundary.

Contracts are matched by **capability**, not by container name: a type is mapped by whether it can prove the required capability (contiguous storage, a release entry point, safe copying), never by a name-based table such as `vector ↔ Vec ↔ ArrayList`. Capability must be proven by a trusted frontend, an explicit declaration, or verified metadata -- never inferred from a name.

| Priority | Contracts                                                            |
| -------- | -------------------------------------------------------------------- |
| P0       | sequence view, string view, opaque handle, ownership, error boundary |
| P1       | optional, result, callback, generic range                            |
| P2       | map, set, deque, complex graphs, language-specific containers        |

P2 types are not given a unified implementation: they are exposed through `Opaque` handles with accessors, capability adapters, or explicit copies. A `std::vector<T>` is not a container contract of its own: AMC reads `data()` and `size()` through accessors and lowers it to a `SequenceView<T>` when the element type, layout, borrowing lifetime and invalidation conditions allow; otherwise it uses `Opaque` or an explicit copy. Nothing is claimed to be zero-copy merely because a name or an API looks similar.

The P0 contracts (sequence view, string view, opaque handle, ownership, error boundary) and the P1 contracts (optional, result, callback, range) are each matched by **capability** — shape plus element `TypeID` — never by name:

- `optional` = `{ uint32_t discriminant; uint32_t reserved; alignas(T) T value; }`; only `0` (None) and `1` (Some) are valid, a non-zero `reserved` fails closed, and `value` must not be read when the discriminant is `0`;
- `result` = `{ int32_t status; uint32_t reserved; alignas(T) T value; }` (reuses the error-boundary idea); `status` is a transport status, not the 16-byte `ErrorCode`, a non-zero `reserved` fails closed, and the `[[error]]` contract selects the success value;
- `callback` = `{ function entry; opaque context }`;
- `range` = a non-contiguous container exposed through length + indexed-access accessors (no contiguous-memory assumption).

The string view is `abix_str8/16/32 = { const CodeUnit *data; uint64_t len; uint32_t encoding; uint32_t flags; }` on the wire:

```text
0 utf8       1 utf16le   2 utf16be   3 utf32le   4 utf32be
5 ascii      6 cp1252    7 gbk       8 big5      9 cp932
10 euc_jp   11 cp949    12 bytes
```

`len` is measured in code units, never bytes, and excludes the optional nul terminator. The canonical empty value is `{ NULL, 0, encoding, 0 }`; `len == 0` requires `flags == 0`. `flags` bit 0 is `nul_terminated` (`data[len] == 0`, only when `len > 0`); bits 1..31 must be zero. An unknown encoding value, an unknown flag bit or a non-canonical empty value fails closed. `gbk` is cp936 (not GB18030), `big5` is cp950 (not Big5-HKSCS), `cp932` is Windows-31J, `cp949` is UHC, `cp1252` is Windows-1252, `euc_jp` is EUC-JP (not cp51932). `bytes` is an opaque wire encoding, not text.

The canonical owner handle is a C-visible POD:

```c
typedef struct abix_owner_handle {
    void *object;
    uint32_t mode;                // borrowed = 0, owned = 1, copied = 2
    uint32_t flags;               // must be 0 in v1
    abix_owner_destroy_fn destroy;
    uint64_t module_instance;
} abix_owner_handle;
```

On a 64-bit target it is 32 bytes with 8-byte alignment (`object=0`, `mode=8`, `flags=12`, `destroy=16`, `module_instance=24`). A 32-bit target derives size, alignment and offsets from the target ABI; the C header is authoritative and AMC parses it rather than hard-coding the 64-bit constants.

An owned view is a borrowed view plus an owner:

```text
abix_owned_str       = { abix_str view; abix_owner_handle owner; }
abix_owned_span<T>   = { abix_span<T> view; abix_owner_handle owner; }
```

`view` remains the existing borrowed layout and can be passed to any `abix_str` / `abix_span<T>` parameter without a copy. The consumer releases the backing allocation exactly once through `owner.destroy(owner.object)`. The borrowed view types are not extended with an owner field.

A layout revision is not a compatible extension: an artifact or generated binding built against the v0.3.x optional/result/string layouts is invalid under v0.4.0 and must be regenerated. There is no `_v1`/`_v2` alias and no runtime fallback.

A non-template contract type (for example a callback struct) is declared with `[[contract-type]]`; a container lowered through accessors uses `[[view]]` (contiguous) or `[[range]]` (iteration).

P2 types (map, set, deque, complex graphs, language-specific containers) get **no unified implementation**: they are declared `opaque` (`[[contract-type]] contract = "opaque"`) and used through exported accessor operations, or through a `[[view]]` / `[[range]]` adapter, or an explicit copy. An `opaque` handle is a normal exported type whose layout consumers must not rely on.

## 10. Target

A module records `arch`, `os`, `target_abi`, `compiler`, the module-level `calling_convention`, and the optional platform facts `pointer_bits` and `endianness` (0 means unknown). ABI facts are only comparable when their targets are compatible; tooling must report target differences rather than silently comparing them.

A module describes **one** target, and target differences are resolved by generating one artifact per target (a cross-compiled `.abix`), rather than by putting unresolved, target-independent types into a single portable artifact. The core model therefore stores the concrete ABI fact (width, alignment, floating-point format) for that target. Source-language identity — how a language spelled the type (`c_long`, `i32`) — is not an ABIX core type; it may be retained as optional provenance that never participates in identity. See [`docs/development/type-model.md`](../docs/development/type-model.md).

### 10.1 Runtime target verification

A region may carry a target description so a consumer can verify, at load time, that the artifact's platform matches the host or a required target. Verification distinguishes three outcomes and **never reports an unknown as compatible**:

- `compatible` — every checked fact matched;
- `incompatible` — a checked fact disagreed (including a pointer-typed record that is not pointer-sized);
- `unverifiable` — evidence is missing (no target description, or the region leaves a checked fact unknown).

Static verification (comparing a target against the produced artifact at build or CI time) and runtime verification (platform identity and metadata consistency at load) are separate concerns; facts that cannot be independently verified at runtime are reported as unverifiable rather than assumed.

Verification is reported **per dimension**, so a tool can say precisely what matched, what disagreed, and what could not be checked from the region alone:

| Dimension            | Checks from the region                                    |
| -------------------- | --------------------------------------------------------- |
| `platform`           | arch / os / abi / pointer width / endianness vs expected  |
| `layout`             | pointer width consistency; fields inside their owner type |
| `calling_convention` | each function declares a convention matching the required |

Facts that need the compiled binary or the target toolchain — real field offsets in an object file, aggregate parameter classification, hidden return pointers — are **not** claimed by region verification; they belong to the build stage and come back `unverifiable` here. Region-internal `layout` checks prove the metadata is self-consistent, not that it matches a particular binary.

The CLI exposes this as `amc target <file.abix|binary> [--expect arch=..,os=..]`: it prints the recorded target, or verifies it and reports each dimension independently (exit `1` when any is incompatible).

### 10.2 Authority and missing target

- AMC `TargetFacts` is the authority for layout generation and the rustc/ABI probe. ABIX does not re-derive field offsets or primitive widths from a target.
- ABIX `Model::Target` records only `arch`, `os` and `target_abi`. `BinaryImage::Target` additionally records the produced artifact's `format`, `endianness`, `pointer_size` and `image_base`. The runtime records these facts; it does not use them to change a layout.
- A missing target is `unverifiable`, never the host target. A consumer must not default an absent target to the current machine.
- New target facts use a versioned metadata/extension record. The existing `Model::Target` and `BinaryImage::Target` layouts do not change in v0.3.x.

## 11. Canonical Representation

- The canonical form is deterministic: the same inputs produce byte-identical output.
- Hashing domains and canonical encoding are part of this specification; changing them invalidates every existing artifact.
- Primitive `TypeID` values are derived from ABI descriptors (§4) and are deliberately spelling-independent. Introducing the descriptor form changes the `TypeID` of every primitive, so all artifacts produced before this revision are invalid and must be regenerated.
- `ABIHash` is the module-level artifact identity, computed over the canonical content (identity, types, functions, maps). It excludes diagnostic-only data.
- `SignatureHash` identifies a function signature.
- **Source origin is not ABI identity**: the optional debug `sources` section is excluded from `ABIHash`.

### 11.1 Canonical hash engine and semantic identities

Every ABI identity and digest is produced by one deterministic engine, implemented as `util::canonical_hash` in ABIX and mirrored by `amc::hash_text` in the toolchain.

The engine is a two-lane 64-bit state, not standard FNV-1a-128: `lo` starts at the FNV-1a 64 offset basis `0xCBF29CE484222325` XOR the domain, `hi` starts at the FNV prime `0x100000001B3` plus the domain, and each input byte `b` updates `lo = (lo ^ b) * 0x100000001B3` and `hi = (hi ^ (b + 31)) * 0xC2B2AE3D27D4EB4F` (XXH64 `PRIME64_2`). The result is `{lo, hi}` in that order.

The domain is mixed into the initial state as an integer and is never serialized as a byte prefix; a reader must not `reinterpret_cast` it. Changing the offset basis, either multiplier, the `+ 31` perturbation or a domain invalidates every artifact produced under the old rule.

Identity APIs share the engine but not their meaning. Each has its own canonical input and domain:

| Identity                          | Canonical input                                                                                                                                                                 | Domain                              |
| --------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------- |
| `TypeID` (primitive)              | `prim:` ABI descriptor, e.g. `prim:i32`, `prim:u64`, `prim:fieee64`                                                                                                             | `0x54595045` (`"TYPE"`)             |
| `TypeID` (nominal)                | canonical qualified name, e.g. `cv::Point`, `std::errc`                                                                                                                         | `0x54595045` (`"TYPE"`)             |
| `SignatureHash` (method identity) | `name + decimal(return.lo) + decimal(return.hi) + Σ(decimal(param.lo) + decimal(param.hi))`; parameter names are excluded                                                       | `0x5349474E41545552` (`"SIGNATUR"`) |
| `InterfaceId`                     | `"ABIX-INTERFACE:" + name + ":" + version`, then `":" + decimal(sig.lo) + ":" + decimal(sig.hi)` per method in slot order                                                       | `0x494E544552464143` (`"INTERFAC"`) |
| `LayoutHash`                      | Canonical Layout Encoding v2 bytes (§11.2): kind, primitive ABI, size, align, array count, field count, then each field's structural layout hash, offset and ABI-relevant flags | `0x4C41594F55545632` (`"LAYOUTV2"`) |
| `abi_signature_hash`              | fixed-width big-endian return/parameter TypeIDs, parameter count, calling convention and qualifiers                                                                             | `0x4142495349475F31` (`"ABISIG_1"`) |

Type identity, layout identity, method identity, call-ABI signature and interface identity are different facts. The same `TypeID` does not imply the same `LayoutHash`; the same `SignatureHash` does not imply that two calling conventions are interchangeable, and the call-ABI digest together with §8 and §12 decides that.

`model::type_hash`, `model::signature_hash` and `model::structural_layout_hash` were removed during the devel-beta identity migration. `model::canonical_type_id` is the type entry, `poly::method_signature` the method entry, `poly::interface_id` the interface entry, `model::canonical_layout_hash` the layout entry and `model::abi_signature_hash` the call-ABI digest. The legacy `util::fnv1a` / `Value` / `Descriptor` / `ValueSet` family was removed; it was a second engine and was not used for identity.

This migration changes every derived hash (primitive TypeIDs, signatures, layouts, interface ids and artifact hashes). Artifacts, caches and generated projections produced before it must be regenerated.

### 11.2 Canonical Layout Encoding (CLE) v2

`LayoutHash` is an ABIX format contract, not an AMC implementation detail. This section defines the versioned Canonical Layout Encoding (CLE) that any conforming ABIX or AMC implementation must produce independently of its language, data structures or whether it links the other implementation.

CLE v2 is **structural** and target-aware. It excludes the nominal `TypeID`, field names, source locations, comments and typedef spellings; it includes the type kind, primitive ABI descriptor, size, alignment, array count, and each field's structural layout hash. The target ABI and compiler identity are included because layout is a function of them. Visibility is excluded: only the base/bitfield markers and the packed bit offset/width survive from the field flags word.

The encoding is a byte string. Integers are unsigned big-endian; a `Hash128` contributes its `lo` lane then its `hi` lane, each 8 bytes.

| Offset | Size               | Field             |
| ------ | ------------------ | ----------------- |
| 0      | 8                  | ASCII `ABIX-CLE`  |
| 8      | 2                  | CLE version (`2`) |
| 10     | 4                  | `arch`            |
| 14     | 4                  | `os`              |
| 18     | 4                  | `target_abi`      |
| 22     | 4                  | `compiler`        |
| 26     | 4                  | `kind`            |
| 30     | 4                  | `primitive_abi`   |
| 34     | 4                  | `size`            |
| 38     | 4                  | `align`           |
| 42     | 4                  | `array_count`     |
| 46     | 4                  | `field_count`     |
| 50     | 24 × `field_count` | field entries     |

Each field entry is `layout_hash` (16 bytes: the field type's structural layout hash), `offset` (4 bytes) and `flags` (4 bytes). Fields appear in declaration order. The flags value is masked with `0xFFFF0003`: bit 0 (`field_bitfield`) and bit 1 (`field_base`) mark the field kind, and bits 16–31 carry the packed bit offset and bit width. Visibility (bits 8–9) and reserved bits are not part of layout and are dropped before encoding.

`LayoutHash` is `hash_text(CLE bytes, domain = 0x4C41594F55545632` (`"LAYOUTV2"`))`. It is the only layout identity: there is no runtime-local layout digest to confuse it with.

For a field whose type is a record/array/alias, its `layout_hash` is computed recursively with the same rule. Pointer fields contribute only their pointer kind/size/alignment, so a self-referential `Node*` terminates and a C++ `Node*` and Rust `*mut Node` agree. By-value cycles (invalid in the source languages) are encoded with a deterministic cycle marker rather than recursing forever.

The normative requirement is: for the same target ABI and the same canonical layout facts, every conforming ABIX or AMC implementation must produce identical CLE bytes and an identical `LayoutHash`. A matching `LayoutHash` proves layout compatibility within the scope of this encoding and nothing more; type identity and full call-ABI compatibility remain `TypeID` and the call-ABI signature.

Every artifact written under this rule carries the `layout_encoding` section (`.abix` section id 28) with a single big-endian `u32` version equal to `2`. A reader must reject an artifact without the section or with a different version, and must recompute each `LayoutHash` from the layout records before accepting the artifact. There is no legacy layout rule to fall back to; CLE v1 artifacts must be regenerated.

## 12. Compat Rules

Comparing a source ABI to a target ABI classifies each type. A source type is paired with a target type by canonical name for nominal types, then by `TypeID` for primitives (so ABI-equal scalars line up across spellings), then by structural `LayoutHash` for otherwise unmatched types. The last fallback is what makes `layout_compatible` reachable for differently named types with the same physical layout.

### Compatible

- `identical` — same `TypeID`, same `LayoutHash`.
- `layout_compatible` — same effective layout.
- `map_compatible` — layout differs, but a field mapping exists and is complete.

### Conditionally compatible

- Mapping-based compatibility is only as safe as the generated map; consumers must apply the map rather than reinterpret memory.

### Incompatible

- Same `TypeID`, different `LayoutHash`.
- Size/alignment change, field removal, field type change, parameter or return type change, calling-convention change.
- A type required by the source is absent from the target.

Verification (`amc verify`) is stricter than classification: **any** difference, including _added_ types or functions, is drift, because widening the ABI surface must be an explicit decision.

## 13. Serialization

- Serialized metadata is **pointer-free**: cross references use offsets and indices, never absolute addresses.
- The Metadata Region is self-describing: a manifest precedes the records and records each section's offset and size.
- A Metadata Region is integrity-checked by recomputing `MetadataID` over `desc + hash + names`.
- Artifacts must be mmap-able and parse-able offline without loading the program.

### 13.1 Extension directory

Optional contract tables (ownership, error boundary, target description, and future contracts) are discovered through a trailing **extension directory** in the `desc` section, after the fixed record tables:

```text
[ header  ]  version, count, flags, reserved
[ entries ]  kind, version, count, byte_offset, byte_size, reserved
[ records ]  payloads, addressed by their entry
```

- A region with **no extensions** has `desc_size` equal to the fixed record size; its bytes are identical to a region produced before the directory existed.
- `directory.version` describes the directory encoding only; each entry carries its own `version`, so contracts evolve independently.
- `kind` names the contract type, not the record shape; `byte_size` alone fixes record boundaries. A reader may skip an unknown `kind` only when the directory is well formed and the boundaries check out.
- An unknown directory version, a duplicate `kind`, or an out-of-bounds entry is rejected rather than guessed at.

Known extension kinds: `1` ownership, `2` error boundary, `3` target description, `4` ABIX-STD lowering, `5` view adapter, `6` range adapter, `7`–`11` interface contracts/methods/parameters/implementations/bindings, `12` layout encoding.

Kind `12` carries one `MetadataLayoutEncodingRecord` (`version`, `reserved`); `version` is the Canonical Layout Encoding version (§11.2) that applies to every `LayoutHash` in the region. A region written by this toolchain always carries it with `version = 1`.

Adding a kind does not require a format version change. A view/range adapter carries a `semantics` flag (borrowed / owned / copy); the lifetime and invalidation rules remain the caller's contract — the region only reports them, it never enforces a lifetime at run time.

## 14. Versioning

- The `.abix` format carries a format version; readers reject unsupported versions rather than guessing.
- The Metadata Region manifest carries major/minor version and a hash algorithm id/version.
- `TypeID`/`LayoutHash` are independent of the container version.

### 14.1 Version Independence

ABIX distinguishes between the version of the `.abix` representation, the semantic ABI specification, and the AMC toolchain.

These version dimensions serve different purposes and MUST NOT be implicitly coupled.

| Version                          | Scope                  | Purpose                                                                                                   |
| -------------------------------- | ---------------------- | --------------------------------------------------------------------------------------------------------- |
| Format Version                   | `.abix` representation | Defines how ABIX data is encoded and interpreted at the format level                                      |
| Specification Revision / Profile | ABI semantic model     | Defines ABI semantics, compatibility rules, and required interpretation                                   |
| AMC Toolchain Version            | AMC implementation     | Defines available CLI tools, generators, integrations, MCP/Agent capabilities, and other tooling features |

#### Format Version

The Format Version governs the compatibility contract of the `.abix` representation.

A Format Version MAY change when a change to the ABIX representation cannot be handled by the existing compatibility rules or extension mechanism.

The addition of an optional extension MUST NOT, by itself, require a Format Version change.

A Format Version change does not imply that the AMC toolchain itself has introduced new functionality.

#### Specification Revision / Profile

The ABI specification defines the semantics of the information represented by ABIX, including type identity, layout semantics, compatibility rules, and other normative behavior.

A semantic change MAY require a new specification revision or profile even when the underlying `.abix` binary representation remains unchanged.

Implementations SHOULD explicitly identify the specification revision or profile required to interpret normative ABI semantics.

#### AMC Toolchain Version

AMC versions describe the functionality of the AMC implementation.

Toolchain features such as:

- Rust or Zig binding generation
- LSP integration
- MCP tools
- Agent workflows
- package management
- additional inspection or generation capabilities

do not require a Format Version change unless they introduce or depend on an incompatible change to the ABIX representation or its normative semantics.

For example:

```text
ABIX Format 2.x
    │
    ├── AMC 2.x
    └── AMC 3.x
          ├── Rust bindings
          ├── MCP
          └── Agent
```

AMC 3.x MAY consume ABIX files produced by AMC 2.x when the required Format Version and Specification Revision/Profile are supported.

Compat is defined by the reader's supported versions and capabilities; it MUST NOT be assumed to be bidirectional.

### 14.2 ABIX-STD layout revision

The ABIX-STD layout revision is part of the specification profile, not the `.abix` format version. v0.4.0 introduces an incompatible revision of `abix_optional`, `abix_result` and `abix_str`:

| AMC         | ABIX       | ABIX-STD      | Action                                                                                                                           |
| ----------- | ---------- | ------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| `<= v0.3.2` | `0.3.x`    | v0.3.x layout | keep the old ref                                                                                                                 |
| `v0.3.3`    | `0.3.x`    | v0.3.x layout | additive transition release                                                                                                      |
| `>= v0.4.0` | `>= 0.4.0` | v0.4.0 layout | regenerate `.abix` and generated code                                                                                            |
| `>= v0.5.0` | `>= 0.5.0` | v0.4.0 layout | loader API 0.5.0; remove transitional string aliases                                                                             |
| `>= v0.6.0` | `>= 0.6.0` | v0.4.0 layout | composable loader/contract/lifetime/WASM; MICS descriptor rebuild                                                                |
| `>= v0.7.0` | `>= 0.7.0` | v0.4.0 layout | additive loader C ABI, third-party backends, custom images/signatures, plugin graph; mcpp C++23 workspace on Linux/macOS/Windows |

A v0.7.0 package MUST reject a `find_package(ABIX ...)` request outside `0.7.x`; the package version compatibility rule is `SameMinorVersion`, so `0.7.x` requests succeed and `0.6.x` / other minor lines fail. The `.abix` format remains `400000`; the runtime/table/manifest layouts and soname are unchanged from 0.6.0, while the new loader C ABI appends symbols and status values. Old artifacts and generated bindings are not accepted across the v0.4.0 STD boundary, and a mixed pair is a layout error rather than a runtime fallback.

## 15. Extension Rules

- New optional sections may be added after the last known section id; readers must skip unknown optional sections.
- A new required section, or a change to an existing record layout, is a format version change.
- Extensions must not change the meaning of existing records.
- Optional contract tables inside the Metadata Region use the extension directory (§13.1); adding a contract kind does not require a format version change.

## 16. Reserved Fields

- Reserved fields must be written as zero and ignored on read.
- A reader must not rely on reserved bits retaining a value across versions.
- **ABIX-STD exception:** the v0.4.0 `reserved` words in `abix_optional` and `abix_result`, and the v0.5.0 `flags` word in `abix_str`, are validity sentinels, not forward-compatible reserved bits. A reader must reject a non-zero (or unknown-bit) value instead of ignoring it.

## 17. Forward / Backward Compat

- **Backward**: a newer reader must read older artifacts by skipping unknown optional data and honouring reserved-field rules.
- **Forward**: an older reader must reject required data it does not understand, and must not treat an unknown optional section as an error.
- A name-stripped artifact remains valid: field, parameter, symbol and source names are diagnostic and are excluded from `ABIHash`. Nominal type/function names still participate through `TypeID` and `SignatureHash`; renaming a nominal type is a `TypeID` change, while a field rename is not an `ABIHash` change. `LayoutHash` is structural and never contains a name.

## 18. Generic Instantiation

ABIX does not define a universal generic system, and it does not unify C++ templates, Rust generics and Zig `comptime`. It records **concrete ABI entities**. Instantiation is a pipeline, not a single type transform:

```text
source generic
    -> frontend instantiation + constraint check   (the source language owns this)
    -> concrete type + target ABI facts
    -> ABIX-STD contract match                       (direct map / thin adapter / Opaque / reject)
    -> .abix + generated bindings and symbols
```

Responsibilities are separated:

- the **language frontend** performs instantiation, enforces the language's constraints, and reports the concrete layout and calling ABI (aggregate parameter passing, hidden return pointers, etc. cannot be derived from `sizeof`/`alignof` alone);
- **AMC** coordinates the request, selects the target, matches the concrete type against an ABIX-STD contract, and generates bindings or adapters;
- **ABIX Core / ABIX-STD** record the resulting facts and contracts; they never implement a language's template semantics.

Two stages are distinct:

- **Instantiation** replaces generic parameters with concrete arguments to obtain a real type (`abix_span<int32_t>`).
- **ABI lowering** decides whether that type can be used directly at the boundary (matches an ABIX-STD contract) or needs a thin adapter. A successful instantiation does **not** by itself prove contract compatibility: a concrete `std::span<int>` is not automatically an ABIX-STD `SequenceView<i32>`; AMC must prove representation, alignment, calling ABI, element representation and lifetime compatibility, or generate an adapter.

Lowering against a contract has three outcomes:

| Outcome         | Meaning                                                                 |
| --------------- | ----------------------------------------------------------------------- |
| `direct`        | the concrete type is already the boundary entity                        |
| `needs_adapter` | compatible shape, but a thin adapter to the canonical type is generated |
| `unsupported`   | cannot be lowered; the instantiation is rejected (no silent ABI)        |

The first contract is `sequence-view`: a record of exactly two fields — a data pointer and an unsigned length. Matching is **not shape alone**; each dimension is checked independently:

| Dimension    | Must confirm                                      | Otherwise         |
| ------------ | ------------------------------------------------- | ----------------- |
| data field   | a pointer (or a contract-permitted equivalent)    | `unsupported`     |
| element type | the pointee `TypeID` matches the declared element | `unsupported`     |
| mutability   | a mutable contract requires a non-const pointer   | `unsupported`     |
| length field | an unsigned integer of known width                | `unsupported`     |
| layout       | size/align/offsets/representation are known       | adapter or reject |
| target ABI   | pointer/length/aggregate passing is known         | not `direct`      |

A pointer records its pointee (`PointeeRef`, an optional section) so element matching uses ABI identity, not a spelling: `const float *` does not match `SequenceView<i32>` merely because it has two fields. When a pointer has no recorded pointee, the matcher falls back to a normalized ABI spelling.

The second contract is `string-view`: a record of `{ data, length, encoding, flags }`. The width (8/16/32) is the data pointer's pointee size; the length and encoding fields must be unsigned integers. It is read-only and borrowed by default (a mutable contract requires a non-const pointer). `len` is code units, `flags` is the nul-terminated bit plus zero reserved bits, and an unknown encoding value fails closed. The `encoding` field is present on the wire; how the type system binds it to identity is defined by the artifact model, not guessed from the shape.

Identity has two layers that must not be conflated:

- a **type reference** links type-graph nodes inside one `.abix`; the metadata region may additionally address a type by its table index, which is a file-local reference and MUST NOT be compared across files;
- a **stable type identity** is the canonical `TypeID` used to compare types across builds and modules. ABIX `TypeID`s are content hashes (a name or an ABI descriptor), so they are stable; a region index is not.

Mutability is a **separate qualifier**, not part of the base element identity: the pointer's pointee records whether the data is const, and the contract matcher checks access rights independently.

A matching element `TypeID` is necessary but **not sufficient** for `direct`: the matcher also checks the element's layout/size/alignment, the data-pointer and length representation, mutability, and the target calling ABI. Type and layout are reported as distinct reasons (`element_mismatch` vs `layout`) so `amc diff` can separate "element type changed" from "layout changed".

A pointer-then-length record at the canonical offsets (pointer at 0, length at pointer width, size `2 * pointer_width`) is `direct`; the same two fields in the reversed order are `needs_adapter` and are lowered to the canonical view; anything else is rejected. `direct` means the mapping has been **proved**, not optimistically assumed — a `const float *` + length record does not match `SequenceView<i32>` merely because it has two fields.

The result also records a **reason** (for example `element_mismatch`, `field_count`, `layout`) so tools can explain the decision rather than only reporting "incompatible".

The lowering result is recorded in the `.abix` (an optional section) and is readable at run time; a target backend uses it to emit the adapter.

A container whose layout is not a sequence view (for example a `std::vector<T>` with three pointers) is **not** a contract of its own. AMC lowers it to a `SequenceView<T>` through declared **accessor functions** (`data()`/`size()`), or uses `Opaque`/a copy when the layout, element type, borrow lifetime or invalidation conditions cannot be proven. The container's internal layout is never exposed; the generated adapter calls the accessors.

**Lowering is a conversion decision** derived from concrete ABI facts and the target contract. It is **not** part of type identity and does **not** by itself prove ABI compatibility:

- instantiation answers _what concrete entity the source language produced_;
- the ABI description answers _its actual binary representation and call rules_;
- lowering answers _how that entity satisfies a target contract_;
- runtime verification answers _whether the loaded artifact meets the declared conditions_.

Two types with different layouts (`abix_view_rev_i32` and `abix_span_i32`) may satisfy the same `SequenceView<i32>` contract through an adapter; they are not the same concrete ABI type. A lowering record lets a reader discover that an adapter is required, but `status = needs_adapter` alone must never trigger a runtime conversion: the adapter must be really generated, linked, and checked at build time.

Identity is layered and MUST NOT be conflated:

| Identity              | Describes                                           |
| --------------------- | --------------------------------------------------- |
| Instantiation request | template + canonical arguments + target + frontend  |
| Concrete ABI identity | layout + calling ABI + target (layout/`LayoutHash`) |
| Export symbol name    | a link/diagnostic name; not an identity             |

The instantiation request identity is recorded in the `.abix` (an optional `instantiations` section) as request-hash → concrete type, so tools can recognise the same request across builds. A request match is not a compatibility proof: the concrete ABI identity is checked separately.

Ownership and other contracts are validated separately from layout identity.

Not every instantiation is exported. Instantiating a type, recording it in `.abix`, and producing an export symbol are independent steps: an instantiation used only inside a module does not need a symbol, and a type may be recorded without an exported wrapper. Only entities that actually cross a module boundary need generated symbols or call adapters. In practice the C++ frontend records a typedef alias of an instantiation (for example `abix_span_i32`) as the concrete ABI entity when a selected function signature references it, so a contract type does not have to appear in the export symbol list.

Instantiation requests fall into three classes, handled differently:

- **A — pure type parameters** (`span<T>`, `vector<T>`): support primitive, pointer and known-ABIX combinations first, checking element representation and constraints.
- **B — value parameters / conditional instantiation** (`array<T, N>`, `const` generic parameters): the frontend evaluates the value first and records its effect on layout.
- **C — language constraints and specialization** (C++ concepts, template specialization, Rust trait bounds, Zig `comptime`): decided entirely by the source frontend; AMC does not re-implement these rules.

An instantiation request's identity (for caching) includes the template, the canonical type/value arguments, the target configuration and the frontend configuration; it may also depend on macros, constraints, specialization choice and compile options, so it is not a function of the template name and arguments alone. A cache hit does not by itself prove that an existing artifact is still ABI-compatible with the current target.

When a concrete type matches no ABIX-STD contract, AMC does not force an ABI: it requires an explicit mapping, uses an `Opaque` handle, or rejects the instantiation.

A **native parameter type** (for example `std::string`, `std::vector<T>`) is handled the same way: it must not cross the boundary raw. A frontend records an explicit mapping from the native type onto an ABIX-STD boundary type (for the C++ frontend, an `[[adapt]]` declaration), and only then does it generate a thunk whose parameter is the boundary type plus the marshalling step. The mapping is **parameters only**: a return value lowered to a borrowed view would dangle, so returns keep their own contract. The generated adapter is really compiled and linked; a recorded mapping alone never triggers a runtime conversion.

## 19. Interface Contract

An **interface** is a named, versioned, independent contract for non-intrusive polymorphism. It is not a class hierarchy and not any compiler's vtable: a provider keeps its own object layout, inheritance and virtual functions, and a generated adapter realises each interface method. Implementing an interface never requires modifying the provider type.

### 19.1 Identity

Identity is layered and MUST NOT be conflated:

| Identity                           | Describes                                                                                 |
| ---------------------------------- | ----------------------------------------------------------------------------------------- |
| Interface identity (`InterfaceId`) | A content hash over the interface **name**, **version** and **ordered method signatures** |
| Method identity                    | `(interface_id, slot)`, with the method signature verified independently                  |
| Implementation binding             | How one concrete type reaches each slot, through an adapter                               |

An interface identity is never a class name and never a vtable address. Because the ordered method signatures participate in the hash, **reordering or editing a method changes the identity**: a stale consumer can never silently call the wrong method — it simply does not match.

The interface contract is a **semantic contract, not a layout fact**: it does not participate in `TypeID`, `LayoutHash` or `ABIHash`, and a module without interfaces is fully valid.

### 19.2 Slot stability and versioning

- Within one interface version, a slot's meaning is **fixed**.
- Changing the method set (adding, removing, reordering or re-signing a method) MUST be expressed as a **new version**, which yields a new identity. An existing `(name, version)` is never mutated in place and its identity is never reused.
- A consumer requests a version explicitly, or requests "newest" (`0`). A missing requested version is reported as `version_mismatch`, distinct from an unknown interface (`interface_not_found`).

### 19.3 Signature verification

Method identity is `(interface_id, slot)`, but the **method signature is checked separately**: a matching slot alone never proves the function type is correct. A consumer that intends to call a slot through a concrete function type must verify the recorded method signature against the signature its contract expects. A mismatch is refused (`signature_mismatch`) rather than called unsafely; an unbound slot is `method_not_found`. Once verified, a resolved adapter may be cached and called natively — binding happens at setup time, never per call.

### 19.4 Dispatch artifacts

An interface is realised at the boundary through a provider-owned adapter table: each entry names a signature and an entry point whose first argument is the object handle. The consumer resolves once and thereafter performs a plain native indirect call. Runtime dispatch is never a per-call lookup, a name comparison or a type inspection.

### 19.5 Discovery manifest

A provider exposes one fixed entry (`abix_module_query`) returning a versioned, self-describing manifest. The platform export table is consulted for that entry only; no mangled name is decoded and no interface meaning is inferred from a symbol. A consumer validates the manifest (version, bounds, non-zero ids, duplicate slot rejection) before registering anything; a malformed or unknown manifest fails clearly rather than being guessed at.

## 20. 0.2.0 Cross-language Freeze

This section records the rules frozen for the ABIX 0.2.0 cross-language stage. It narrows implementation scope; it does not change any identity or compatibility rule above.

The released 0.2.0 direction is **C++ frontend → ABIX IR → Rust/Zig backend**. The Rust source frontend remains experimental and is not part of the 0.2.0 compatibility gate. The language-provider manifest and `abix.plugin/1` JSONL protocol are toolchain contracts, not `.abix` ABI semantics; they may evolve independently of the artifact format version.

Frozen ABI rules:

- `TypeID`, `LayoutHash`, Canonical Layout Encoding v1, calling convention, symbol identity and compatibility classification keep the rules in §4–§12.
- Ownership (§9), error boundary (§9.1), target description (§10) and Interface contract (§19) remain optional, additive extension data; they never feed `TypeID`, `LayoutHash` or `ABIHash`.
- A concrete template instantiation is the only template ABI entity. Template primaries are metadata for dependency closure; ABIX does not define or unify C++ templates, Rust generics or Zig `comptime` (§18).
- A target backend may emit concrete types for every instantiation. It may emit a generic target-language form only when the frontend can prove that the target layout is parameter-independent and matches the recorded concrete ABI; otherwise it must emit concrete types.
- Lifetimes are recorded as ownership/borrowing contracts, not as ABI identity. A missing or unknown lifetime contract must be projected conservatively as an unsafe/raw API, never as a safe reference with an invented lifetime.
- Bit-field bit offset, width, underlying type and target endianness are layout facts. A projection may expose a record containing bit-fields as opaque storage plus generated accessors; this is a projection choice, not an ABI change.
- A provider may not silently drop an unsupported construct. It must report a structured diagnostic and either reject the entity or mark it opaque according to an explicit contract.

Frozen non-goals for 0.2.0:

- a universal generic system or cross-language template unification;
- a runtime borrow checker or enforced cross-language lifetime analysis;
- native bit-field syntax in Rust/Zig;
- a second ABI model or a language-specific object model in the core IR;
- reverse projection from Rust/Zig back into C++.

Changing a frozen identity, compatibility rule or optional-contract meaning requires the same process as any ABI semantic change: update this specification, `ARCHITECTURE.md`, and the regression tests, and provide an explicit compatibility note. Adding a new optional extension kind or provider feature remains additive under §15 and §17.
