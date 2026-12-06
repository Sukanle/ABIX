# WASM contract sidecar（`abix.wasmcontract/1`）

<p align="center">
  中文 · <a href="wasm-contract.md">English</a>
</p>

> **状态：ABIX 0.6.0。** WASM profile 与 contract 均为 v1（`100000`）；sidecar 为 `abix.wasmcontract/1`，携带 feature mask 与 feature 记录。ABIX 拥有 profile 常量、canonical contract 字节格式与 `wasm_contract_id` 函数；AMC 拥有生成 body 的 generator。`.abix` 格式仍为 `400000`，sidecar 不嵌入 `.abix`。

## 1. 定位

`.wasmcontract` sidecar 是面向 guest 的契约，比宿主 `.abix` 更窄：

- 宿主 `.abix` 描述完整 64 位 ABI 与布局；
- `wasm_contract_id` 只覆盖 WASM-safe 子集；
- WASM-safe 子集之外的变化不得让 guest 失效；
- 加载门禁比较 `(wasm_profile_version, wasm_contract_version, wasm_contract_id)`。

sidecar 用 JSON 给工具消费；身份计算在下面的 canonical 二进制 body 上，不是 JSON 文本。JSON 的 key 顺序、空白和格式不影响 id。

## 2. Canonical 字节 body

所有定宽整数为**大端**，与 ABIX canonical structural hash 一致。文本为长度前缀 UTF-8。实体按规则稳定排序后再哈希，因此源码声明顺序不影响 id。

```text
u32 type_count
按 (type_id.lo, type_id.hi) 排序，重复 type_count 次：
    hash128 type_id
    u32     canonical_size
    u32     field_count
    按声明顺序，重复 field_count 次：
        u32     name_len
        bytes   name
        hash128 field_type_id
        u32     canonical_offset

u32 function_count
按 name 字节排序，重复 function_count 次：
    u32     name_len
    bytes   name
    hash128 signature
    u32     parameter_count
    按签名顺序，重复 parameter_count 次：
        hash128 parameter_type_id
    hash128 return_type_id

u32 interface_count
按 (id_lo, id_hi, version) 排序，重复 interface_count 次：
    hash128 id
    u32     version
    u32     method_count
    按 slot 排序，重复 method_count 次：
        u32     slot
        u32     name_len
        bytes   name
        hash128 signature

u32 event_count
按 event_id 排序，重复 event_count 次：
    u32     event_id
    u32     name_len
    bytes   name
    hash128 payload_type_id
    u32     entry_len
    bytes   entry
```

`hash128` 写为 `u64be(lo)` 后接 `u64be(hi)`。空 body 是四个 `u32` 零字段（16 字节）。

## 3. Domain 与 hash

```text
domain_tag = "ABIX-WASM-CONTRACT\0"      // ASCII，包含 NUL
domain     = FNV-1a-64(domain_tag)        // 0x6388d8a6274480d9
input      = u32be(wasm_profile_version)     // 1
             || u32be(wasm_contract_version)   // 2
             || u32be(feature_mask)            // 排序 feature 名 -> mask
             || u32be(guest_pointer_bits)      // 32 或 64
             || canonical_byte_body
id         = Hash128(domain, input)
```

`Hash128` 是 `SKL/ABIX/Util/Hash.h` 使用的双通道 canonical FNV 状态机；`ABIX_WASM_CONTRACT_DOMAIN` 固定数值 domain。第三方可以从 tag 字符串或常量复现 id。

覆盖：

- profile 与 contract version；
- WASM-safe 类型、canonical size、字段与顺序；
- WASM-safe 函数签名与类型引用；
- interface、method slot 顺序与签名；
- event、payload 类型与入口；
- profile 的 UTF-8 / error 边界规则。

排除：

- `host_abi_id`、`host_image_id`、package name/version；
- 宿主 `CALL_ABI`、宿主字段偏移、非 WASM-safe 类型；
- 构建路径、时间戳、诊断信息和 JSON 格式。

## 4. Sidecar 形状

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

正式 schema 见 [`abix.wasmcontract.schema.json`](abix.wasmcontract.schema.json)。`guest_pointer_bits` 是 profile fact，绝不写入 `target.pointer_bits`。

## 5. Header API

`include/SKL/ABIX/CABI/WASM/ABI.h` 是 C11/C++17，不依赖 runtime/MICS/STL：

- `abix_wasm_str`、`abix_wasm_span`、`abix_wasm_handle`、`abix_wasm_error`、`abix_wasm_interface`、`abix_wasm_event`；
- `ABIX_WASM_PROFILE_VERSION`、`ABIX_WASM_CONTRACT_VERSION`、`ABIX_WASM_GUEST_POINTER_BITS`；
- `ABIX_WASM_CONTRACT_DOMAIN` 与 `ABIX_WASM_CONTRACT_DOMAIN_TAG`；
- `abix_wasm_check_contract(expected, actual)` 作为加载门禁。

`include/SKL/ABIX/CABI/WASM/Codec.h` 提供 scalar、string、span、POD、handle、error、interface、event 的 static-inline canonical encode/decode。`include/SKL/ABIX/CABI/WASM/Contract.h` 提供 `abix_wasm_contract_id(profile, contract, features, guest_pointer_bits, body, size)`。

## 6. 演进

- canonical body 或 hash 输入变化 → bump `wasm_contract_version`；
- 值编码变化 → bump `wasm_profile_version`；
- 未知 profile/contract version 必须拒绝，不得猜测；
- `amc diff` / `amc compatibility` 比较 `.wasmcontract` 并报告 WASM-safe 子集漂移；ABIX 只固定门禁。
