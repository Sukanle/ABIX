# WASM 投影 Profile（v1）

<p align="center">
  English · <a href="wasm-profile.md">中文</a>
</p>

> **状态：ABIX 0.6.0。** WASM **profile 与 contract 均为 v1**（`wasm_profile_version = 1`、`wasm_contract_version = 1`），sidecar 为 `abix.wasmcontract/1`。contract 用排序后的 `features` 表达 shared-memory、async-events、nested-records 与 wasm64。`.abix` 保持 `400000`，`target.pointer_bits` 保持 `64`，基础值布局不变；`ABIX::wasm` 仍不依赖 runtime/MICS。

## 1. 定位：profile 不是 target

WASM **不是** ABIX 的 target。ABIX 继续描述 64 位 host ABI；WASM profile 只描述这个契约的一个子集如何投影到 32 位 guest 和 host 侧 bridge：

```text
.abix（64-bit host ABI）
  └─ wasm profile（canonical value ABI）
       ├─ guest SDK（wasm32）
       └─ host bridge（native 64-bit，marshalling）
```

两个指针宽度属于不同层，不能混用：

| 事实                  |   值 | 含义                                                  |
| --------------------- | ---: | ----------------------------------------------------- |
| `target.pointer_bits` | `64` | 产生该 `.abix` 的 ABIX target                         |
| `guest_pointer_bits`  | `32` | WASM profile 的事实，不是 ABIX target                 |
| `.abix` 布局          | host | bridge 用它校验 size/align，不把它当作 guest 内存模型 |

职责边界：

| 层          | 职责                                                                 |
| ----------- | -------------------------------------------------------------------- |
| ABIX        | profile 规范、WASM-safe 子集、身份/版本规则、conformance vectors     |
| AMC         | `amc generate -l wasm`：`.wasmcontract`、guest SDK、host bridge 骨架 |
| EPCD        | 错误身份（`DomainId` + `ErrorValue`）；ABIX 只规定值语义             |
| host bridge | 普通 64 位 ABIX 消费者，使用现有 C ABI                               |
| guest SDK   | `wasm32` typed wrapper、canonical 编解码、不持有 host 指针           |

## 2. v1 范围

profile v1 有意保持最小：

- Rust guest，目标 `wasm32-unknown-unknown`；
- 一个 host bridge runtime（WAMR 或 wasmtime，由 AMC 选默认）；
- 同步 import，加上显式 async task 入口；
- copy-in / copy-out，加上显式 shared span；
- UTF-8 string 和 flat POD record，加上 nested / fixed-array / optional record descriptor；
- 显式 handle 创建与 release。

contract 携带排序后的 feature mask：`copy-in-out`、`shared-memory`、`async-events`、`nested-records`、`wasm64`。host 必须支持 guest 声明的全部 feature。其他内容仍不在范围内：其他 guest 语言、异常、host 指针和 host STL。

### 2.1 contract v1：显式 feature mask

profile 与 contract 都是 v1：

- `wasm_profile_version` 为 `1`（`100000`）；
- `wasm_contract_version` 为 `1`（`100000`）；
- sidecar 为 `abix.wasmcontract/1`，携带排序后的 `features`；
- feature 名映射为 mask：`copy-in-out`、`shared-memory`、`async-events`、`nested-records`、`wasm64`。

host 必须支持 guest 声明的全部 feature；`wasm_contract_id` 同时包含 mask 与 `guest_pointer_bits`，因此所选能力面就是身份的一部分。

feature 记录（基础布局不变）：

- `abix_wasm_shared_span` — `{ offset, len, flags, generation }`；8 字节 `abix_wasm_span` 仍是 copy-in/copy-out 形式。
- `abix_wasm_event_ex` — event id、task id、state、timeout 与 payload；`on_event_ex` 是 feature 入口，同步 `on_event` 保留。
- `abix_wasm_record_desc` — nested / fixed-array / optional record 形状；flat POD record 编码不变。
- `abix_wasm_async_token` / `abix_wasm_async_completion` — guest future/timer 身份与完成。
- `abix_wasm_on_async` / `abix_wasm_on_cancel` 入口名。

`wasm64` 是 **feature**，不是 profile：`guest_pointer_bits = 64` 且 feature 位必须一致。wasm64 contract 通过 feature mask 与 contract id 和 wasm32 contract 区分。非 UTF-8 编码仍不在本 contract 范围内；`abix_str8` 与 string 布局不变。

## 3. canonical 值编码

### 3.1 canonical region

**canonical region** 是一次调用或一个 event 的连续字节 buffer，逻辑上分两部分：

1. **fixed part**：参数或字段按签名顺序排列，使用下文的编码；
2. **data area**：string 的 UTF-8 字节和 span 的元素，按参数顺序追加。

编码刻意独立于 host 编译器：

- little-endian，固定宽度整数；
- packed：fixed part 的值之间、record 字段之间、data area 的项之间都不填充；
- offset 和 len 都是 `u32`，相对 region 起点；
- v1 的 region 最大 `UINT32_MAX` 字节；
- 任何访问前都用 `u64` 检查 `offset + length`；
- guest 永远拿不到 host 指针、`sizeof` 或 `offsetof`。

因此 `(i32, string)` 参数的 fixed part 是 4 字节 `i32` 加 16 字节 string header， string 字节紧跟在 offset 20 之后。conformance vectors 固定了这个形状。

### 3.2 scalar

| ABIX 类型            | canonical 表示 | 说明                                  |
| -------------------- | -------------- | ------------------------------------- |
| `bool`               | `i32`          | 只能是 `0` 或 `1`；其他值 fail closed |
| `i8` / `i16` / `i32` | `i32`          | 符号扩展；超出范围 fail closed        |
| `u8` / `u16` / `u32` | `i32`          | 零扩展；超出范围 fail closed          |
| `i64` / `u64`        | `i64`          | 一个 64 位值，不能拆成两个 `i32`      |
| `f32`                | `f32`          | IEEE 754 binary32                     |
| `f64`                | `f64`          | IEEE 754 binary64                     |
| enum                 | `i32`          | 数值本身，不使用 host enum 大小       |

### 3.3 string

```text
u32 offset
u32 len        // 字节数，不是 code point 数
u32 encoding   // 0 = utf8
u32 flags      // 0
```

规则：

- profile v1 只接受 `encoding = ABIX_ENCODING_UTF8`（`0`）；
- `flags` 必须为 `0`；不使用 `nul_terminated` 位；
- `len` 是 UTF-8 字节数，不得超过 `UINT32_MAX`；
- `len == 0` 是规范空串，且要求 `offset == 0`；
- 否则 `offset` 指向 data area，且 `offset + len` 必须在 region 内；
- bridge 校验 UTF-8；非法字节序列 fail closed；
- host 侧在边界检查后构造 `abix_str8{data, len, ABIX_ENCODING_UTF8, 0}`，不直接复用 guest 指针。

### 3.4 span

```text
u32 offset
u32 len        // 元素个数，不是字节数
```

规则：

- 元素类型由函数签名固定，不能从 payload 推断；
- host bridge 在复制前用 `.abix` 的 `TypeID` / layout 事实校验元素 size/align；
- 元素按声明顺序 packed；元素可以是 scalar 或 flat POD record；
- `len == 0` 要求 `offset == 0`；
- bridge 用溢出安全的算术检查 `offset + len * element_size`；
- bridge 不得把 host struct 直接 `memcpy` 到 span；必须按 canonical 元素编码处理。

### 3.5 record

v1 的 record 是 **flat scalar POD**：

- 字段按声明顺序编码；
- 字段间 packed，不填充；
- 字段是 scalar、enum、bool；v1 保持 flat；
- record 内禁止指针、引用、string、span、handle、error、interface、函数指针、 union、bitfield、vtable。

canonical size 是各字段编码大小之和，不是 host `sizeof`，也不能当作 host 布局断言。

### 3.6 handle

guest 可见的 handle 是不透明 `u64`：

- `0` 无效；
- 值是 bridge table id，不是 host 指针；
- guest 可以复制 id，但复制不会产生第二个 owner；
- 每次使用都在 bridge 中检查 id 和 generation；
- host 侧 `abix_owner_handle` 留在 bridge table 中，永不进入 guest 内存。

handle 生命周期见第 5 节。

### 3.7 error

canonical error 使用 EPCD 值契约：

```text
u64 domain
i32 value
u32 reserved   // 必须为 0
```

- `domain` 使用 EPCD 的 owner/module/local 布局；
- `value` 是 EPCD `ErrorValue`；`0` 表示无错误；
- `reserved` 必须为 0，是 16 字节 canonical record 的一部分；
- 诊断字符串、源码位置、backtrace 留在 host，不进入稳定错误身份。

ABIX 不 include EPCD、不 link EPCD。profile 只固定值的形状，不引入 EPCD 依赖。

`abix_status` 是另一件事：它只用于 ABIX 自身的 lease/loader 操作。WASM 业务错误以 EPCD `{domain, value}` 跨界；bridge 在需要报告 ABIX 操作失败时，负责把 `abix_status` / `ErrorCode` 映射到 EPCD domain。

### 3.8 result

profile v1 使用 out-param，而不是多返回值：

```text
i32 import(..., error_out *out_error)
```

- 返回 `0` 表示成功，非 `0` 表示失败；
- 失败时 bridge 把 EPCD error 写入 `out_error`；
- 普通 value 输出只在成功时有效；
- bridge 不得先写部分 value 再报告成功；
- 调用方不得依赖 WASM 多返回值。

### 3.9 interface 身份

interface 值是：

```text
u64 id_lo
u64 id_hi
u32 version
u32 slot
```

- `InterfaceId` 是 128 位内容哈希；`id_lo` / `id_hi` 是它的两半，不是指针；
- `slot` 是 `u32` method slot；
- capability manifest 以 `(id_lo, id_hi, version)` 为键；
- host 通过自己的 interface 表解析方法；guest 永远拿不到 vtable 或 host 函数指针。

### 3.10 event

v1 的 guest 只导出一个 event 入口：

```text
i32 on_event(u32 event_id, u32 payload_ptr, u32 payload_len)
```

- `payload_ptr` / `payload_len` 指向 guest linear memory 中的 canonical region；
- event id 和 payload 类型由 contract 固定；
- 返回 `0` 表示已处理；非 `0` 是 guest 错误，由 bridge 记录，不转成 host 异常；
- v1 的 event 是同步的，在 bridge 的 dispatch 线程上运行。

## 4. WASM-safe 子集

### 4.1 允许

| 概念                 | canonical 形式                                             |
| -------------------- | ---------------------------------------------------------- |
| scalar / enum / bool | 第 3.2 节的表                                              |
| string               | UTF-8，`(offset, len, encoding, flags)`                    |
| span                 | `(offset, len)`，元素类型由签名固定                        |
| flat POD record      | packed 声明顺序，不使用 host 布局                          |
| handle               | 不透明 `u64`，bridge 侧带 generation                       |
| EPCD error           | `(domain, value, reserved)`                                |
| result               | `i32` 返回 + EPCD out-param                                |
| interface            | `(id_lo, id_hi, version, slot)`                            |
| event                | 单个 `on_event(event_id, payload_ptr, payload_len) -> i32` |

### 4.2 拒绝

| 构造                        | 诊断 id                             |
| --------------------------- | ----------------------------------- |
| host 指针                   | `wasm.unsupported.pointer`          |
| host 引用                   | `wasm.unsupported.reference`        |
| host `size_t`               | `wasm.unsupported.size_t`           |
| STL 类型或 host allocator   | `wasm.unsupported.stl`              |
| union                       | `wasm.unsupported.union`            |
| bitfield                    | `wasm.unsupported.bitfield`         |
| virtual function / vtable   | `wasm.unsupported.vtable`           |
| 函数指针 / callback table   | `wasm.unsupported.function_pointer` |
| 跨调用借用 view             | `wasm.unsupported.borrowed_view`    |
| 直接投影 owned string/span  | `wasm.unsupported.owned_view`       |
| 含动态值的 record           | `wasm.unsupported.non_pod_record`   |
| 非 UTF-8 string             | `wasm.unsupported.non_utf8_string`  |
| 异常 / panic / RTTI 跨界    | `wasm.unsupported.exception`        |
| 异步 event                  | `wasm.unsupported.async_event`      |
| 共享内存 buffer             | `wasm.unsupported.shared_memory`    |
| `target.pointer_bits != 64` | `wasm.unsupported.pointer_bits`     |

完整的稳定 id 列表（包括非法 offset/length/encoding/flags、伪造或过期 handle、 contract/profile 不匹配）在 [`test/wasm/vectors/rejections.json`](../../test/wasm/vectors/rejections.json)。

### 4.3 owned 值

profile v1 不直接投影 `abix_owned_str8` / `abix_owned_span_*`。bridge 可以把值复制到 guest linear memory，或返回一个由 guest 显式 release 的 handle。默认是 copy-in/copy-out；借用的 view 不得活过产生它的那次调用。

### 4.4 CALL_ABI 和布局是 host 事实

`CALL_ABI` 描述 64 位 host 调用形状；WASM canonical 边界不消费它。跨界兼容性使用 `wasm_contract_id` 和 `wasm_contract_version`。

`TypeID`、`LayoutHash`、host 字段 offset 是身份和校验事实，不是 guest 内存模型。 bridge 可以用它们校验 span 元素 size 或 interface 身份；guest 不得复制 host `sizeof`/`offsetof` 的值。

## 5. handle 与 bridge 语义

bridge 维护一张表：

```text
guest u64 id -> { abix_owner_handle owner, generation, refs, capability_mask }
```

规则：

- guest 不持有 host 指针，只持有不透明 id；
- `0` 无效，且不会被创建；
- 创建时分配 id、保存 host 侧 owner、记录 generation；
- 每次使用都检查 id 和 generation；伪造或过期 id fail closed；
- `retain(id)` 可以为同一个 owner 创建另一个 guest 可见 id（各自带 generation），或按 bridge 文档增加引用计数；无论哪种，guest 必须 release 它持有的每个 id；
- `release(id)` 消耗一个 id；最后一个 id 释放时，host 恰好调用一次 `owner.destroy(owner.object)`；
- bridge 可选使用 `abix_lease_api` 保持创建模块映射；v1 至少要求显式 release 和 generation 校验；
- 模块 unload/reload 时，bridge 必须先 drain 或失效自己的表，再 retire 模块；
- bridge 在调用 host C ABI 前检查 capability。`world.read`、`world.write`、`network.send` 等名字是 host/loader 策略，不是 ABIX 类型。

guest 不能把 id 变成 host 地址；bridge 在查任何 host 状态前先校验 id。

## 6. host 身份与版本

| 名称                    | 来源                                     | 用途                                     |
| ----------------------- | ---------------------------------------- | ---------------------------------------- |
| `host_abi_id`           | host artifact 的 `ABIHash`               | provenance 与诊断                        |
| `host_image_id`         | `.abix.meta` 的 `metadata_id`（存在时）  | 二进制身份校验                           |
| `wasm_profile_version`  | profile 常量；本文为 `1`                 | 拒绝未知 profile                         |
| `wasm_contract_version` | `.wasmcontract` 的 contract 版本         | 显式兼容规则                             |
| `wasm_contract_id`      | domain-separated canonical contract hash | 加载门禁                                 |
| `guest_pointer_bits`    | profile 事实；`32`                       | 仅 guest SDK；不是 `target.pointer_bits` |

`wasm_profile_version` 独立于 `SKL_ABIX_FORMAT_VERSION`，不写进 `.abix` header， ABIX 0.4.x 也不新增 WASM section。

### 6.1 contract hash

`wasm_contract_id` 是 WASM-safe contract 的 domain-separated hash，不是整个 host ABI：

```text
domain_tag = "ABIX-WASM-CONTRACT\0"（ASCII 字节，包含 NUL）
input      = domain_tag || u32(wasm_profile_version) || u32(wasm_contract_version)
             || canonical_contract
id         = hash(input)          // hash_algorithm 取自 .abix header
```

`canonical_contract` 是 AMC `.wasmcontract` schema 定义的稳定排序 contract body。 ABIX 固定必须覆盖和必须排除的字段；AMC 固定具体 JSON/二进制序列化，并在 contract 中记录 hash 算法。

覆盖：

- `wasm_profile_version` 和 `wasm_contract_version`；
- 排序后的 interface：`InterfaceId` 两半、version、有序 method slot 和 WASM-safe 签名；
- event：id、payload 类型、入口；
- 所有 WASM-safe 函数签名和类型引用；
- string 编码（UTF-8）和错误边界；
- canonical record/span 形状和 packed 规则。

排除：

- `host_abi_id` 和 `host_image_id`；
- package name / package version；
- 非 WASM-safe 的 host 类型和 host `CALL_ABI`；
- build path、timestamp、诊断信息。

### 6.2 加载规则

- loader 拒绝未知 `wasm_profile_version` 或 `wasm_contract_version`；
- loader 在实例化前比较 `wasm_contract_id`，不匹配以 `wasm.mismatch.contract_id` 拒绝；
- WASM-safe 子集之外的 host ABI 变化不会让 guest 失效，因为它不在 `wasm_contract_id` 中；
- 子集内的变化由 `amc diff` / `amc compatibility` 报告，并改变 `wasm_contract_id`；
- `host_image_id` 存在时校验；缺失时 loader 明确记录“只做了 ABI/contract 校验”；
- 兼容性在加载前预计算，不在加载期猜测。

## 7. AMC / EPCD 锁步

- `amc generate -l wasm` 只消费本 profile，不重新定义 ABIX 语义，不成为 runtime 依赖。
- AMC 输出 `.wasmcontract`、Rust guest SDK、host bridge 骨架。正式 schema 与 canonical body 见 [`wasm-contract_zh.md`](wasm-contract_zh.md)；本文固定这些产物必须满足的值 profile。
- 业务错误使用 EPCD `{DomainId, ErrorValue}`；ABIX 不 include EPCD，也不新增 EPCD 依赖。
- host bridge 是普通 64 位 ABIX 消费者，使用现有 C ABI，也可以链接 header-only `ABIX::wasm` codec。
- AMC 侧对应计划是 `memory/plan-wasm-v0.5.x-v0.6.0.md`；AMC 已引用 ABIX `memory/plan-v0.4.x.md` §14 作为输入。

这就是锁步契约：ABIX 拥有 profile、vectors、canonical id 与 codec；AMC 拥有 generator 和 `.wasmcontract` 产物，EPCD 拥有错误身份，bridge 拥有双向映射。

## 8. conformance vectors

固定数据在 [`test/wasm/`](../../test/wasm/README.md)：

- `fixtures/abix_wasm_fixture.abix` 是 AMC 0.4.0 从 `fixtures/wasm_fixture.abic.toml` 生成的 format `400000` artifact；
- `vectors/manifest.json` 固定 scalar、string、span、record、tuple、handle、error、interface、event 编码；
- `vectors/rejections.json` 固定 fail-closed 诊断 id；
- `vectors/contract_id.json` 固定 canonical contract id 算法与参考 body；
- `vectors/classification.json` 固定 fixture 的 safe 分类与 unsafe 构造集合；
- `check_vectors.py` 在构建目录生成 `.bin` 并校验字节、contract id 与 `.abix` header，作为 `abix-wasm-vectors` 接入 `ctest`。

`ABIX::wasm`（`CABI/WASM/ABI.h`、`CABI/WASM/Codec.h`、`CABI/WASM/Contract.h`）由 `abix-wasm-codec` 和 no-runtime 链接检查覆盖。

## 9. 0.6.0 明确不做

- 不加 `wasm32` target triple，不把 `pointer_bits` 改成 `32`；
- 不加 `.abix` `WASM_PROFILE` section，不 bump `SKL_ABIX_FORMAT_VERSION`；
- 不引入 EPCD 依赖，不 include EPCD header；
- 不在 ABIX 内实现 WAMR/wasmtime 集成、bridge/handle table 或 guest SDK generator；
- 0.6.0 不做完整 `.abix` classifier：`abix_wasm_classify` 仍为可选，AMC 可以继续使用本地 classifier，直到共享实现落地。

## 10. 不变量与风险

1. **profile 不是 target。** `target.pointer_bits` 永远是 `64`。
2. **guest 里没有 host 布局。** canonical 字节由本规范定义，host `sizeof`/`offsetof` 不跨界。
3. **fail closed。** 非法 UTF-8、越界 offset、伪造 handle、过期 generation、未知版本一律拒绝，不猜测。
4. **32 位不泄漏。** guest 只在 bridge 内部是 32 位；ABIX artifact 和 target 仍是 64 位。
5. **错误不耦合。** ABIX 不 include EPCD，只共享 `(u64, i32, u32)` 值形状。
6. **不过度承诺。** v1 只支持 POD / UTF-8 / 同步 event；原生插件不在本 profile 的沙箱范围内。
