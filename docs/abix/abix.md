# .abix — Canonical ABI Artifact

<p align="center">
  <a href="abix_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [Positioning](#positioning)
- [Core Responsibilities](#core-responsibilities)
- [Format: Binary](#format-binary)
- [Overall Structure](#overall-structure)
- [Section Details](#section-details)
- [Type / Layout / Function / Symbol Separation](#type-layout-function-symbol-separation)
- [Hash System](#hash-system)
- [Three Consumption Modes](#three-consumption-modes)
- [Relationship with .abic](#relationship-with-abic)
- [Projection System](#projection-system)
- [Differences from Traditional Approaches](#differences-from-traditional-approaches)
- [Core Concepts](#core-concepts)
- [Complete File Relationship](#complete-file-relationship)

</details>

## Positioning

`.abix` is the core artifact of the ABIX system: a language-agnostic, compiler-agnostic, C++ ABI-agnostic normalized ABI metadata container.

```
.abic = Intent / Policy    (configuration/intent)
.abix = Fact / Artifact    (facts/artifact)
```

`.abix` can be understood as:

- **ABI Object File** — analogous to `.o` / `.obj`, but describes ABI rather than machine code
- **ABI IR** — analogous to LLVM IR, but describes ABI layout/compatibility/mapping rather than control flow
- **ABI Bytecode** — can be directly consumed by Runtime via `mmap`, or lowered by AMC to compile-time code

## Core Responsibilities

| Responsibility       | Description                                                       |
| -------------------- | ----------------------------------------------------------------- |
| Record ABI facts     | Real state of types, layouts, fields, functions, symbols          |
| Record ABI IR        | Intermediate representation of Map operations (language-agnostic) |
| Record compatibility | LayoutHash / SignatureHash / Compat                               |
| Support mmap         | Binary format, zero deserialization, direct access                |
| Support projection   | Can be projected by AMC to C++ / Rust / Zig and other target code |

## Format: Binary

`.abix` is intended for **Runtime / AMC / Compiler**, therefore it uses a binary format.

### Design Principles

| Principle       | Description                                                                                    |
| --------------- | ---------------------------------------------------------------------------------------------- |
| Fixed-width     | `u8` / `u16` / `u32` / `u64` / `i8` / `i16` / ..., never uses `sizeof(long)` / `sizeof(void*)` |
| No raw pointers | Uses `TypeId` / `Offset` / `Index` for references, not pointers                                |
| Offset-based    | All tables are accessed via offsets/indices                                                    |
| Little endian   | Uniform byte order                                                                             |
| Compact         | Optimized for cache locality / compactness / sequential access / random access                 |
| mmap-friendly   | Can directly `mmap("foo.abix")` then access Header → Section → Record                          |
| No redundancy   | Does not store information deducible from other tables                                         |

### "No deserialization" ≠ "Zero runtime cost"

After `mmap`, there may still be: page faults / cache misses / bounds checks / hash lookups / pointer chasing. Therefore, `.abix` optimizes its layout for access patterns.

## Overall Structure

```mermaid
graph TD
    R[".abix"]
    R --> A["Header"]
    R --> B["Section Directory"]
    R --> C["ABI Identity"]
    R --> D["String Table"]
    R --> E["Type Table"]
    R --> F["Type Table: LayoutHash + field range"]
    R --> G["Field Table"]
    R --> H["Function Table"]
    R --> I["Parameter Table"]
    R --> J["Symbol Table"]
    R --> K["Compat Table"]
    R --> L["Map Table"]
    R --> M["Map Operation Table"]
    R --> N["Hash Records"]
    R --> O["Type Elements"]
    R --> P["Call ABI"]
    R --> Q["Function Symbols"]
```

Changes from the initial design:

| Removed/Changed                            | Reason                                                                                                         |
| ------------------------------------------ | -------------------------------------------------------------------------------------------------------------- |
| `Target` section                           | Merged into `ABI Identity`, unified responsibility as "compilation environment of this artifact"               |
| `Hash Records`                             | Required section, stores HashDescriptor and canonical hash records                                             |
| `Compat Table` `source/target_layout_hash` | Derived from source/target TypeId → Type Table → LayoutHash                                                    |
| Type Table `field_begin` / `field_count`   | Kept in the Type record; there is no standalone Layout Table                                                   |
| Symbol Table `target_hash`                 | Changed to `(target_kind, target_index)` typed index                                                           |
| Parameter Table `position`                 | Derived from array order                                                                                       |
| Field Table `size`                         | Default derived from Layout corresponding to field TypeId (only retained for special cases like arrays/opaque) |

## Section Details

### Header

```
Offset  Size  Field
0x00    u32   magic              = 0x58494241  ("ABIX")
0x04    u32   format_version     = SKL_ABIX_FORMAT_VERSION (400 000 for 0.4.0)
0x08    u16   hash_algorithm     = 0 (AMC Core development Hash128)
                                      | 1 (xxh3) | 2 (blake3)
0x0A    u16   reserved           = 0
0x0C    u32   flags
0x10    u32   section_count      ← Number of Section Directory entries
0x14    u32   section_dir_offset ← Section Directory offset
```

`format_version` is the packed numeric version described in [`SKL/ABIX/Util/Version.h`](../../include/SKL/ABIX/Util/Version.h): `major * 10'000'000 + minor * 100'000 + patch`. The `.abix` container restarts its numbering at 0.4.0 (400 000) and moves only when the wire layout changes, independently of the project version. The previous `u16` counter (1–5) is not read or written any more: a reader accepts exactly `SKL_ABIX_FORMAT_VERSION` and rejects everything else.

The hash algorithm is explicitly recorded in the Header rather than being implicit in the implementation, which keeps `.abix` a stable ABI artifact.

A Section Directory replaces fixed `*_offset` fields, avoiding Header layout changes when adding new sections.

### Current Implementation Profile

The Header is 24 bytes and every Section Directory entry is 24 bytes. The required sections are:

`1 Strings`, `2 Identity`, `13 Target`, `3 Types`, `4 Fields`, `5 Functions`, `6 Parameters`, `7 Symbols`, `8 HashDescriptor`, `9 HashRecords`.

`layout_encoding` (section id 28) is required by readers and carries a little-endian `u32` equal to `2` (Canonical Layout Encoding v2). An artifact without a supported layout encoding is rejected; a reader must recompute each `LayoutHash` from the type/field records before accepting it.

The optional sections are `31 TypeElements` (sparse array element TypeIDs), `32 CallAbi` (call-ABI digests keyed by the full function identity), `33 FunctionSymbols` (per-function linker symbols), `34 TypeStrings` (type-level ABIX-STD string encodings), `35 Validation` (one `u32`: `0` none, `1` boundary, `2` debug), and the distribution policy tables `36 PluginPolicy` (one 60-byte record: encoding version, tier, metadata transport, image layout, flags, host/loader string references, requirement/capability counts, optional 16-byte host build id), `37 PluginRequirements` and `38 PluginCapabilities`, plus the contract and projection tables described below (`10`–`12`, `14`–`27`, `29`–`30`).

Plugin policy is distribution metadata, not an ABI fact: it is excluded from `ABIHash`. Readers validate the directory, reject unknown required sections, and fail closed on an unknown policy encoding version, enum value, flag or out-of-range name. A leaf artifact without `36 PluginPolicy` is valid.

`Validation` is a code-generation policy, not an ABI fact: it is excluded from `TypeID`, `LayoutHash`, `CALL_ABI` and `ABIHash`. An artifact without it defaults to `boundary` (1).

`TypeStrings` is an additive table of `{ u32 type_index; u32 encoding; u32 flags; }` (12 bytes per entry). `encoding` is the ABIX-STD value (0..12); `flags` must be zero in the current format. An unknown encoding or flag bit fails closed. The encoding is part of `TypeID` and is excluded from `LayoutHash` and `CALL_ABI`, so changing it is binary-compatible but contract-incompatible. `abix_str8/16/32` are dynamic views and carry no `TypeStrings` entry; `abix_text_<enc>` and `abix_owned_text_<enc>` do.

All implemented string references use `(offset, length)`; Identity records also carry package name and package version as such references. Readers reject incorrect directory ranges, incorrect required entry sizes, out-of-bounds string references, invalid TypeKind/SymbolKind, duplicate function identities/symbols, and artifacts that violate Core layout/type reference invariants.

Directory entries use `{section_id, offset, byte_length, count, entry_size, flags}`. `flags.required` requires the reader to understand that section; unknown optional sections can be safely skipped.

### Previous format

Artifacts written before the numeric version system stored a 16-bit counter `1`–`5` at `0x04` followed by the hash algorithm at `0x06`. They are not read: the header layout changed (the version field became `u32` and the header grew from 20 to 24 bytes), so old artifacts fail the magic/version check instead of being decoded with guessed offsets. The `v4`/`v5` compatibility rules and the legacy signature-keyed `CallAbi` migration are gone; a `CallAbi` record is always keyed by the full `function_identity` and a logical-signature key is rejected.

Optional sections keep their independent semantics, which are not version migrations:

- a missing `FunctionSymbols` section (or an empty record) means "use the function's source name";
- a missing `CallAbi` section means the artifact carries no call-ABI digest;
- a missing `TypeElements` section means no array carries an element identity, so an array type without one is unsupported rather than guessed.

Runtime integration uses the fixed-layout descriptors from `SKL/ABIX/Metadata/Descriptor.h`. MICS Runtime's `TypeId` and ABIX `model::TypeId` are both full Hash128; cross-namespace conversion must go through explicit `SKL/ABIX/Bridge/MICS.h` functions; truncating ABI identity to a single `uint64_t` is forbidden.

`SKL/ABIX/Runtime/TypeRegistry.h` provides a `runtime::TypeRegistry<Capacity>` bridge. It receives the generated `ModuleDescriptor`, performs module-level integrity checks, duplicate TypeId checks, and field/function type reference checks before writing; failure leaves no partial registration results. On success, it retains both runtime descriptor pointers and canonical `metadata::TypeRegistry` entries, queryable by either Hash128 or name.

### Section Directory

```
Offset  Size  Field             (per entry)
0x00    u32   section_id        = 1 Strings | 2 Identity | 3 Types | 4 Fields
                            | 5 Functions | 6 Parameters | 7 Symbols
                            | 8 HashDescriptor | 9 HashRecords | 10 Compatibility
                            | 11 Maps | 12 MapOperations | 13 Target | 14 Sources
                            | 15 Owned | 16 Contracts | 17 Errors | 18 Platform
                            | 19 Lowering | 20 Pointees | 21 ViewAdapters
                            | 22 RangeAdapters | 23 Instantiations | 24 Interfaces
                            | 25 InterfaceMethods | 26 Implementations
                            | 27 MethodBindings | 28 LayoutEncoding
                            | 29 ErrorSets | 30 ErrorCodes | 31 TypeElements
                            | 32 CallAbi | 33 FunctionSymbols
0x04    u32   offset            ← Section offset within the file
0x08    u32   byte_length       ← Total byte length of the section
0x0C    u32   count             ← Number of records in this section
0x10    u32   entry_size        ← Fixed record size; 0 for variable-length sections
0x14    u32   flags             ← bit 0: required
```

### ABI Identity

Merges the original `Target` section to uniformly describe the compilation environment of this artifact:

```
Offset  Size  Field
0x00    u32   arch               = 0 (x86_64) | 1 (aarch64) | 2 (riscv64) | ...
0x04    u32   os                 = 0 (linux) | 1 (windows) | 2 (macos) | ...
0x08    u32   compiler           = 0 (gcc) | 1 (clang) | 2 (msvc) | ...
0x0C    u32   calling_convention = 0 (sysv_abi) | 1 (ms_abi) | 2 (aapcs) | ...
0x10    u32   abi_flags
0x14    Hash128 artifact_identity_hash   ← Canonical ABIHash of the artifact
0x24    u32   package_name_offset
0x28    u32   package_name_length
0x2C    u32   package_version_offset
0x30    u32   package_version_length
```

The field stores the canonical `ABIHash`: `hash(all ABI Identity fields + all Type/Layout/Function/Symbol)`, with the package name/version excluded.

### String Table

```
Offset  Size  Field
0x00    u32   count
0x04    u32   total_bytes
0x08    u8[]  data               ← Contiguous strings, \0-separated
```

All names reference substrings in the String Table via `(offset, length)`, avoiding duplicate storage.

### Type Table (id 3, required, 72 bytes)

```
Offset  Size  Field
0x00    16    type_id            ← TypeID (Hash128)
0x10    16    layout_hash        ← CLE v2 LayoutHash (Hash128)
0x20    4     name_offset
0x24    4     name_length
0x28    4     kind               ← TypeKind
0x2C    4     flags              ← template/opaque/polymorphic/non-standard-layout
0x30    4     size
0x34    4     align
0x38    4     field_begin
0x3C    4     field_count
0x40    4     array_count
0x44    4     primitive_abi      ← primitive ABI kind/width/format, 0 = none
```

`layout_hash` is the Canonical Layout Encoding v2 value. Field range/size/align are carried directly; there is no standalone Layout Table. An array's element TypeID is stored sparsely in `TypeElements`.

### Type Elements (id 31, optional, 20 bytes)

```
Offset  Size  Field
0x00    4     type_index         ← index into the Type Table
0x04    16    element_type       ← element TypeID (Hash128)
```

Only array types with a non-zero element identity are written. An array without an element identity remains unsupported rather than being guessed from the source spelling.

### Field Table (id 4, required, 48 bytes)

```
Offset  Size  Field
0x00    16    owner_type
0x10    4     name_offset
0x14    4     name_length
0x18    16    type_id
0x28    4     offset             ← byte offset (bit offset lives in flags)
0x2C    4     flags              ← field_bitfield / field_base / visibility / bit offset+width
```

`owner_type` is zero for a non-member field. Bitfield bit offset and width are packed into the high bytes of `flags`, so a bitfield remains one fixed-size record.

### Function Table (id 5, required, 72 bytes)

```
Offset  Size  Field
0x00    16    owner_type         ← zero for a namespace/free function
0x10    4     name_offset
0x14    4     name_length
0x18    16    signature          ← logical ABI signature (Hash128)
0x28    16    return_type
0x38    4     parameter_begin
0x3C    4     parameter_count
0x40    4     calling_convention
0x44    4     flags              ← variadic / has_this / visibility
```

`signature` is the logical identity and matches ABIX `poly::method_signature`. Call-shape facts (`variadic`, `this`, calling convention) and the linker symbol are separate: they are combined by `function_identity` and recorded in `CallAbi` / `FunctionSymbols`.

### Function Symbols (id 33, optional, 8 bytes)

```
Offset  Size  Field
0x00    4     name_offset
0x04    4     name_length
```

One record per Function Table entry, in the same order. It is the linker symbol the projection must bind (for example `_Z1fi`); an empty record means "use the function name". A reader that projects C++ overloads must reject duplicate effective symbols rather than pick one.

### Parameter Table (id 6, required, 28 bytes)

```
Offset  Size  Field
0x00    4     name_offset
0x04    4     name_length
0x08    16    type_id
0x18    4     flags
```

Function and interface-method parameters share this table; each function/method stores a `parameter_begin` + `parameter_count` range. Parameter position is derived from array order.

### Symbol Table (id 7, required, 16 bytes)

```
Offset  Size  Field
0x00    4     name_offset
0x04    4     name_length
0x08    4     kind               ← 0 type | 1 field | 2 function
0x0C    4     target_index       ← index into the corresponding table
```

The Symbol Table is the query/projection index, not the linker symbol table; `FunctionSymbols` carries the actual link name.

### Hash Descriptor (id 8, required, 16 bytes)

```
Offset  Size  Field
0x00    2     algorithm          ← 0 = AMC Hash128
0x02    2     algorithm_version  ← 1
0x04    4     canonical_version  ← 1
0x08    4     flags
0x0C    4     reserved
```

### Hash Records (id 9, required, 32 bytes)

```
Offset  Size  Field
0x00    4     kind               ← 0 artifact | 1 type_id | 2 layout | 3 signature
0x04    4     target_kind        ← 0 module | 1 type | 2 function
0x08    4     target_index
0x0C    4     flags
0x10    16    value              ← Hash128
```

The hash table is a rebuildable index of the main tables. Iteration order is not part of the wire contract; consumers must not derive identity from record ordering.

### Compatibility (id 10, optional, 44 bytes)

```
0x00 Hash128 source_type
0x10 Hash128 target_type
0x20 u32 kind                 ← identical/layout_compatible/map_compatible/incompatible
0x24 u32 map_index            ← UINT32_MAX = none
0x28 u32 flags
```

### Maps (id 11, optional, 60 bytes) and Map Operations (id 12, optional, 40 bytes)

```
Map:
0x00 Hash128 source_type
0x10 Hash128 target_type
0x20 u32 source_name_offset
0x24 u32 source_name_length
0x28 u32 target_name_offset
0x2C u32 target_name_length
0x30 u32 operation_begin
0x34 u32 operation_count
0x38 u32 flags

Map operation:
0x00 u8  opcode
0x01 u8  flags
0x02 u16 reserved
0x04 u32 source_field
0x08 u32 target_field
0x0C u32 source_offset
0x10 u32 target_offset
0x14 u32 byte_count
0x18 Hash128 auxiliary
```

### Target (id 13, required, 12 bytes)

```
0x00 u32 arch
0x04 u32 os
0x08 u32 target_abi
```

### Sources (id 14, optional, 32 bytes)

```
0x00 Hash128 type_id
0x10 u32 file_offset
0x14 u32 file_length
0x18 u32 line
0x1C u32 column
```

Debug-only source origins; excluded from ABIHash.

### Ownership and error contracts (ids 15–17)

```
Owned (52):
0x00 Hash128 type_id
0x10 Hash128 create
0x20 Hash128 destroy
0x30 u32 flags

Contract (32):
0x00 u32 target             ← parameter/return
0x04 u32 target_index
0x08 u32 mode
0x0C u32 flags
0x10 Hash128 release

Error (56):
0x00 u32 function_index
0x04 u32 status_source
0x08 u32 status_parameter
0x0C u32 value_parameter
0x10 s64 success_value
0x18 u32 flags
0x1C u32 reserved
0x20 u64 domain
0x28 u32 condition
0x2C u32 reserved2
0x30 Hash128 error_set
```

These are contracts, not layout facts; they are excluded from ABIHash.

### Platform (id 18), Lowering (19), Pointees (20), View/Range adapters (21/22), Instantiations (23)

```
Platform (8):       u32 pointer_bits; u32 endianness
Lowering (52):      Hash128 type_id; Hash128 contract_type; u32 kind; u32 status;
                    u32 reason; u32 pointer_field; u32 length_field
Pointee (36):       Hash128 pointer; Hash128 pointee; u32 flags
ViewAdapter (64):   Hash128 source_type; Hash128 target_type;
                    Hash128 data_accessor; Hash128 size_accessor
RangeAdapter (48):  Hash128 source_type; Hash128 size_accessor; Hash128 at_accessor
Instantiation (32): Hash128 request; Hash128 type
```

### Interfaces (ids 24–27)

```
Interface (40):          Hash128 id; u32 name_offset; u32 name_length; u32 version;
                         u32 method_begin; u32 method_count; u32 flags
InterfaceMethod (72):    Hash128 interface_id; u32 name_offset; u32 name_length;
                         Hash128 signature; Hash128 return_type; u32 parameter_begin;
                         u32 parameter_count; u32 slot; u32 flags
Implementation (44):     Hash128 interface_id; Hash128 concrete_type;
                         u32 binding_begin; u32 binding_count; u32 flags
MethodBinding (56):      Hash128 interface_id; Hash128 method_signature;
                         Hash128 native_function; u32 slot; u32 flags
```

Interface method parameters are ranges in the shared Parameter Table.

### Layout Encoding (id 28, required by readers, 4 bytes)

```
0x00 u32 version            ← 2 (CLE v2), little-endian
```

Every artifact written by the current toolchain carries this section. A reader rejects a missing/unsupported version and recomputes each `LayoutHash` from the type/field records before accepting the artifact.

### Error Sets (id 29, 48 bytes) and Error Codes (id 30, 36 bytes)

```
ErrorSet (48):
0x00 Hash128 id
0x10 u32 name_offset
0x14 u32 name_length
0x18 u64 domain
0x20 u32 condition
0x24 u32 flags
0x28 u32 code_begin
0x2C u32 code_count

ErrorCode (36):
0x00 Hash128 set_id
0x10 u32 name_offset
0x14 u32 name_length
0x18 u32 value
0x1C u32 condition
0x20 u32 flags
```

### Call ABI (id 32, optional, 40 bytes)

```
0x00 Hash128 function_identity  ← logical signature + variadic/this/CC
0x10 u32 target                 ← 0 SysV x86-64 | 1 Win64 x64
0x14 u32 reserved               ← record version
0x18 Hash128 call_abi
```

`function_identity` is not `Function.signature`: two functions that share a logical signature but differ in call shape have distinct identities and distinct records. The record is always keyed by the full `function_identity`; there is no legacy signature key to migrate.

### Extensions

Optional tables use their own section IDs; there is no reserved `section_id = 255` extension block in the current profile. An unknown optional section is skipped only when its directory bounds are valid. A section marked required must be understood or the artifact is rejected.

## Type / Layout / Function / Symbol Separation

This is a principle of `.abix` design:

| Concept      | Question Answered                          | Example                                   |
| ------------ | ------------------------------------------ | ----------------------------------------- |
| **Type**     | What type is this?                         | `Foo`                                     |
| **Layout**   | What does it look like at the ABI level?   | `size=32, align=8, field[a@0, b@8, c@24]` |
| **Function** | What is the logical function signature?    | `Foo* foo_create(i32, u64)`               |
| **Symbol**   | Which linker symbol does it correspond to? | `_Z11foo_createim`                        |

**Type ≠ Layout**: The same Type can have different Layouts on different platforms.

**Function ≠ Symbol**: The same Function can have different mangled Symbols with different compilers.

This avoids mixing C++/Rust/compiler-specific implementations into the `.abix` core model.

## Hash System

### Hash Width and Compat Layer

```cpp
struct Hash128 {
    uint64_t lo;
    uint64_t hi;
};
```

`.abix` canonical metadata uses Hash128; existing ABIX DLL tables and MICS runtime interfaces continue to use 64-bit hashes to maintain existing binary compatibility:

| Hash Type       | Width   | Description                                                                            |
| --------------- | ------- | -------------------------------------------------------------------------------------- |
| `TypeId`        | Hash128 | Canonical type identity in `.abix`                                                     |
| `LayoutHash`    | Hash128 | Full layout description                                                                |
| `SignatureHash` | Hash128 | Canonical function signature in `.abix`; existing DLL function tables still use Hash64 |
| `ABIHash`       | Hash128 | Entire ABI artifact                                                                    |

The `type_hash` / `sig_t` in existing runtime interfaces remain `uint64_t`. The first-generation `.abix` uses Hash128 for TypeId, LayoutHash, SignatureHash and ABIHash; the algorithm can be replaced with XXH3 / BLAKE3 / SHA-256 truncated, **without changing the `.abix` model**. The hash algorithm is identified by the `hash_algorithm` field in the Header.

Implementations must use the canonical definition of the algorithm. The dual-lane FNV value in the current C++ reference code is for testing and transition only, using a separate algorithm ID; it must not be labeled as standard FNV1A-128.

Hashes are only used for fast identity location, not as proof of content correctness. When a loader finds the same ID, it should continue to verify canonical name, layout, or signature to avoid silent errors from collisions.

### HashDescriptor and Hash Domain

The current profile uses a fixed HashDescriptor section (ID `8`, 16 bytes):

```text
u16 algorithm              = 0 (AMC Hash128)
u16 algorithm_version      = 1
u32 canonical_version      = 1
u32 flags
u32 reserved
```

The Hash Records section (ID `9`) uses 32-byte records:

```text
u32 hash_kind               = 0 artifact | 1 type_id | 2 layout | 3 signature
u32 target_kind             = 0 module | 1 type | 2 function
u32 target_index
u32 flags
u64 hash_lo
u64 hash_hi
```

The artifact hash in Identity is `ABIHash`. It comes from an independent canonical encoding that does not include section offsets, directory offsets, padding, or the physical arrangement of the String Table. Changes in canonical version or hash algorithm both change the ABIHash; package name/version do not participate in the ABIHash.

Each canonical hash value must carry the following description:

```cpp
struct HashDescriptor {
    Algorithm algorithm;
    uint16_t algorithm_version;
    uint16_t digest_bits;
    HashDomain domain;
};
```

`TypeId`, `LayoutHash`, `SignatureHash`, and `ABIHash` use different domains; even with identical input bytes, they cannot be treated as the same hash. Algorithm, version, bit width, and domain collectively determine the hash semantics.

A single `.abix` can carry multiple hash representations, e.g., legacy FNV1A-64 and modern BLAKE3-128. The Runtime chooses which representation it supports; the canonical value, once written into the artifact, cannot be changed at runtime.

The Runtime can generate a 64-bit `RuntimeKey` from a full Hash128 for HashIndex lookups, but `RuntimeKey` is only used to locate candidates; the final match must compare the full digest and descriptor.

User-defined algorithms use reserved algorithm IDs and can only be verified if the Runtime explicitly registers and supports that algorithm. Artifacts with unknown algorithms should report unsupported, and must not silently fall back to another algorithm.

### TypeId (Type Identity)

```cpp
TypeId = hash(canonical type identity)
```

Answers: **Is this the same type?**

### LayoutHash (Layout Hash)

```cpp
LayoutHash = hash(
    TypeId,
    size,
    alignment,
    field_count,
    field TypeId[],
    field offset[],
    field bitfield[],
    base_class LayoutHash[],
    vtable ABI,
    ...
)
```

Answers: **Is the memory layout compatible?**

### SignatureHash (Signature Hash)

```cpp
SignatureHash = hash(
    return TypeId,
    parameter TypeId[],
    calling_convention,
    qualifiers
)
```

Answers: **Is the function call compatible?**

### ABIHash (Overall Hash)

```cpp
ABIHash = hash(
    ABI Identity,
    all TypeId[],
    all LayoutHash[],
    all SignatureHash[],
    all Symbol[]
)
```

Answers: **Is the entire ABI identical?**

### TypeHash ≠ LayoutHash

```cpp
struct A { int a; double b; };   // TypeHash_A, LayoutHash_A
struct B { double b; int a; };   // TypeHash_B, LayoutHash_B

// TypeHash_A ≠ TypeHash_B  (different types)
// LayoutHash_A ≠ LayoutHash_B  (different layouts)
// But sizeof(A) == sizeof(B) && alignof(A) == alignof(B)  (size/align alone is insufficient!)
```

Distinguishing TypeHash and LayoutHash is fundamental to the ABIX compatibility system.

## Three Consumption Modes

### Mode A: Runtime (Dynamic)

```mermaid
graph TD
    A[".abix"] --> B["mmap"]
    B --> C["ABIX Runtime"]
    C --> D["Registry"]
    D --> E["Dynamic query"]
```

Applicable scenarios: dynamic libraries, plugins, dynamic ABI, unknown types, runtime compatibility checks.

Supports two loading modes:

| Mode                       | Description                                       |
| -------------------------- | ------------------------------------------------- |
| **Lazy mmap View**         | Lazy loading, on-demand page faults               |
| **Eager Runtime Registry** | One-time full load into Registry, fully available |

### Mode B: Static (Compile-time)

```mermaid
graph TD
    A[".abix"] --> B["AMC"]
    B --> C["foo.abix.hpp"]
    C --> D["constexpr"]
    D --> E["Compiler"]
    E --> F["inline"]
```

Example generated output:

```cpp
constexpr auto Foo_TypeId    = TypeId{0x...};
constexpr auto Foo_Layout    = TypeLayout{.size=32, .align=8, ...};
constexpr auto Foo_FieldA    = 0;   // offsetof(Foo, a)
constexpr auto Foo_FieldB    = 8;   // offsetof(Foo, b)

// MapPrivate can be fully optimized away by the compiler
template<>
struct MapPrivate<FooV1, FooV2> {
    static FooV2 map(const FooV1& src) {
        FooV2 dst;
        dst.a = src.a;              // COPY_FIELD
        dst.b = static_cast<i64>(src.b);  // CONVERT_INT
        dst.c = 0;                  // DEFAULT_FIELD
        return dst;
    }
};
```

End result: `ABI metadata → compile-time → direct offset/load/store`.

### Mode C: Hybrid (Recommended)

```mermaid
graph TD
    A[".abix"] --> B{"Known ABI?"}
    B -->|Yes| C["Compile-time<br/>MapPrivate"]
    B -->|No| D["Runtime<br/>Registry"]
    C --> E["zero/low overhead"]
    D --> F["dynamic compatibility"]
```

Static when possible, dynamic when necessary.

## Relationship with .abic

```mermaid
graph TD
    A[".abic<br/>Intent/Policy"] -->|"AMC"| B[".abix<br/>ABI Artifact<br/>+ ABI IR"]
```

| Property           | `.abic`               | `.abix`                   |
| ------------------ | --------------------- | ------------------------- |
| Positioning        | Configuration/Intent  | Facts/Artifact            |
| Format             | TOML (human-readable) | Binary (machine-readable) |
| Consumer           | AMC (build-time)      | Runtime / AMC / Compiler  |
| Runtime dependency | None                  | Yes (in Runtime mode)     |
| Source of Truth    | No                    | **Yes**                   |

## Projection System

`.abix` is the Source of Truth; all target code is its projection:

```mermaid
graph TD
    A["foo.abix"] --> B["Runtime projection"]
    A --> C["C++ projection"]
    A --> D["Rust projection"]
    A --> E["Zig projection"]
    A --> F["Debug projection"]
    B --> B1["mmap / Registry → Dynamic ABI"]
    C --> C1["foo.abix.hpp → Static ABI (constexpr)"]
    D --> D1["foo.abix.rs → Static ABI"]
    E --> E1["foo.abix.zig → Static ABI"]
    F --> F1["foo.abix.txt → Human-readable"]
```

`.abix.hpp` is not a new "ABI source file"; it is a compile-time projection of `.abix`.

## Differences from Traditional Approaches

| Approach             | Essence                        | ABIX Difference                                                           |
| -------------------- | ------------------------------ | ------------------------------------------------------------------------- |
| Reflection           | Runtime type introspection     | ABIX includes compatibility/mapping IR, not just type information         |
| Serialization        | Data encode/decode             | ABIX focuses on ABI layout compatibility, not data format                 |
| RPC                  | Remote procedure call          | ABIX focuses on local cross-DLL boundaries, not networking                |
| IDL                  | Interface description language | ABIX extracts from actual compiled artifacts, not hand-written interfaces |
| Protobuf/FlatBuffers | Data schema                    | ABIX describes memory layout ABI, not serialization schema                |

ABIX is an ABI intermediate layer positioned between source code/compiler and ABI Runtime.

## Core Concepts

| Keyword          | Description                                                                                |
| ---------------- | ------------------------------------------------------------------------------------------ |
| **Canonical**    | ABI information from different compilers/languages/platforms is first normalized           |
| **Declarative**  | `.abix` describes "what it is", not "how to write C++ code"                                |
| **Dynamic**      | Runtime can load dynamically; both sides' ABI don't need to be fully fixed at compile time |
| **Static**       | Known ABIs can be lowered by AMC to constexpr / MapPrivate / inline                        |
| **Self-hosting** | ABIX itself uses ABIX: `abix.abix` → ABIX Runtime → reads its own ABI                      |

## Complete File Relationship

```mermaid
graph TD
    A["Project"] --> B["xxx.abic<br/>Configuration"]
    B -->|"AMC"| C["xxx.abix<br/>Canonical ABI Artifact"]
    C --> D["Runtime<br/>mmap"]
    C --> E["C++<br/>.abix.hpp"]
    C --> F["Rust/Zig<br/>.abix.rs / .abix.zig"]
    D --> G["Dynamic ABI"]
    E --> H["Static ABI"]
    F --> I["Static ABI"]
```
