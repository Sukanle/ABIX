# WASM contract sidecar (`abix.wasmcontract/1`)

<p align="center">
  <a href="wasm-contract_zh.md">中文</a> · English
</p>

> **Status: ABIX 0.6.0.** The WASM profile and contract are v1 (`100000`); the sidecar is `abix.wasmcontract/1` and carries the feature mask and the feature records. ABIX owns the canonical bytes and `wasm_contract_id`; AMC owns the generator. The `.abix` format remains `400000`; the sidecar is not embedded.

## 1. Position

The `.wasmcontract` sidecar is the guest-facing contract. It is narrower than the host `.abix`:

- the host `.abix` describes the full 64-bit ABI and its layouts;
- `wasm_contract_id` only covers the WASM-safe subset;
- a change outside the WASM-safe subset must not invalidate a guest;
- the load gate compares `(wasm_profile_version, wasm_contract_version, wasm_contract_id)`.

The sidecar is JSON for tooling. The identity is computed over the canonical binary body defined below, not over the JSON spelling. Key order, whitespace and formatting therefore do not affect the id.

## 2. Canonical byte body

All fixed-width integers are **big-endian**, matching ABIX's canonical structural hashes. Text is length-prefixed UTF-8. Entities are sorted as specified before hashing, so declaration order in the source does not affect the id.

```text
u32 type_count
repeat type_count, sorted by (type_id.lo, type_id.hi):
    hash128 type_id
    u32     canonical_size
    u32     field_count
    repeat field_count, declaration order:
        u32     name_len
        bytes   name
        hash128 field_type_id
        u32     canonical_offset

u32 function_count
repeat function_count, sorted by name bytes:
    u32     name_len
    bytes   name
    hash128 signature
    u32     parameter_count
    repeat parameter_count, signature order:
        hash128 parameter_type_id
    hash128 return_type_id

u32 interface_count
repeat interface_count, sorted by (id_lo, id_hi, version):
    hash128 id
    u32     version
    u32     method_count
    repeat method_count, sorted by slot:
        u32     slot
        u32     name_len
        bytes   name
        hash128 signature

u32 event_count
repeat event_count, sorted by event_id:
    u32     event_id
    u32     name_len
    bytes   name
    hash128 payload_type_id
    u32     entry_len
    bytes   entry
```

`hash128` is written as `u64be(lo)` followed by `u64be(hi)`. A zero-length body is four `u32` zero fields (16 bytes).

## 3. Domain and hash

```text
domain_tag = "ABIX-WASM-CONTRACT\0"      // ASCII, including NUL
domain     = FNV-1a-64(domain_tag)        // 0x6388d8a6274480d9
input      = u32be(wasm_profile_version)     // 1
             || u32be(wasm_contract_version)   // 2
             || u32be(feature_mask)            // sorted feature names -> mask
             || u32be(guest_pointer_bits)      // 32 or 64, tied to wasm64
             || canonical_byte_body
id         = Hash128(domain, input)
```

`Hash128` is the canonical two-lane FNV state machine used by `SKL/ABIX/Util/Hash.h`; `ABIX_WASM_CONTRACT_DOMAIN` pins the numeric domain. A third party can reproduce the id from the tag string or from the constant.

Covered:

- profile and contract versions;
- the feature mask and `guest_pointer_bits`;
- types that are WASM-safe, their canonical size, fields and order;
- WASM-safe function signatures and type references;
- interfaces, ordered method slots and signatures;
- events, payload types and entry points;
- UTF-8/error-boundary rules from the profile.

Excluded:

- `host_abi_id`, `host_image_id`, package name/version;
- host `CALL_ABI`, host field offsets, non-WASM-safe types;
- build paths, timestamps, diagnostics and JSON formatting.

## 4. Sidecar shape

```json
{
  "schema": "abix.wasmcontract/1",
  "wasm_profile_version": 100000,
  "wasm_contract_version": 100000,
  "features": [
    "copy-in-out",
    "shared-memory",
    "async-events",
    "nested-records"
  ],
  "host_abi_id": "0x547f888792e5210863c346191a96c3a9",
  "host_image_id": "0xf8f892fa9e71a205281c99cdc73e4301",
  "wasm_contract_id": "0x...:0x...",
  "guest_pointer_bits": 32,
  "shared_spans": [],
  "tasks": [],
  "types": [],
  "functions": [],
  "interfaces": [],
  "events": []
}
```

The formal schema is [`abix.wasmcontract.schema.json`](abix.wasmcontract.schema.json). `features` is sorted and unique; `shared_spans` and `tasks` are optional additive arrays. `guest_pointer_bits` is a profile fact and is never copied into `target.pointer_bits`.

## 5. Header API

`include/SKL/ABIX/CABI/WASM/ABI.h` is C11/C++17 and has no runtime/MICS/STL dependency:

- the base records (`abix_wasm_str`, `abix_wasm_span`, `abix_wasm_handle`, `abix_wasm_error`, `abix_wasm_interface`, `abix_wasm_event`) plus the feature records (`abix_wasm_shared_span`, `abix_wasm_event_ex`, `abix_wasm_record_desc`, `abix_wasm_async_token`, `abix_wasm_async_completion`);
- `ABIX_WASM_PROFILE_VERSION`, `ABIX_WASM_CONTRACT_VERSION`, `ABIX_WASM_GUEST_POINTER_BITS`;
- `ABIX_WASM_CONTRACT_DOMAIN` and `ABIX_WASM_CONTRACT_DOMAIN_TAG`;
- `abix_wasm_check_contract` and `abix_wasm_check_features` for the gate.

`include/SKL/ABIX/CABI/WASM/Codec.h` provides static-inline canonical encode/decode for scalars, strings, spans, POD, handle, error, interface and event. `include/SKL/ABIX/CABI/WASM/Contract.h` provides `abix_wasm_contract_id(profile, contract, features, guest_pointer_bits, body, size)`.

## 6. Evolution

- A change to the canonical body or hash input requires a `wasm_contract_version` bump.
- `wasm_contract_id` includes the feature mask and `guest_pointer_bits`, so enabling a feature changes the id; `verify` / `diff` / `context` compare that id.
- A change to the value encodings requires a `wasm_profile_version` bump.
- Unknown profile or contract version is rejected, never guessed.
- `amc diff` / `amc compatibility` compare `.wasmcontract` files and report the WASM-safe subset drift; ABIX only fixes the gate.
