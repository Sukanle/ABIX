# .abix — Canonical ABI Artifact

<p align="center">
  中文 · <a href="abix.md">English</a>
</p>

<details>

<summary>目录</summary>

- [定位](#定位)
- [核心职责](#核心职责)
- [格式：Binary](#格式binary)
- [整体结构](#整体结构)
- [各节详解](#各节详解)
- [Type / Layout / Function / Symbol 分离](#type-layout-function-symbol-分离)
- [Hash 体系](#hash-体系)
- [三种消费方式](#三种消费方式)
- [与 .abic 的关系](#与-abic-的关系)
- [投影体系](#投影体系)
- [与传统方案的区别](#与传统方案的区别)
- [核心理念](#核心理念)
- [完整文件关系](#完整文件关系)

</details>

## 定位

`.abix` 是 ABIX 体系的核心产物：与具体语言、编译器、C++ ABI 无关的规范化 ABI 元数据容器。

```
.abic = Intent / Policy    （配置/意图）
.abix = Fact / Artifact    （事实/产物）
```

`.abix` 可以理解为：

- **ABI Object File** — 类比 `.o` / `.obj`，但描述的是 ABI 而非机器码
- **ABI IR** — 类比 LLVM IR，但描述的是 ABI 布局/兼容/映射而非控制流
- **ABI Bytecode** — 可被 Runtime 直接 `mmap` 消费，也可被 AMC 降级为编译期代码

## 核心职责

| 职责          | 说明                                        |
| ------------- | ------------------------------------------- |
| 记录 ABI 事实 | 类型、布局、字段、函数、符号的真实状态      |
| 记录 ABI IR   | Map 操作的中间表示（语言无关）              |
| 记录兼容性    | LayoutHash / SignatureHash / Compat         |
| 支持 mmap     | 二进制格式，零反序列化，直接访问            |
| 支持投影      | 可被 AMC 投影为 C++ / Rust / Zig 等目标代码 |

## 格式：Binary

`.abix` 面向 **Runtime / AMC / Compiler**，因此使用二进制格式。

### 设计原则

| 原则          | 说明                                                                                       |
| ------------- | ------------------------------------------------------------------------------------------ |
| 固定宽度      | `u8` / `u16` / `u32` / `u64` / `i8` / `i16` / ...，不使用 `sizeof(long)` / `sizeof(void*)` |
| 不保存裸指针  | 使用 `TypeId` / `Offset` / `Index` 引用，而非指针                                          |
| Offset-based  | 所有表通过偏移量/索引访问                                                                  |
| Little endian | 统一字节序                                                                                 |
| Compact       | 针对 cache locality / compactness / sequential access / random access 优化                 |
| mmap-friendly | 可直接 `mmap("foo.abix")` 后访问 Header → Section → Record                                 |
| 无冗余        | 不保存可从其他表推导的信息                                                                 |

### "无需反序列化" ≠ "零运行时成本"

`mmap` 后仍可能存在：page fault / cache miss / bounds check / hash lookup / pointer chasing。因此 `.abix` 针对访问模式优化布局。

## 整体结构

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

相比初始设计的变更：

| 移除/变更                                       | 原因                                                                 |
| ----------------------------------------------- | -------------------------------------------------------------------- |
| `Target` 节                                     | 合并入 `ABI Identity`，职责统一为"此 artifact 的编译环境"            |
| `Hash Records`                                  | required section，保存 HashDescriptor 与 canonical hash records      |
| `Compat Table` 中的 `source/target_layout_hash` | 由 source/target TypeId 查 Type Table → LayoutHash 推导              |
| Type Table 中的 `field_begin` / `field_count`   | 保存在 Type record 中；没有独立 Layout Table                         |
| Symbol Table 中的 `target_hash`                 | 改为 `(target_kind, target_index)` typed index                       |
| Parameter Table 中的 `position`                 | 由数组顺序推导                                                       |
| Field Table 中的 `size`                         | 默认从字段 TypeId 对应的 Layout 推导（仅数组/opaque 等特殊情况保留） |

## 各节详解

### Header

```
Offset  Size  Field
0x00    u32   magic              = 0x58494241  ("ABIX")
0x04    u32   format_version     = SKL_ABIX_FORMAT_VERSION（0.4.0 时为 400 000）
0x08    u16   hash_algorithm     = 0 (AMC Core development Hash128)
                                      | 1 (xxh3) | 2 (blake3)
0x0A    u16   reserved           = 0
0x0C    u32   flags
0x10    u32   section_count      ← Section Directory 条目数
0x14    u32   section_dir_offset ← Section Directory 偏移
```

`format_version` 是 [`SKL/ABIX/Util/Version.h`](../../include/SKL/ABIX/Util/Version.h) 定义的打包数值版本：`major * 10'000'000 + minor * 100'000 + patch`。`.abix` 容器的编号从 0.4.0（400 000）重新开始，只在 wire 布局变化时前进，与项目版本相互独立。先前的 `u16` 计数器（1–5）不再读写：reader 只接受 `SKL_ABIX_FORMAT_VERSION` 本身，其余一律拒绝。

Hash 算法明确记录在 Header 中，而非隐含在实现里，从而使 `.abix` 保持为稳定的 ABI artifact。

新增 Section Directory 替代固定的 `*_offset` 字段，避免新增 section 时修改 Header 布局。

### 当前实现 Profile

Header 为 24 字节，Section Directory 每条记录 24 字节。required sections 为：

`1 Strings`、`2 Identity`、`13 Target`、`3 Types`、`4 Fields`、`5 Functions`、`6 Parameters`、`7 Symbols`、`8 HashDescriptor`、`9 HashRecords`。

`layout_encoding`（section id 28）是 reader 必须理解的 section，携带一个 little-endian `u32`，值为 `2`（Canonical Layout Encoding v2）。缺少或版本不匹配的 artifact 会被拒绝；reader 在接受前必须从 type/field 记录复算每个 `LayoutHash`。

optional sections 为 `31 TypeElements`（稀疏数组元素 TypeID）、`32 CallAbi`（按完整 function identity 索引的 call-ABI digest）、`33 FunctionSymbols`（每函数 linker symbol）、`34 TypeStrings`（类型级 ABIX-STD 字符串编码）、`35 Validation`（一个 `u32`：`0` none、`1` boundary、`2` debug），以及分发策略表 `36 PluginPolicy`（一条 60 字节记录：encoding 版本、tier、metadata transport、image layout、flags、host/loader 字符串引用、requirement/capability 计数、可选 16 字节 host build id）、`37 PluginRequirements`、`38 PluginCapabilities`，以及下面的 contract/projection 表（`10`–`12`、`14`–`27`、`29`–`30`）。

Plugin policy 是分发元数据，不是 ABI 事实，不进入 `ABIHash`。reader 校验目录、拒绝未知 required section，并对未知 policy encoding 版本、枚举值、flag 或越界字符串 fail-closed；没有 `36 PluginPolicy` 的 leaf artifact 合法。

`Validation` 是代码生成策略，不是 ABI 事实：不进入 `TypeID`、`LayoutHash`、`CALL_ABI` 与 `ABIHash`。缺少该 section 时默认 `boundary`（1）。

`TypeStrings` 是 `{ u32 type_index; u32 encoding; u32 flags; }`（每项 12 字节）的附加表。`encoding` 是 ABIX-STD 值（0..12）；`flags` 在当前格式中必须为 0。未知 encoding 或 flag 位 fail closed。encoding 参与 `TypeID`，不参与 `LayoutHash` 与 `CALL_ABI`，因此编码变更二进制兼容、契约不兼容。`abix_str8/16/32` 是动态视图，不写 `TypeStrings`；`abix_text_<enc>` 与 `abix_owned_text_<enc>` 写。

string 引用一律为 `(offset, length)`；Identity record 还携带 package name 和 package version。reader 会拒绝错误目录范围、错误 required entry size、越界字符串引用、非法 TypeKind/SymbolKind、重复 function identity/symbol，以及不满足 Core layout/type 引用不变量的 artifact。

Directory entry 为 `{section_id, offset, byte_length, count, entry_size, flags}`。`flags.required` 要求 reader 认识该 section；未知 optional section 可以安全跳过。

### 旧格式

数值版本系统之前的 artifact 在 `0x04` 处是 16 位计数器 `1`–`5`，`0x06` 处是 hash 算法。这类文件不再读取：Header 布局已变化（version 字段扩为 `u32`，Header 从 20 字节变为 24 字节），旧 artifact 会在 magic/version 检查处直接失败，而不是按猜测的偏移解码。`v4`/`v5` 兼容规则与按逻辑 signature 索引的旧 `CallAbi` 迁移已移除；`CallAbi` record 始终按完整 `function_identity` 索引，逻辑 signature key 会被拒绝。

optional section 的语义与版本迁移无关，保持不变：

- 缺少 `FunctionSymbols` section（或记录为空）表示“使用函数源码名”；
- 缺少 `CallAbi` section 表示该 artifact 不携带 call-ABI digest；
- 缺少 `TypeElements` section 表示没有数组携带元素身份，因此缺少元素身份的数组类型保持 unsupported，而不是猜测。
- 缺少 `TypeStrings` section 表示没有类型级字符串编码（动态 `abix_str8/16/32`），reader 不得从类型名推断编码。

运行时集成使用 `SKL/ABIX/Metadata/Descriptor.h` 的固定布局 descriptor。MICS Runtime 的 `TypeId` 与 ABIX `model::TypeId` 均为完整 Hash128；跨命名空间转换必须通过显式的 `SKL/ABIX/Bridge/MICS.h` 函数完成，禁止将 ABI 身份截断为单个 `uint64_t`。

`SKL/ABIX/Runtime/TypeRegistry.h` 提供 `runtime::TypeRegistry<Capacity>` bridge。它接收生成的 `ModuleDescriptor`，在写入前完成 module 级完整性检查、重复 TypeId 检查和字段/函数类型引用检查；失败时不会留下部分注册结果。成功后同时保留 runtime descriptor 指针和 canonical `metadata::TypeRegistry` entry，可按 Hash128 或名称查询。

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
                            | 32 CallAbi | 33 FunctionSymbols | 34 TypeStrings | 35 Validation
0x04    u32   offset            ← 该 section 在文件中的偏移
0x08    u32   byte_length       ← section 的完整字节长度
0x0C    u32   count             ← 该 section 的记录数
0x10    u32   entry_size        ← 固定记录大小；0 表示变长 section
0x14    u32   flags             ← bit 0: required
```

### ABI Identity

合并原 `Target` 节，统一描述此 artifact 的编译环境：

```
Offset  Size  Field
0x00    u32   arch               = 0 (x86_64) | 1 (aarch64) | 2 (riscv64) | ...
0x04    u32   os                 = 0 (linux) | 1 (windows) | 2 (macos) | ...
0x08    u32   compiler           = 0 (gcc) | 1 (clang) | 2 (msvc) | ...
0x0C    u32   calling_convention = 0 (sysv_abi) | 1 (ms_abi) | 2 (aapcs) | ...
0x10    u32   abi_flags
0x14    Hash128 artifact_identity_hash   ← artifact 的 Canonical ABIHash
0x24    u32   package_name_offset
0x28    u32   package_name_length
0x2C    u32   package_version_offset
0x30    u32   package_version_length
```

该字段保存 canonical `ABIHash`：`hash(全部 ABI Identity 字段 + 所有 Type/Layout/Function/Symbol)`，使用 Hash128；package name/version 不参与。

### String Table

```
Offset  Size  Field
0x00    u32   count
0x04    u32   total_bytes
0x08    u8[]  data               ← 连续字符串，以 \0 分隔
```

所有名称通过 `(offset, length)` 引用 String Table 中的子串，避免重复存储。

### Type Table（id 3，required，72 字节）

```
Offset  Size  Field
0x00    16    type_id            ← TypeID（Hash128）
0x10    16    layout_hash        ← CLE v2 LayoutHash（Hash128）
0x20    4     name_offset
0x24    4     name_length
0x28    4     kind               ← TypeKind
0x2C    4     flags              ← template/opaque/polymorphic/non-standard-layout
0x30    4     size
0x34    4     align
0x38    4     field_begin
0x3C    4     field_count
0x40    4     array_count
0x44    4     primitive_abi      ← primitive ABI kind/width/format，0 = 无
```

`layout_hash` 是 Canonical Layout Encoding v2 值。字段范围、size、align 直接保存在 Type record 中；没有独立 Layout Table。数组元素的 TypeID 稀疏保存在 `TypeElements`。

### Type Elements（id 31，optional，20 字节）

```
0x00 u32     type_index          ← Type Table 索引
0x04 Hash128 element_type        ← 元素 TypeID
```

只写出元素身份非零的数组类型。缺少元素身份的数组保持 unsupported，不根据源码拼写猜测。

### Field Table（id 4，required，48 字节）

```
0x00 Hash128 owner_type
0x10 u32     name_offset
0x14 u32     name_length
0x18 Hash128 type_id
0x28 u32     offset              ← 字节偏移（bit offset 在 flags 中）
0x2C u32     flags               ← field_bitfield / field_base / visibility / bit offset+width
```

`owner_type` 为零表示非成员字段。bitfield 的位偏移与位宽打包在 `flags` 高位，仍保持固定大小记录。

### Function Table（id 5，required，72 字节）

```
0x00 Hash128 owner_type          ← 零表示 namespace/free function
0x10 u32     name_offset
0x14 u32     name_length
0x18 Hash128 signature           ← 逻辑 ABI signature
0x28 Hash128 return_type
0x38 u32     parameter_begin
0x3C u32     parameter_count
0x40 u32     calling_convention
0x44 u32     flags               ← variadic / has_this / visibility
```

`signature` 是逻辑身份，与 ABIX `poly::method_signature` 一致。call-shape（`variadic`、`this`、calling convention）与 linker symbol 分开：二者组合为 `function_identity`，分别记录在 `CallAbi` 与 `FunctionSymbols`。

### Function Symbols（id 33，optional，8 字节）

```
0x00 u32 name_offset
0x04 u32 name_length
```

每个 Function Table 条目对应一条，顺序一致。它是投影必须绑定的 linker symbol（例如 `_Z1fi`）；空记录表示“使用函数名”。投影 C++ overload 时，reader 必须拒绝重复的 effective symbol，而不能任选一个。

### Parameter Table（id 6，required，28 字节）

```
0x00 u32     name_offset
0x04 u32     name_length
0x08 Hash128 type_id
0x18 u32     flags
```

function 与 interface method 参数共用此表；各自保存 `parameter_begin` + `parameter_count` 范围。参数位置由数组顺序决定。

### Symbol Table（id 7，required，16 字节）

```
0x00 u32 name_offset
0x04 u32 name_length
0x08 u32 kind               ← 0 type | 1 field | 2 function
0x0C u32 target_index       ← 对应表索引
```

Symbol Table 是 query/projection 索引，不是 linker symbol 表；实际链接名在 `FunctionSymbols`。

### Hash Descriptor（id 8，required，16 字节）

```
0x00 u16 algorithm          ← 0 = AMC Hash128
0x02 u16 algorithm_version  ← 1
0x04 u32 canonical_version  ← 1
0x08 u32 flags
0x0C u32 reserved
```

### Hash Records（id 9，required，32 字节）

```
0x00 u32     kind           ← 0 artifact | 1 type_id | 2 layout | 3 signature
0x04 u32     target_kind    ← 0 module | 1 type | 2 function
0x08 u32     target_index
0x0C u32     flags
0x10 Hash128 value
```

Hash table 是可重建索引；迭代顺序不属于 wire contract，消费者不得从记录顺序推导身份。

### Compatibility（id 10，optional，44 字节）

```
0x00 Hash128 source_type
0x10 Hash128 target_type
0x20 u32     kind          ← identical/layout_compatible/map_compatible/incompatible
0x24 u32     map_index     ← UINT32_MAX = 无
0x28 u32     flags
```

### Maps（id 11，optional，60 字节）与 Map Operations（id 12，optional，40 字节）

```
Map:
0x00 Hash128 source_type
0x10 Hash128 target_type
0x20 u32     source_name_offset
0x24 u32     source_name_length
0x28 u32     target_name_offset
0x2C u32     target_name_length
0x30 u32     operation_begin
0x34 u32     operation_count
0x38 u32     flags

Map operation:
0x00 u8      opcode
0x01 u8      flags
0x02 u16     reserved
0x04 u32     source_field
0x08 u32     target_field
0x0C u32     source_offset
0x10 u32     target_offset
0x14 u32     byte_count
0x18 Hash128 auxiliary
```

### Target（id 13，required，12 字节）

```
0x00 u32 arch
0x04 u32 os
0x08 u32 target_abi
```

### Sources（id 14，optional，32 字节）

```
0x00 Hash128 type_id
0x10 u32     file_offset
0x14 u32     file_length
0x18 u32     line
0x1C u32     column
```

仅用于调试的源码来源，不参与 ABIHash。

### Ownership 与 error contracts（ids 15–17）

```
Owned（52）:
0x00 Hash128 type_id
0x10 Hash128 create
0x20 Hash128 destroy
0x30 u32     flags

Contract（32）:
0x00 u32     target          ← parameter/return
0x04 u32     target_index
0x08 u32     mode
0x0C u32     flags
0x10 Hash128 release

Error（56）:
0x00 u32     function_index
0x04 u32     status_source
0x08 u32     status_parameter
0x0C u32     value_parameter
0x10 s64     success_value
0x18 u32     flags
0x1C u32     reserved
0x20 u64     domain
0x28 u32     condition
0x2C u32     reserved2
0x30 Hash128 error_set
```

这些是 contract 而非 layout fact，不参与 ABIHash。

### Platform（18）、Lowering（19）、Pointees（20）、View/Range adapters（21/22）、Instantiations（23）

```
Platform（8）:       u32 pointer_bits; u32 endianness
Lowering（52）:      Hash128 type_id; Hash128 contract_type; u32 kind; u32 status;
                    u32 reason; u32 pointer_field; u32 length_field
Pointee（36）:       Hash128 pointer; Hash128 pointee; u32 flags
ViewAdapter（64）:   Hash128 source_type; Hash128 target_type;
                    Hash128 data_accessor; Hash128 size_accessor
RangeAdapter（48）:  Hash128 source_type; Hash128 size_accessor; Hash128 at_accessor
Instantiation（32）: Hash128 request; Hash128 type
```

### Interfaces（ids 24–27）

```
Interface（40）:          Hash128 id; u32 name_offset; u32 name_length; u32 version;
                         u32 method_begin; u32 method_count; u32 flags
InterfaceMethod（72）:    Hash128 interface_id; u32 name_offset; u32 name_length;
                         Hash128 signature; Hash128 return_type; u32 parameter_begin;
                         u32 parameter_count; u32 slot; u32 flags
Implementation（44）:     Hash128 interface_id; Hash128 concrete_type;
                         u32 binding_begin; u32 binding_count; u32 flags
MethodBinding（56）:      Hash128 interface_id; Hash128 method_signature;
                         Hash128 native_function; u32 slot; u32 flags
```

Interface method 参数在共享 Parameter Table 中取范围。

### Layout Encoding（id 28，reader 必须理解，4 字节）

```
0x00 u32 version            ← 2（CLE v2），little-endian
```

当前工具链写出的每个 artifact 都包含该 section。reader 拒绝缺失/不支持的版本，并在接受 artifact 前从 type/field 记录复算每个 `LayoutHash`。

### Error Sets（id 29，48 字节）与 Error Codes（id 30，36 字节）

```
ErrorSet（48）:
0x00 Hash128 id
0x10 u32     name_offset
0x14 u32     name_length
0x18 u64     domain
0x20 u32     condition
0x24 u32     flags
0x28 u32     code_begin
0x2C u32     code_count

ErrorCode（36）:
0x00 Hash128 set_id
0x10 u32     name_offset
0x14 u32     name_length
0x18 u32     value
0x1C u32     condition
0x20 u32     flags
```

### Call ABI（id 32，optional，40 字节）

```
0x00 Hash128 function_identity  ← 逻辑 signature + variadic/this/CC
0x10 u32     target             ← 0 SysV x86-64 | 1 Win64 x64
0x14 u32     reserved           ← record version
0x18 Hash128 call_abi
```

`function_identity` 不是 `Function.signature`：逻辑 signature 相同但 call shape 不同的函数拥有不同 identity 和不同 record。record 始终按完整 `function_identity` 索引，不存在需要迁移的旧 signature key。

### Extensions

optional 表使用各自的 section ID；当前 profile 没有保留的 `section_id = 255` extension block。未知 optional section 只有在目录边界合法时才跳过；标记 required 的 section 必须被理解，否则 artifact 被拒绝。

## Type / Layout / Function / Symbol 分离

这是 `.abix` 设计的原则：

| 概念         | 回答的问题               | 举例                                      |
| ------------ | ------------------------ | ----------------------------------------- |
| **Type**     | 这是什么类型？           | `Foo`                                     |
| **Layout**   | 它在 ABI 上长什么样？    | `size=32, align=8, field[a@0, b@8, c@24]` |
| **Function** | 逻辑函数签名是什么？     | `Foo* foo_create(i32, u64)`               |
| **Symbol**   | 对应哪个 linker symbol？ | `_Z11foo_createim`                        |

**Type ≠ Layout**：同一 Type 在不同平台可有不同 Layout。

**Function ≠ Symbol**：同一 Function 在不同编译器可有不同 mangled Symbol。

这样避免把 C++/Rust/编译器具体实现混入 `.abix` 核心模型。

## Hash 体系

### Hash 宽度与兼容层

```cpp
struct Hash128 {
    uint64_t lo;
    uint64_t hi;
};
```

`.abix` 的 canonical 元数据使用 Hash128；现有 ABIX DLL 表和 MICS 运行时接口继续使用 64 位哈希，以保持既有二进制兼容性：

| 哈希类型        | 宽度    | 说明                                                   |
| --------------- | ------- | ------------------------------------------------------ |
| `TypeId`        | Hash128 | `.abix` 中的规范类型标识                               |
| `LayoutHash`    | Hash128 | 完整布局描述                                           |
| `SignatureHash` | Hash128 | `.abix` 中的规范函数签名；现有 DLL 函数表仍使用 Hash64 |
| `ABIHash`       | Hash128 | 整个 ABI artifact                                      |

现有运行时接口中的 `type_hash` / `sig_t` 保持 `uint64_t`。第一版 `.abix` 使用 Hash128 表示 TypeId、LayoutHash、SignatureHash 和 ABIHash；算法可替换为 XXH3 / BLAKE3 / SHA-256 truncated，**不改变 `.abix` 模型**。Hash 算法由 Header 中的 `hash_algorithm` 字段标识。

实现必须使用算法的规范定义。当前 C++ 参考代码中的双 lane FNV 值仅用于测试和过渡，并使用独立的 algorithm ID；它不能被标记为标准 FNV1A-128。

哈希只用于快速身份定位，不是内容正确性的证明。加载器发现相同 ID 时，应继续验证 canonical name、layout 或 signature，避免碰撞导致静默错误。

### HashDescriptor 与 Hash Domain

当前 profile 使用固定的 HashDescriptor section（ID `8`，16 字节）：

```text
u16 algorithm              = 0 (AMC Hash128)
u16 algorithm_version      = 1
u32 canonical_version      = 1
u32 flags
u32 reserved
```

Hash Records section（ID `9`）使用 32 字节记录：

```text
u32 hash_kind               = 0 artifact | 1 type_id | 2 layout | 3 signature
u32 target_kind             = 0 module | 1 type | 2 function
u32 target_index
u32 flags
u64 hash_lo
u64 hash_hi
```

Identity 中的 artifact hash 是 `ABIHash`。它来自独立的 canonical encoding，不包含 section offset、directory offset、padding 或 String Table 的物理排列。canonical version 和 hash algorithm 变化都会使 ABIHash 变化；package name/version 不参与 ABIHash。

每个 canonical hash value 都必须携带以下描述信息：

```cpp
struct HashDescriptor {
    Algorithm algorithm;
    uint16_t algorithm_version;
    uint16_t digest_bits;
    HashDomain domain;
};
```

`TypeId`、`LayoutHash`、`SignatureHash` 和 `ABIHash` 使用不同的 domain，即使输入字节相同也不能互相当作同一个 hash。算法、版本、位宽和 domain 共同决定 hash 的语义。

一个 `.abix` 可以携带多个 hash representation，例如 legacy FNV1A-64 和 modern BLAKE3-128。Runtime 选择自己支持的 representation；canonical value 一旦写入 artifact 就不能在运行时改变。

Runtime 可以从完整 Hash128 生成 64 位 `RuntimeKey` 用于 HashIndex，但 `RuntimeKey` 仅用于定位候选项，最终必须比较完整 digest 和 descriptor。

用户自定义算法使用保留的 algorithm ID，并且只有 Runtime 显式注册并支持该算法时才能验证。未知算法的 artifact 应报告 unsupported，而不能静默降级为另一种算法。

### TypeId（类型标识）

```cpp
TypeId = hash(canonical type identity)
```

回答：**是不是同一个类型？**

### LayoutHash（布局哈希）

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

回答：**内存布局是否兼容？**

### SignatureHash（签名哈希）

```cpp
SignatureHash = hash(
    return TypeId,
    parameter TypeId[],
    calling_convention,
    qualifiers
)
```

回答：**函数调用是否兼容？**

### ABIHash（整体哈希）

```cpp
ABIHash = hash(
    ABI Identity,
    all TypeId[],
    all LayoutHash[],
    all SignatureHash[],
    all Symbol[]
)
```

回答：**整个 ABI 是否相同？**

### TypeHash ≠ LayoutHash

```cpp
struct A { int a; double b; };   // TypeHash_A, LayoutHash_A
struct B { double b; int a; };   // TypeHash_B, LayoutHash_B

// TypeHash_A ≠ TypeHash_B  （不同类型）
// LayoutHash_A ≠ LayoutHash_B  （不同布局）
// 但 sizeof(A) == sizeof(B) 且 alignof(A) == alignof(B)  （仅靠 size/align 不够！）
```

区分 TypeHash 和 LayoutHash 是 ABIX 兼容性系统的基础。

## 三种消费方式

### Mode A：Runtime（动态）

```mermaid
graph TD
    A[".abix"] --> B["mmap"]
    B --> C["ABIX Runtime"]
    C --> D["Registry"]
    D --> E["动态查询"]
```

适用场景：动态库、插件、动态 ABI、未知类型、运行时兼容检查。

支持两种加载模式：

| 模式                       | 说明                            |
| -------------------------- | ------------------------------- |
| **Lazy mmap View**         | 延迟加载，按需 page fault       |
| **Eager Runtime Registry** | 一次性加载到 Registry，全量可用 |

### Mode B：Static（编译期）

```mermaid
graph TD
    A[".abix"] --> B["AMC"]
    B --> C["foo.abix.hpp"]
    C --> D["constexpr"]
    D --> E["Compiler"]
    E --> F["inline"]
```

生成结果示例：

```cpp
constexpr auto Foo_TypeId    = TypeId{0x...};
constexpr auto Foo_Layout    = TypeLayout{.size=32, .align=8, ...};
constexpr auto Foo_FieldA    = 0;   // offsetof(Foo, a)
constexpr auto Foo_FieldB    = 8;   // offsetof(Foo, b)

// MapPrivate 可被编译器完全优化掉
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

最终：`ABI metadata → compile-time → direct offset/load/store`。

### Mode C：Hybrid（混合，推荐）

```mermaid
graph TD
    A[".abix"] --> B{"Known ABI?"}
    B -->|Yes| C["Compile-time<br/>MapPrivate"]
    B -->|No| D["Runtime<br/>Registry"]
    C --> E["zero/low overhead"]
    D --> F["dynamic compatibility"]
```

Static when possible, dynamic when necessary.

## 与 .abic 的关系

```mermaid
graph TD
    A[".abic<br/>Intent/Policy"] -->|"AMC"| B[".abix<br/>ABI Artifact<br/>+ ABI IR"]
```

| 属性            | `.abic`        | `.abix`                  |
| --------------- | -------------- | ------------------------ |
| 定位            | 配置/意图      | 事实/产物                |
| 格式            | TOML（人可读） | Binary（机器可读）       |
| 消费者          | AMC（构建时）  | Runtime / AMC / Compiler |
| 运行时依赖      | 无             | 有（Runtime 模式）       |
| Source of Truth | 否             | **是**                   |

## 投影体系

`.abix` 是 Source of Truth，所有目标代码都是它的投影：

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
    F --> F1["foo.abix.txt → 人类可读"]
```

`.abix.hpp` 不是新的"ABI 源文件"，而是 `.abix` 的编译期投影。

## 与传统方案的区别

| 方案                 | 本质           | ABIX 的区别                             |
| -------------------- | -------------- | --------------------------------------- |
| Reflection           | 运行时类型内省 | ABIX 包含兼容性/映射 IR，不仅是类型信息 |
| Serialization        | 数据编解码     | ABIX 关注 ABI 布局兼容，不关注数据格式  |
| RPC                  | 远程过程调用   | ABIX 关注本地跨 DLL 边界，不涉及网络    |
| IDL                  | 接口描述语言   | ABIX 从实际编译产物提取，非手写接口     |
| Protobuf/FlatBuffers | 数据 schema    | ABIX 描述内存布局 ABI，非序列化 schema  |

ABIX 是一个位于源码/编译器与 ABI Runtime 之间的 ABI 中间层。

## 核心理念

| 关键词           | 说明                                                              |
| ---------------- | ----------------------------------------------------------------- |
| **Canonical**    | 不同编译器/语言/平台的 ABI 信息首先被归一化                       |
| **Declarative**  | `.abix` 描述"是什么"，而非"怎么写 C++ 代码"                       |
| **Dynamic**      | Runtime 可动态加载，不要求双方 ABI 在编译时完全固定               |
| **Static**       | 已知 ABI 可被 AMC 降级为 constexpr / MapPrivate / inline          |
| **Self-hosting** | ABIX 自己也使用 ABIX：`abix.abix` → ABIX Runtime → 读取自己的 ABI |

## 完整文件关系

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
