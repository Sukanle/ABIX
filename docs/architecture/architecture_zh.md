# 架构

<p align="center">
  <a href="architecture.md">English</a> · 中文
</p>

<details>

<summary>目录</summary>

- [层次结构](#layers)
- [ABI 真实性的唯一来源](#one-source-of-abi-truth)
- [身份标识](#identity)
- [元数据模式](#metadata-modes)
- [执行模型](#execution-model)
- [存储库布局](#repository-layout)

</details>

> 官方的设计图与约束条件均保存在 [`../../ARCHITECTURE.md`](../../.agents/ARCHITECTURE.md) 中。

ABIX 将 ABI 转换为结构明确、可供机器读取的对象，并在整个工具链及运行时中维护 ABI 真实性的唯一来源。

## 层级结构

```mermaid
graph TD
    LE["Language Ecosystem<br/>C / C++ / Rust / Zig / ..."] --> AMC
    AMC["AMC<br/>ABI Toolchain / Driver"] --> IR
    IR["ABIX IR<br/>ABI Semantic Representation"] --> ART[".abix<br/>ABI Artifact"]
    IR --> RT["ABIX Runtime<br/>Native Binding"]
    ART --> CI["CI / Package / Tools"]
    RT --> NB["Native Binary"]
```

- **ABIX IR** — 一种与具体语言无关的 ABI 模型，包含类型、字段、函数、参数、符号、哈希值以及兼容性与映射记录。
- **`.abix`** — 序列化后的标准格式化结果。详见 [`abix.md`](../abix/abix.md)。
- **AMC** — 从语言的抽象语法树中提取 ABI，对模块进行投影或比较，并生成原生代码。详见 [`amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md) 以及 [AMC 代码仓库](https://github.com/Sukanle/AMC)。
- **ABIX 运行时** — 负责处理 ABI 相关功能，包括注册表管理、绑定处理、调度以及适配操作。详见 [`runtime.md`](runtime.md)。

## 运行时交互

下图展示了典型的 inspect/diff 操作是如何在系统各层之间流转的：

```mermaid
sequenceDiagram
    participant User
    participant AMC
    participant ABIX
    participant Binary
    participant Runtime

    User->>AMC: inspect / diff / generate
    AMC->>ABIX: parse / query metadata
    ABIX->>Binary: inspect ABI data
    Binary-->>ABIX: ABI metadata
    ABIX-->>AMC: structured ABI information
    AMC-->>User: result
```

该图仅说明了“哪些组件之间会进行通信”；具体实现细节则记载在对应各层的专用文档中。

## 统一的 ABI 标准来源

> 运行时虽然可以使用 ABI 模型的**投影版本**，但绝不得自行重新定义 ABI 的语义。

所有消费者都基于同一模型运行。在当前工作区中，ABIX 由一组 C++23 模块包以及五个稳定的 C ABI 库组成。各组件的职责被明确划分：无状态的 C++ 层会根据不同消费者进行独立编译，不会存在进程级 singleton。AMC 仓库负责管理自身的目标文件库，并在其所有工具之间仅共享一个解析器：

| Artifact / package                             | 负责方 | 职责                                                                       |
| ---------------------------------------------- | ------ | -------------------------------------------------------------------------- |
| `libstate.so` / `abix.state`                   | ABIX   | allocator table 以及一个 RCU 域（`abix_allocator_*`, `abix_runtime_*`）    |
| `libruntime-capi.so` / `abix.runtime-capi`     | ABIX   | hash-index 的构建与查询功能，以及 slot pool 管理                           |
| `libinterface-capi.so` / `abix.interface-capi` | ABIX   | interface catalog 管理、lease 机制以及 discovery 功能                      |
| `libbinary-capi.so` / `abix.binary-capi`       | ABIX   | ELF / Mach-O / PE 格式解析器                                               |
| `libloader-capi.so` / `abix.loader-capi`       | ABIX   | OS 加载器、loader 后端、resolver 与完整性提供者                            |
| `abix.rcu`                                     | ABIX   | 无状态的 `DomainProxy` / `DomainGuard` C++ handle 处理                     |
| `abix.proxy`                                   | ABIX   | 无状态的 `View` / `Ref` / `Proxy` / `find_expected` 层                     |
| `libabix-format`                               | AMC    | `.abix` v4 的读写操作、hashing、canonical form 转换，以及 ELF 文件读取功能 |
| `libabix-abi`                                  | AMC    | `TypeID`/`LayoutHash` 比较功能，以及兼容性差异分析                         |
| `libabix-metadata`                             | AMC    | Metadata Region 的序列化/解析/materialize 处理，以及上下文与查询功能       |
| `libabix-tools`                                | AMC    | Lua contract 生成，以及 symbol store 功能                                  |

`amc-core` 是针对可执行文件所集成的 AMC 库的聚合体。

## 身份标识

ABIX 区分了四种经常被混淆的身份标识：

| ID             | 含义               | 用途                     |
| -------------- | ------------------ | ------------------------ |
| **TypeID**     | 语义类型身份标识   | 判断“这是不是同一类型？” |
| **LayoutHash** | 物理布局身份标识   | 判断“内存布局是否兼容？” |
| **BuildID**    | 二进制构建身份标识 | 定位对应的构建产物       |
| **MetadataID** | 元数据内容身份标识 | 实现去重与完整性校验     |

查询链路：`Binary → BuildID → .abix → MetadataID → TypeID → LayoutHash`。详见 [`compatibility.md`](compatibility.md)。

## 元数据模式

ABIX 元数据共有三种读取模式，从信息最丰富到最紧凑依次为：

```mermaid
graph TD
    A[".abix (full artifact)"] -->|projection| B["Metadata Region (embedded, pointer-free, mmap-able)"]
    B -->|materialization| C["Runtime Descriptor (pointer-rich, hot path)"]
```

- **Region** 基于偏移量定义，无需重新定位；它可以作为独立文件传输，嵌入到 ELF 模块中的特定段中，也可由离线解析器通过 mmap 方式读取。
- **Runtime Descriptor** 是在初始化时对 Region 的一次性固化表示；此后，高频调用的路径几乎等同于静态 ABI。

详见 [`metadata_modes.md`](../abix/metadata_modes.md)。

## 执行模型

ABIX **并非**虚拟机、RPC 框架或通用对象运行时。对于兼容的本地函数，ABIX 会先建立对应关系，随后通过本地 ABI 进行执行：

```mermaid
graph LR
    A[discover] --> B[verify] --> C[identify] --> D[bind] --> E[adapt] --> F["native call"]
```

## 代码库结构

```text
ABIX (mcpp workspace)
├── packages/     C++23 module packages (cabi, macros, utils-core, utils, state, rcu, runtime,
│                 runtime-capi, interface, interface-capi, binary, binary-capi, loader,
│                 loader-capi, plugin, proxy, dll, ...)
├── docs/         specification, guides, API and architecture
├── scripts/      ABI surface checks and utilities
├── memory/       migration notes
└── MICS/         reflection submodule
```
