# WASM Projection Profile (v1)

<p align="center">
  <a href="wasm-profile_zh.md">中文</a> · English
</p>

> **Status: ABIX 0.6.0.** The WASM **profile and contract are v1** (`wasm_profile_version = 1`, `wasm_contract_version = 1`), and the sidecar is `abix.wasmcontract/1`. The contract carries a sorted `features` mask for shared-memory, async-events, nested-records and wasm64. `.abix` stays `400000`, `target.pointer_bits` stays `64`, and the base value layouts are unchanged. The header-only `ABIX::wasm` layer still has no runtime/MICS dependency.

## 1. Position: a profile, not a target

WASM is **not** an ABIX target. ABIX continues to describe a 64-bit host ABI. The WASM profile describes how a subset of that contract is projected into a 32-bit guest and a host-side bridge:

```text
.abix (64-bit host ABI)
  └─ wasm profile (canonical value ABI)
       ├─ guest SDK (wasm32)
       └─ host bridge (native 64-bit, marshalling)
```

The two pointer widths are facts about different layers. They are never mixed:

| Fact                  | Value | Meaning                                                          |
| --------------------- | ----: | ---------------------------------------------------------------- |
| `target.pointer_bits` |  `64` | the ABIX target that produced the `.abix` artifact               |
| `guest_pointer_bits`  |  `32` | a fact of the WASM profile; it is not an ABIX target             |
| `.abix` layouts       |  host | the bridge uses them to validate size/align, not as guest memory |

Responsibilities are split so ABIX stays a specification owner:

| Layer       | Responsibility                                                                 |
| ----------- | ------------------------------------------------------------------------------ |
| ABIX        | profile spec, WASM-safe subset, identity/version rules, conformance vectors    |
| AMC         | `amc generate -l wasm`: `.wasmcontract`, guest SDK, host bridge skeleton       |
| EPCD        | error identity (`DomainId` + `ErrorValue`); ABIX only fixes the value contract |
| host bridge | an ordinary 64-bit ABIX consumer using the existing C ABI                      |
| guest SDK   | `wasm32` typed wrappers, canonical encode/decode, no host pointers             |

## 2. v1 scope

Profile v1 is intentionally small:

- a Rust guest targeting `wasm32-unknown-unknown`;
- one host bridge runtime (WAMR or wasmtime; AMC chooses the default);
- synchronous imports plus explicit async task entries;
- copy-in / copy-out values plus explicit shared spans;
- UTF-8 strings and flat POD records plus nested, fixed-array and optional record descriptors;
- explicit handle creation and release.

The contract carries a sorted feature mask: `copy-in-out`, `shared-memory`, `async-events`, `nested-records`, `wasm64`. A host must support every feature the guest declares. Everything else remains out of scope: other guest languages, exceptions, host pointers and host STL types.

### 2.1 Contract v1: explicit feature mask

The profile and the contract are both v1:

- `wasm_profile_version` is `1` (`100000`);
- `wasm_contract_version` is `1` (`100000`);
- the sidecar is `abix.wasmcontract/1` and carries a sorted `features` list;
- the feature names map to a mask: `copy-in-out`, `shared-memory`, `async-events`, `nested-records`, `wasm64`.

The host must support every feature the guest declares, and `wasm_contract_id` includes both the mask and `guest_pointer_bits`, so the selected surface is part of the identity.

Feature records (the base layouts do not change):

- `abix_wasm_shared_span` — `{ offset, len, flags, generation }`; the 8-byte `abix_wasm_span` stays the copy-in/copy-out form.
- `abix_wasm_event_ex` — event id, task id, state, timeout and payload; `on_event_ex` is the feature entry, while the synchronous `on_event` stays.
- `abix_wasm_record_desc` — nested / fixed-array / optional record shapes; flat POD records keep their encoding.
- `abix_wasm_async_token` / `abix_wasm_async_completion` — guest future/timer identity and completion.
- `abix_wasm_on_async` / `abix_wasm_on_cancel` entry names.

`wasm64` is a **feature**, not a profile: `guest_pointer_bits = 64` and the feature bit must agree. A wasm64 contract is kept separate from a wasm32 contract by its feature mask and contract id. Non-UTF-8 encodings remain out of scope for this contract; `abix_str8` and the string layouts are unchanged.

## 3. Canonical value encoding

### 3.1 Canonical region

A **canonical region** is one contiguous byte buffer for a call or an event. It has two logical parts:

1. the **fixed part**: parameters or fields in signature order, using the encodings below;
2. the **data area**: the UTF-8 bytes of strings and the elements of spans, in parameter order.

The encoding is deliberately independent of the host compiler:

- little-endian, fixed-width integers;
- packed: no padding between fixed-part values, records, or data-area items;
- offsets and lengths are `u32` and are relative to the start of the region;
- a region is limited to `UINT32_MAX` bytes in v1;
- `offset + length` is checked in `u64` before any access;
- guest code never receives a host pointer, `sizeof`, or `offsetof` value.

A function with parameters `(i32, string)` therefore has a 4-byte fixed part for the `i32`, a 16-byte string header, and the string bytes immediately after offset 20. The conformance vectors pin this shape.

### 3.2 Scalars

| ABIX type            | Canonical representation | Notes                                        |
| -------------------- | ------------------------ | -------------------------------------------- |
| `bool`               | `i32`                    | exactly `0` or `1`; other values fail closed |
| `i8` / `i16` / `i32` | `i32`                    | sign-extended; values outside the range fail |
| `u8` / `u16` / `u32` | `i32`                    | zero-extended; values outside the range fail |
| `i64` / `u64`        | `i64`                    | one 64-bit value, never two `i32` values     |
| `f32`                | `f32`                    | IEEE 754 binary32                            |
| `f64`                | `f64`                    | IEEE 754 binary64                            |
| enum                 | `i32`                    | the numeric value, not the host enum size    |

### 3.3 String

```text
u32 offset
u32 len        // bytes, not code points
u32 encoding   // 0 = utf8
u32 flags      // 0
```

Rules:

- profile v1 accepts `encoding = ABIX_ENCODING_UTF8` (`0`) only;
- `flags` must be `0`; the `nul_terminated` bit is not used;
- `len` counts UTF-8 bytes and must not exceed `UINT32_MAX`;
- `len == 0` is the canonical empty string and requires `offset == 0`;
- otherwise `offset` points into the data area and `offset + len` must stay inside the region;
- the bridge validates UTF-8; invalid byte sequences fail closed;
- the host side constructs `abix_str8{data, len, ABIX_ENCODING_UTF8, 0}` after the bounds check. It does not reinterpret the guest pointer.

### 3.4 Span

```text
u32 offset
u32 len        // element count, not bytes
```

Rules:

- the element type is fixed by the function signature, never inferred from the payload;
- the host bridge checks the element type's size and alignment facts from the `.abix` `TypeID` / layout tables before copying;
- elements are packed in declaration order; a span element may be a scalar or a flat POD record;
- `len == 0` requires `offset == 0`;
- the bridge checks `offset + len * element_size` with overflow-safe arithmetic;
- the bridge must not `memcpy` a host struct over a span. It encodes/decodes the canonical element representation.

### 3.5 Record

A v1 record is a **flat scalar POD**:

- fields are encoded in declaration order;
- fields are packed with no padding;
- fields are scalars, enums, booleans, or other flat scalar POD records in a later extension; v1 keeps records flat;
- pointers, references, strings, spans, handles, errors, interfaces, function pointers, unions, bitfields, and vtables are rejected inside a record.

The canonical size is the sum of the field encodings. It is not the host `sizeof` value and is never used as a host layout assertion.

### 3.6 Handle

A guest-visible handle is an opaque `u64`:

- `0` is invalid;
- the value is a bridge table id, not a host pointer;
- the guest may copy the id, but copying does not create a second owner;
- every use checks the id and its generation in the bridge;
- the host-side `abix_owner_handle` remains in the bridge table and never crosses into guest memory.

Handle lifecycle is defined in section 5.

### 3.7 Error

The canonical error value is the EPCD value contract:

```text
u64 domain
i32 value
u32 reserved   // must be 0
```

- `domain` uses the EPCD owner/module/local layout;
- `value` is an EPCD `ErrorValue`; `0` means "no error";
- `reserved` must be zero and is part of the 16-byte canonical record;
- diagnostic strings, source locations, and backtraces stay on the host and are never part of the stable error identity.

ABIX does not include EPCD headers or link EPCD. The profile fixes the value shape, not an EPCD dependency.

`abix_status` is different: it is used only for ABIX lease/loader operations. Business errors cross the WASM boundary as EPCD `{domain, value}` values. The bridge maps `abix_status` / `ErrorCode` into an EPCD domain when it has to report an ABIX operation failure.

### 3.8 Result

Profile v1 uses an out-parameter, not a multi-value return:

```text
i32 import(..., error_out *out_error)
```

- the return value is `0` on success and non-zero on failure;
- on failure the bridge writes the EPCD error into `out_error`;
- the ordinary value output is valid only on success;
- the bridge must not write a partial value and then report success;
- callers must not rely on multiple WASM return values.

### 3.9 Interface identity

An interface value is:

```text
u64 id_lo
u64 id_hi
u32 version
u32 slot
```

- `InterfaceId` is a 128-bit content hash; `id_lo` and `id_hi` are its two halves, not a pointer;
- `slot` is the `u32` method slot;
- a capability manifest is keyed by `(id_lo, id_hi, version)`;
- the host resolves the method through its own interface tables; the guest never receives a vtable or a host function pointer.

### 3.10 Event

The guest exports exactly one event entry in v1:

```text
i32 on_event(u32 event_id, u32 payload_ptr, u32 payload_len)
```

- `payload_ptr` and `payload_len` address a canonical region in guest linear memory;
- the event id and payload type are fixed by the contract;
- `0` means handled; a non-zero value is a guest-side error that the bridge records; the bridge does not turn it into a host exception;
- events are synchronous and run on the bridge's dispatch thread in v1.

## 4. WASM-safe subset

### 4.1 Allowed

| Concept              | Canonical form                                            |
| -------------------- | --------------------------------------------------------- |
| scalar / enum / bool | the table in section 3.2                                  |
| string               | UTF-8, `(offset, len, encoding, flags)`                   |
| span                 | `(offset, len)` with a signature-fixed element type       |
| flat POD record      | packed declaration order, no host layout                  |
| handle               | opaque `u64` with bridge-side generation                  |
| EPCD error           | `(domain, value, reserved)`                               |
| result               | `i32` return plus EPCD out-parameter                      |
| interface            | `(id_lo, id_hi, version, slot)`                           |
| event                | one `on_event(event_id, payload_ptr, payload_len) -> i32` |

### 4.2 Rejected

| Construct                                    | Diagnostic id                       |
| -------------------------------------------- | ----------------------------------- |
| host pointer                                 | `wasm.unsupported.pointer`          |
| host reference                               | `wasm.unsupported.reference`        |
| host `size_t`                                | `wasm.unsupported.size_t`           |
| STL type or host allocator                   | `wasm.unsupported.stl`              |
| union                                        | `wasm.unsupported.union`            |
| bitfield                                     | `wasm.unsupported.bitfield`         |
| virtual function / vtable                    | `wasm.unsupported.vtable`           |
| function pointer / callback table            | `wasm.unsupported.function_pointer` |
| view borrowed across calls                   | `wasm.unsupported.borrowed_view`    |
| owned string/span projected directly         | `wasm.unsupported.owned_view`       |
| record containing dynamic values             | `wasm.unsupported.non_pod_record`   |
| non-UTF-8 string                             | `wasm.unsupported.non_utf8_string`  |
| exception / panic / RTTI across the boundary | `wasm.unsupported.exception`        |
| asynchronous event                           | `wasm.unsupported.async_event`      |
| shared-memory buffer                         | `wasm.unsupported.shared_memory`    |
| `target.pointer_bits != 64`                  | `wasm.unsupported.pointer_bits`     |

The full stable id list, including invalid offset/length/encoding/flags, forged or stale handles, and contract/profile mismatches, is in [`test/wasm/vectors/rejections.json`](../../test/wasm/vectors/rejections.json).

### 4.3 Owned values

Profile v1 does not project `abix_owned_str8` or `abix_owned_span_*` directly. The bridge may copy the value into guest linear memory, or return a handle that the guest releases explicitly. The default is copy-in/copy-out; a borrowed view must not survive the call that produced it.

### 4.4 CALL_ABI and layouts are host facts

`CALL_ABI` describes the 64-bit host calling shape. The WASM canonical boundary does not consume it. Compatibility across the boundary uses `wasm_contract_id` and `wasm_contract_version`.

`TypeID`, `LayoutHash`, and host field offsets are identity and validation facts. They are not a guest memory model. The bridge may use them to validate a span's element size or an interface's identity; the guest must not reproduce host `sizeof`/`offsetof` values.

## 5. Handle and bridge semantics

The bridge owns a table:

```text
guest u64 id -> { abix_owner_handle owner, generation, refs, capability_mask }
```

Rules:

- the guest never holds a host pointer; it only holds the opaque id;
- `0` is invalid and never created;
- creation allocates an id, stores the host-side owner, and records a generation;
- every use checks the id and generation; a stale or forged id fails closed;
- `retain(id)` creates another guest-visible id for the same owner with its own generation, or increments a documented bridge reference count; either way the guest must release every id it holds;
- `release(id)` consumes one id; the host calls `owner.destroy(owner.object)` exactly once when the last id for that owner is released;
- the bridge may use `abix_lease_api` to keep the creating module mapped; v1 requires at least explicit release and generation validation;
- on module unload or reload the bridge drains or invalidates its table before the module is retired;
- the bridge checks capabilities before calling the host C ABI. Capability names such as `world.read`, `world.write`, or `network.send` are host/loader policy; they are not ABIX types.

A guest cannot turn an id into a host address. The bridge validates the id before it looks up any host state.

## 6. Host identity and versioning

| Name                    | Source                                       | Use                                         |
| ----------------------- | -------------------------------------------- | ------------------------------------------- |
| `host_abi_id`           | the host artifact's `ABIHash`                | provenance and diagnostics                  |
| `host_image_id`         | `metadata_id` from `.abix.meta` when present | binary identity check                       |
| `wasm_profile_version`  | profile constant; `1` in this document       | reject unknown profiles                     |
| `wasm_contract_version` | `1` in this document                         | explicit compatibility rules                |
| `wasm_contract_id`      | domain-separated canonical contract hash     | the load gate                               |
| `features`              | sorted feature names from the sidecar        | host must support every guest feature       |
| `guest_pointer_bits`    | `32` or `64`, tied to the `wasm64` feature   | guest SDK only; never `target.pointer_bits` |

`wasm_profile_version` is independent of `SKL_ABIX_FORMAT_VERSION`. It is not stored in the `.abix` header, and ABIX 0.4.x does not add a WASM section.

### 6.1 Contract hash

`wasm_contract_id` is a domain-separated hash over the WASM-safe contract, not over the whole host ABI:

```text
domain_tag = "ABIX-WASM-CONTRACT\0" (ASCII bytes, including the NUL)
input      = domain_tag || u32(wasm_profile_version) || u32(wasm_contract_version)
             || u32(feature_mask) || u32(guest_pointer_bits) || canonical_contract
id         = hash(input)          // hash_algorithm from the .abix header
```

`canonical_contract` is the stable-sorted contract body defined by the AMC `.wasmcontract` schema. ABIX fixes what must be covered and what must be excluded; AMC fixes the concrete JSON/binary serialization and records the hash algorithm in the contract.

Covered:

- `wasm_profile_version` and `wasm_contract_version`;
- the sorted feature mask and `guest_pointer_bits`;
- sorted interfaces: `InterfaceId` halves, version, ordered method slots and WASM-safe signatures;
- events: id, payload type, entry point;
- all WASM-safe function signatures and type references;
- string encoding (`UTF-8`) and the error boundary;
- canonical record/span shapes and the packed-layout rule.

Excluded:

- `host_abi_id` and `host_image_id`;
- package name and package version;
- non-WASM-safe host types and host `CALL_ABI`;
- build paths, timestamps, and diagnostics.

### 6.2 Loading rules

- the loader rejects an unknown `wasm_profile_version` or `wasm_contract_version`;
- the loader checks that it supports every guest feature (`wasm.mismatch.feature`) and that `wasm64` agrees with `guest_pointer_bits`;
- the loader compares `wasm_contract_id` before instantiation and rejects a mismatch with `wasm.mismatch.contract_id`;
- a change outside the WASM-safe subset does not invalidate a guest, because it is not part of `wasm_contract_id`;
- a change inside the subset is reported by `amc diff` / `amc compatibility` and changes `wasm_contract_id`;
- `host_image_id` is checked when present; when absent, the loader records that only the ABI/contract check was performed;
- compatibility is precomputed, never guessed at load time.

## 7. AMC and EPCD lockstep

- `amc generate -l wasm` only consumes this profile. It does not redefine ABIX semantics and does not become a runtime dependency.
- AMC emits the `.wasmcontract`, a Rust guest SDK, and a host bridge skeleton. The formal schema and canonical body are defined in [`wasm-contract.md`](wasm-contract.md); this document fixes the value profile those artifacts must satisfy.
- business errors use EPCD `{DomainId, ErrorValue}`; ABIX does not include EPCD and does not add an EPCD dependency.
- the host bridge is an ordinary 64-bit ABIX consumer; it uses the existing C ABI and may also link the header-only `ABIX::wasm` codec.
- the AMC counterpart is `memory/plan-wasm-v0.5.x-v0.6.0.md`; AMC already cites ABIX `memory/plan-v0.4.x.md` §14 as its input.

This division is the lockstep contract: ABIX owns the profile and vectors, AMC owns the generator and `.wasmcontract` schema, EPCD owns error identity, and the bridge owns the mapping in both directions.

## 8. Conformance vectors

The fixed data is in [`test/wasm/`](../../test/wasm/README.md):

- `fixtures/abix_wasm_fixture.abix` is a format `400000` artifact generated by AMC 0.4.0 from `fixtures/wasm_fixture.abic.toml`;
- `vectors/manifest.json` pins scalar, string, span, record, tuple, handle, error, interface, and event encodings;
- `vectors/rejections.json` pins the fail-closed diagnostic ids;
- `vectors/contract_id.json` pins the canonical contract id algorithm and reference bodies;
- `vectors/classification.json` pins the fixture's safe classification and the unsafe construct set;
- `check_vectors.py` generates the `.bin` files in the build tree, verifies their bytes, the contract ids and the `.abix` header, and is wired into `ctest` as `abix-wasm-vectors`.

`ABIX::wasm` (`CABI/WASM/ABI.h`, `CABI/WASM/Codec.h`, `CABI/WASM/Contract.h`) is covered by `abix-wasm-codec` and the no-runtime link check.

## 9. Non-goals in 0.6.0

- no `wasm32` target triple and no `target.pointer_bits = 32`; wasm64 is a guest feature, not a target;
- no `.abix` `WASM_PROFILE` section and no `SKL_ABIX_FORMAT_VERSION` change;
- non-UTF-8 encodings and a full language SDK matrix remain out of scope;
- no EPCD dependency and no EPCD header inclusion;
- no WAMR/wasmtime integration, bridge/handle table or guest SDK generator in ABIX;
- no full `.abix` classifier in 0.6.0: `abix_wasm_classify` remains optional, and AMC may keep its local classifier until the shared implementation lands.

## 10. Invariants and risks

1. **The profile is not a target.** `target.pointer_bits` is always `64`.
2. **No host layout in the guest.** Canonical bytes are packed and defined by this document; host `sizeof`/`offsetof` never crosses the boundary.
3. **Fail closed.** Invalid UTF-8, out-of-bounds offsets, forged handles, stale generations, and unknown versions are rejected, not guessed.
4. **No 32-bit leak.** The guest is 32-bit only inside the bridge; ABIX artifacts and targets remain 64-bit.
5. **No error coupling.** ABIX does not include EPCD; only the `(u64, i32, u32)` value shape is shared.
6. **No over-promising.** v1 is POD / UTF-8 / synchronous events only; native plugins are not sandboxed by this profile.
