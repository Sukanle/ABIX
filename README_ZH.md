<p align="center">
  <img src="assets/abix-wordmark.svg" alt="ABIX" width="320">
</p>

<p align="center">
  <strong>将原生 ABI 视为一等且可验证的对象。</strong><br>
  <sub>用于描述、识别、验证及演进原生二进制接口的 ABI 语义层。</sub>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue.svg" alt="License: Apache-2.0"></a>
  <a href="https://github.com/Sukanle/ABIX/actions/workflows/ci.yml"><img src="https://github.com/Sukanle/ABIX/actions/workflows/ci.yml/badge.svg?branch=devel" alt="CI"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-23-00599C.svg" alt="C++23 modules">
  <img src="https://img.shields.io/badge/build-mcpp-4C8C4A.svg" alt="Built with mcpp">
  <img src="https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-4C8C4A.svg" alt="Platforms: Linux | macOS | Windows">
  <img src="https://img.shields.io/badge/status-0.7.1-orange.svg" alt="Status: 0.7.1 (unstable)">
</p>

<p align="center">
  <a href="README_ZH.md">中文</a> · English
</p>

<details>
<summary>目录</summary>

- [为何选择 ABIX？](#为何选择-abix)
- [一个小示例](#简单示例)
- [原生实现，非虚拟机](#原生实现非虚拟机)
- [ABIX 模型](#abix-模型)
- [ABIX 接口](#abix-接口)
- [ABIX 中间表示](#abix-ir)
- [AMC](#amc)
- [自托管](#自主托管)
- [架构](#架构)
- [ABIX 不是什么](#abix-不是什么)
- [竞争格局](#市场竞争格局)
- [生态系统](#生态系统)
- [项目结构](#项目结构)
- [入门指南](#入门指南)
- [文档](#文档指南)
- [当前状态](#当前状态)
- [路线图](#发展路线图)
- [贡献方式](#贡献指南)
- [社区](#社区)
- [许可证](#许可证)

</details>

---

ABIX 是一个**ABI 语义层**，用于描述、识别、验证及演进原生二进制接口。它使 ABI 信息变得明确且可被机器读取，且不受特定编译器或语言实现的限制。

```mermaid
graph TD
    A[Native Ecosystem<br>C / C++ / Rust / Zig / ...] --> B[AMC<br>ABI Toolchain]
    B --> C[ABIX IR]
    C --> D[.abix]
    C --> E[Tooling]
    C --> F[Runtime]
    D --> G[ABI verification<br>ABI diff / analysis<br>Code generation]
    F --> H[Native binding<br>Native execution<br>ABI adaptation]
```

目前，ABIX 以**C++ 作为其首要宿主语言**实现；Rust 提供程序与 Zig 后端则由 AMC 工具链提供，而 ABI 模型本身也被设计为与具体语言无关。

## 为何选择 ABIX？

在原生软件中，ABI 通常是编译器、目标平台、调用约定、数据布局、CRT、链接器、二进制格式以及语言实现共同作用的结果。虽然它确实存在，但很难将其视为独立的对象来进行检查、比较、验证以及复用。

ABIX 则将其明确化：

```mermaid
graph TD
    subgraph Traditional
        A1[Source] --> A2[Compiler] --> A3[Binary] --> A4[ABI exists implicitly]
    end
    subgraph ABIX
        B1[Source / Binary] --> B2[AMC] --> B3[ABIX IR] --> B4[.abix] --> B5[ABI is an explicit object]
    end
```

一旦 ABI 成为一种对象，便可以在整个工具链中加以使用：

```mermaid
graph TD
    A[ABIX] --> B[Build]
    A --> C[CI]
    A --> D[Runtime]
    B --> E[Package Manager]
    C --> F[ABI Diff Verification]
    D --> G[Native Binding / Adaptation]
    E --> H[Developer Tools]
    F --> H
    G --> H
```

---

## 简单示例

假设某个库公开了如下内容：

```cpp
struct Foo {
    int id;
    double value;
};

int add(int a, int b);
```

原生 ABI 的内容比源代码中的声明更为丰富：

```mermaid
graph TD
    Foo --> F1[size]
    Foo --> F2[alignment]
    Foo --> F3[field offsets]
    Foo --> F4[field types]
    Foo --> F5[layout identity]
    add --> A1[symbol]
    add --> A2[return type]
    add --> A3[parameter types]
    add --> A4[calling convention]
    add --> A5[ABI identity]
```

ABIX 会将这些信息记录在机器可读的模型中，因此 ABI 的变更会直接显现出来，而不会在加载二进制文件后导致程序崩溃（示例输出如下）：

```text
$ amc diff foo-v1.abix foo-v2.abix

ABI BREAK

Foo
 └── field: value
      offset: 8 → 16

LayoutHash
  old: 7e...
  new: 91...

Result: incompatible
```

如需查看一个可运行、支持 C++ → ABIX → Rust/Zig 语言互转的项目，可参阅 [`example/cross_language/`](example/cross_language/)。该项目会构建一个原生库，让 C++、Rust 和 Zig 编写的程序都能使用同一个 `.abix` 构建产物运行。

## 原生实现，非虚拟机

ABIX 并非虚拟机、RPC 框架，也不是通用的对象运行时。对于兼容的原生函数，其预定的执行路径如下：

```mermaid
graph TD
    A[Application] -->|native call| B[Native Binary]
```

ABIX 可以参与**发现 / 验证 / 识别 / 绑定 / 适配**流程，但不会持续地对兼容的调用进行解释或分发。

> **动态建立 ABI 关系，随后通过原生 ABI 进行执行。**

---

## ABIX 模型

ABIX 以少量核心概念为核心：

```mermaid
graph TD
    A[ABIX] --> B[ABI Semantic Model]
    B --> C[Type]
    B --> D[Function]
    B --> E[Module]
    C --> F[Layout]
    D --> G[Parameters]
    E --> H[Target / ABI]
    F --> I[Type Identity]
    F --> J[Layout Identity]
```

该模型用于描述现有的原生二进制 contract。它并不会用一种全新的通用运行时类型系统来取代 C++、Rust 或 C 语言。

类型标识是一个 128 位的 `TypeID`；布局标识则是另一个独立的 `LayoutHash`；模块级 artifact 标识即为 `ABIHash`。接口标识也是独立的 `InterfaceId`，相关内容将在下一节中介绍。更多信息请参阅 [ABI 标识与兼容性](docs/architecture/compatibility.md)。

## ABIX 接口

ABIX 还提供了一层**接口契约层**，用于在共享库与不同编程语言之间实现无侵入式的多态性。提供方类型本身绝不会被修改：由生成器生成的适配器会将对象句柄作为首个参数接收，而消费者则会在绑定时一次性确定稳定的接口槽位。

- **接口标识**是对接口名称、版本以及有序方法签名计算得出的内容哈希值。它与 `TypeID` / `LayoutHash` / `ABIHash` 是相互独立的，且绝不会为这些机制提供输入数据。
- **方法标识**即为 `(interface_id, slot)`；`bind()` 会验证记录下来的方法签名，若不匹配则直接返回 `signature_mismatch`，而不会尝试调用不兼容的适配器。
- **静态与动态发现机制**：包括进程内的 `InterfaceRegistry`、带有插件 lease 信息的模块 manifest，以及用于实现跨模块所有权的 Owner ABI。
- **代理机制**：`UniqueInterfaceProxy<Traits>` 会将一个契约转换为 `shape.area()` 形式；经过一次 `bind()` 处理后，该调用便转化为原生的间接调用。

```cpp
using namespace skl::abix::poly;
constexpr auto i32 = skl::abix::model::canonical_type_id("prim:i32");

struct ShapeTraits {
    static constexpr skl::mics::util::array signatures = {method_signature("area", i32, nullptr, 0)};
    static constexpr InterfaceId id = interface_id("Shape", 1, signatures);
    static constexpr uint32_t version = 1;
    struct alignas(8) Slots {
        uint32_t area;
    };
    alignas(8) static constexpr Slots slots = skl::mics::util::make_iota<Slots, signatures.size(), 0>();
};

class Shape : public UniqueInterfaceProxy<ShapeTraits> {
    using Base = UniqueInterfaceProxy<ShapeTraits>;

public:
    using Base::Base;
    int area() const noexcept { return this->template call<int (*)(const void *)>(ShapeTraits::slots.area); }
};

Shape shape(registry, &square, square_id);   // i32 / registry / square / square_id come from the provider
int area = shape.area();                     // plain native indirect call
```

如需了解关于契约、代理、发现机制、lease 以及 Owner ABI 的相关 API，可参阅 [`docs/abix/interface.md`](docs/abix/interface.md)。

---

## ABIX IR

ABIX 中间表示形式是语言工具链与运行时所共用的统一表示方式：

```mermaid
graph TD
    A[Language AST] --> B[Language Adapter]
    B --> C[ABIX IR]
    C --> D[.abix]
    C --> E[Code generation]
    C --> F[ABI analysis]
    C --> G[Runtime binding]
```

该中间表示侧重于 ABI 语义，而非源代码层面的细节。其序列化后的结果即为 `.abix` 格式的文件：

- [`docs/abix/abix.md`](docs/abix/abix.md) — 标准的 `.abix` 格式文件
- [`docs/abic/abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md) — AMC 仓库中的 `.abic.toml` 构建配置文件
- [`docs/abix/metadata_modes.md`](docs/abix/metadata_modes.md) — 三种元数据模式
- [`docs/abix/interface.md`](docs/abix/interface.md) — ABIX 接口层（非侵入式多态机制）
- [`docs/abix/std.md`](docs/abix/std.md) — ABIX-STD 跨语言 ABI 原语
- [`docs/abix/wasm-profile.md`](docs/abix/wasm-profile.md) — WASM 投影 profile；属于受限型 profile，而非针对 32 位目标的 profile

---

## AMC

**AMC — ABI Meta Compiler** 是该工具链的入口。

```mermaid
graph TD
    A[AMC] --> B[Parse]
    A --> C[Generate]
    A --> D[Analyze]
    B --> E[ABIX IR]
    C --> E
    D --> E
```

典型工作流程如下：

```bash
# Build ABI metadata from sources
amc build -c package.abic.toml -B build

# Inspect / query
amc inspect build/build/package.abix
amc query  build/build/package.abix --type Foo --layout
amc context build/build/package.abix --format llm

# Compare, verify and generate
amc diff  v1.abix v2.abix
amc verify -c package.abic.toml -B build
amc generate build/build/package.abix -l rust -o gen/
```

AMC 是一个可扩展的工具链，而非针对特定语言的编译器：前端工具会从语言的抽象语法树中提取 ABI，而 ABIX IR 则作为通用的表示形式。`amc-cpp` 前端/后端组件与 Clang/LLVM 相关联；`amc-rust` 提供了基于 Rust 的实现（包含前端与后端）；而 `amc-zig` 仅作为后端实现存在。此外，可选的 LLDB 插件 `amc-dump` 以及 `amc-mcp` 能够向调试器与 AI 智能体输出相同的输出结果。更多详情请参阅 AMC 仓库中的 [`docs/amc/amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md)。

## 自主托管

ABIX 0.1.0 能够对其自身的公共 ABI 进行自主托管：它使用自身的模型来描述该公共 ABI，并以此为基础构建与验证后续版本。

```mermaid
graph TD
    A[ABIX 0.1.0] --> B[Describe itself]
    B --> C[Verify / Bind]
    C --> D[Build next ABI]
    D --> E[ABIX 0.1.x]
    E -->|describes itself| E
```

这样一来，**稳定的引导 ABI** 便与**内部实现**（运行时内部机制、数据结构、同步机制及缓存等）分离开来，从而使实现部分能够不断演进，同时保持其外部契约的明确性。详情请参阅 [`docs/getting-started/self-hosting.md`](docs/getting-started/self-hosting.md)。

## 架构

```mermaid
graph TD
    A[Language Ecosystem<br>C / C++ / Rust / Zig / ...] --> B[AMC<br>ABI Toolchain / Driver]
    B --> C[ABIX IR<br>ABI Semantic Representation]
    C --> D[.abix<br>ABI Artifact]
    C --> E[ABIX Runtime<br>Native Binding]
    D --> F[CI]
    D --> G[Package Manager]
    D --> H[Tools]
    E --> I[Native Binary]
```

核心架构原则如下：

> **必须存在唯一的 ABI 真实来源。** 运行时虽可使用 ABI 模型的投影版本，但绝不可自行重新定义 ABI 的语义。

当前工作区维护一个进程级状态所有者以及五个稳定的 C ABI 库：

| C ABI 组件             | 所属包                | 管理对象                                                |
| ---------------------- | --------------------- | ------------------------------------------------------- |
| `libstate.so`          | `abix.state`          | 分配器及 RCU 域（`abix_allocator_*`, `abix_runtime_*`） |
| `libruntime-capi.so`   | `abix.runtime-capi`   | hash-index 的构建/查询功能以及 slot pool                |
| `libinterface-capi.so` | `abix.interface-capi` | interface catalog、lease 管理及 discovery               |
| `libbinary-capi.so`    | `abix.binary-capi`    | ELF / Mach-O / PE 解析器                                |
| `libloader-capi.so`    | `abix.loader-capi`    | OS 模块加载器、后端、resolver 与完整性提供者            |

C++ 层由多个按领域划分的模块组成，并非另一种 ABI：`abix.rcu` 是一个无状态的 `DomainProxy` handle，`abix.proxy` 负责管理纯粹的 View/Ref/Proxy 机制及 `find_expected` 层，而 `abix.utils-core` / `abix.utils` 则把无状态基础原语与 allocator 相关的 mem/owned text 分开。类型、模板以及 `constexpr` 标识符均保留在各个模块中；仅有 C ABI 库会跨越稳定的二进制边界。AMC 工具链负责管理 `libabix-format` / `libabix-abi` / `libabix-metadata` / `libabix-tools` 这些组件库，因此所有 AMC 用户都会共享同一个 `.abix` / Metadata Region 解析器。

## ABIX 不是什么

| 系统类型         | ABIX 的边界定义                              |
| ---------------- | -------------------------------------------- |
| 虚拟机 / 解释器  | 兼容的调用仍以原生方式执行                   |
| RPC 框架         | 无需任何网络传输机制                         |
| 通用对象模型     | 不会定义新的对象体系                         |
| 调试信息格式     | ABI 语义与源代码及调试信息相互独立           |
| C ABI 封装层     | 不会将所有接口都简化为 `void*`               |
| 编译器替代品     | AMC 是在现有的语言及编译器生态体系之上构建的 |
| 仅支持反射的系统 | ABI 的身份识别与兼容性被视为核心要素         |

ABIX 是在现有的编译器、链接器、调试器、构建系统以及语言生态体系旁协同工作，而非取代它们。

## 市场竞争格局

ABIX 并没有完全对等的直接竞争对手。它所解决的问题分散在多个领域，包括 ABI 分析（libabigail）、包管理（Conan、vcpkg）、FFI（bindgen）、组件模型（COM、Wasm Component Model）、RPC/IDL（gRPC/Protobuf）以及构建系统（CMake/Bazel）。ABIX 将这些原有的二进制生命周期功能统一到了同一个 ABI/IR 框架之下。

| 其他工具的解决方案   | ABIX 的新增功能                 |
| -------------------- | ------------------------------- |
| ABI 分析/差异对比    | ABI IR、contract 机制及验证功能 |
| 包管理/构建系统      | 将 ABI 元数据视为一级对象       |
| 以源代码为导向的 FFI | 以二进制文件为导向的绑定机制    |
| 线路级 contract      | 原生二进制边界的语义定义        |

如需详细分析，请参阅 [docs/development/competitors.md](docs/development/competitors.md)。

## 生态系统

ABIX 被设计为一个用于实现原生二进制代码互操作的开放基础框架。

AMC 为 ABIX 提供相关工具，而更高层次的应用程序则可在以下领域独立开发：

- ABI 管理与持续集成
- 跨语言互操作性
- 原生插件系统
- 包与二进制文件管理
- IDE 与 LSP 集成
- AI 辅助开发
- 机器人技术及运行时系统

该项目的目标是同时支持由社区推动的应用以及商业化应用，同时确保核心 ABI 技术具备广泛的复用性与互操作性。

详情请参阅 [docs/ecosystem/ecosystem.md](docs/ecosystem/ecosystem.md)。关于项目的可持续性发展，可参阅 [docs/ecosystem/sustainability.md](docs/ecosystem/sustainability.md)。

## 项目结构

```text
ABIX (mcpp workspace)
├── packages/              C++23 module packages
│   ├── cabi/              C23 C ABI headers
│   ├── macros/            macro-only header
│   ├── config/            compile-time constants
│   ├── utils-core/        atomics, hash, log, sync (stateless)
│   ├── utils/             allocator-aware mem / owned text; re-exports utils-core
│   ├── state/             allocator + RCU domain; C ABI state owner
│   ├── rcu/               stateless DomainProxy / DomainGuard handle
│   ├── error/             Status / ErrorCode
│   ├── std/               freestanding data types
│   ├── model/             ABI model and canonical encodings
│   ├── metadata/          metadata descriptors and registries
│   ├── loader/            OS module loader
│   ├── loader-capi/       loader, backend, resolver and integrity C ABI
│   ├── plugin/            plugin manifest, dependency graph and transactional reload
│   ├── lifetime/          lifetime policies
│   ├── runtime/           runtime types and C++ wrappers
│   ├── runtime-capi/      hash-index / lookup / slot-pool C ABI
│   ├── proxy/             View / Ref / Proxy / DomainProxy / find_expected
│   ├── interface/         interface lifecycle C++ modules
│   ├── interface-capi/    interface lifecycle C ABI
│   ├── dll/               dynamic library lifecycle
│   ├── binary/            binary image model
│   ├── binary-capi/       binary parser C ABI
│   ├── bridge/            MICS reflection bridge
│   ├── abix/              umbrella module
│   ├── plugins/           19 shared plugin fixtures
│   ├── test-support/      shared test helpers
│   └── test-anchor/       builds plugin fixtures for tests
├── docs/                  specification, guides, API, architecture
├── memory/                migration notes
└── scripts/               ABI surface checks and utilities
```

---

## 入门指南

### 需求条件

- C++23 模块功能
- [mcpp](https://github.com/mcpp-community/mcpp)
- 一个受支持的 native toolchain（Linux/macOS 上的 GCC 或 Clang，Windows 上的 MSVC 或 clang-cl）
- 用于插件固定代码及生成源文件的 Python 3

独立的 [AMC 项目](https://github.com/Sukanle/AMC) 还需要 LLVM/Clang、fmt、toml++、Python，如需跨语言提供程序，还可选择使用 Rust/Zig。

### 构建

```bash
git clone <repository>
cd ABIX
mcpp build
mcpp test
```

单个包形式：

```bash
mcpp build -p abix.runtime
mcpp test -p abix.dll
```

### MICS 依赖

MICS 不再作为子模块内置。默认情况下 mcpp 从包索引解析 `skl.mics` 包（根 `[workspace.dependencies]` 中为 `skl.mics = "0.1.2"`）。本地 MICS 源码不会被自动使用；如需基于本地 MICS 开发，必须在根 `mcpp.toml` 的 `[workspace.dependencies]` 中显式覆盖：

```toml
[workspace.dependencies]
skl.mics = { path = "../MICS/packages/mics", override = true }
```

### AMC

AMC 是一个独立的代码仓库：<https://github.com/Sukanle/AMC>。它依赖已安装的 ABIX 运行时包（或自动将其下载到自身的 `dependencies/` 目录中）。ABIX 的根目录既不包含 AMC 的代码，也不负责其构建。

### 运行时构建契约：无异常，无 RTTI

ABIX 运行时被设计为**显式控制流层**：

- ABIX 自身的运行时测试及 DLL 插件默认使用 `-fno-exceptions -fno-rtti` 进行编译（`ABIX_RUNTIME_NO_EXCEPTIONS=ON`、`ABIX_RUNTIME_NO_RTTI=ON`；MSVC 使用 `/EHs-c- /GR-`）。
- ABIX 的头文件不使用 `throw` / `catch`、`dynamic_cast` 或 `typeid`。错误会通过 `CallError` 和状态值返回，日志记录仅为可选的诊断手段。
- 因此，ABIX 运行时的目标文件不包含 C++ 异常处理机制或 RTTI 元数据：控制流是显式的，运行时路径上不存在异常/RTTI 相关机制。测试可执行文件仍会链接 Catch2，后者可能包含自身的 RTTI/异常元数据；这只是测试框架的额外开销，而非 ABIX 运行时代码的一部分。
- **AMC 则有所不同**。AMC 基于 LLVM/Clang/fmt/toml++ 工具链，且默认启用 C++ 异常和 RTTI；其 `try/catch` 错误处理机制及 LLVM 集成并不属于“无异常”运行时契约的范畴。
- 只有 `abix.state` 以及各领域专用的 `*-capi` 库才是进程级状态的所有者；C++ 模块不会强制要求消费者使用特定的编译标志。ABIX 自身的构建目标需遵循“无异常/无 RTTI”契约，而宿主应用程序则可自行选择策略。
- 公开的运行时头文件使用 `SKL/ABIX/Util/Atomic.h` 而非 `std::atomic`，可选的 `BinaryImage` 头文件则使用 MICS 容器以及自定义的 `Text` 类型，而非 `std::string` / `std::vector`。普通的 `new` / `delete` 仅会在可选的、仅支持静态链接的 `abix-new-bridge` 目标中被重定向；其强制部署要求详见 [`docs/abix/new-bridge.md`](docs/abix/new-bridge.md)。

这就是 ABIX 的**“无额外开销/显式控制流契约”**：运行时错误表现为普通的返回值，而非隐藏的异常处理路径。

仅在调试或集成需要这些功能的工具链时才设置 `ABIX_RUNTIME_NO_EXCEPTIONS=OFF` 或 `ABIX_RUNTIME_NO_RTTI=OFF`；刻意这样做会削弱 ABIX 运行时契约的约束力。

### 包结构

ABIX 由多个 C++23 模块包组成。宿主程序需要链接所需的模块，以及负责管理进程状态的 C ABI 库：

```toml
[dependencies]
abix.abix = { path = "packages/abix" }        # umbrella: dll, runtime, interface, proxy
abix.proxy = { path = "packages/proxy" }     # View / Ref / Proxy / DomainProxy
abix.state = { path = "packages/state" }     # allocator + RCU domain
```

C ABI 相关的产物是自包含的，仅导出 `abix_*`：

| 产物                   | 导出内容                                                       |
| ---------------------- | -------------------------------------------------------------- |
| `libstate.so`          | `abix_allocator_*`、`abix_runtime_*`                           |
| `libruntime-capi.so`   | `abix_hash_index_*`、`abix_lookup_*`、`abix_runtime_slot_pool` |
| `libinterface-capi.so` | `abix_interface_*`、`abix_lease_*`、`abix_module_*`            |
| `libbinary-capi.so`    | `abix_binary_*`                                                |

每个 capi 包还提交一份精确的 `abi/exports.txt`。mcpp 会把它渲染为 ELF version script 或 Mach-O exported-symbols list，因此删除清单中的 C 符号会直接导致构建失败。在 MSVC 上，C ABI 头中的 `__declspec(dllexport)` 才是权威声明；mcpp 会使用这些声明，并报告该行的 `exports` 被忽略。

C++ 层在设计上为无状态结构：

- `abix.rcu` 是一个包含 `DomainProxy` / `DomainGuard` 的静态模块；它通过带版本号的 C ABI 调用 `libstate`。
- `abix.proxy` 负责管理 `contract::View`、`NullContract`、`LookupResult`、`poly::InterfaceRef` / `Proxy` 以及 `find_expected`，该模块由消费者自行编译。
- `abix.runtime` 负责管理表/hash-index 类型及 inline 包装；相关算法则位于 `libruntime-capi` 中。
- `abix.interface` 负责管理生命周期相关的模块，并重新导出 `abix.proxy`。

```cpp
import skl.abix.proxy;
import skl.abix.rcu;

auto domain = skl::abix::proxy::DomainProxy::process();
skl::abix::proxy::DomainGuard guard(domain);

const auto view = skl::abix::contract::View::from_table(table);
const auto index = skl::abix::proxy::find_expected(view, "add", sig, version);
```

`contract` 包已不再存在，其类型和测试代码已移至 `abix.proxy`。原有导入 `skl.abix.contract` 的代码应改为导入 `skl.abix.proxy`（值类型仍保留 `skl::abix::contract` 命名空间）。

`View` 是非拥有型视图：只要表或任何已解析的条目仍在使用，就要保持对应模块处于打开状态。`abix.lifetime` 为四种策略提供了相同的发布/获取/回收机制：

| 模块                         | 策略           | reload/unload 安全性                          |
| ---------------------------- | -------------- | --------------------------------------------- |
| `skl.abix.lifetime:rcu`      | `RcuSlot`      | 具有完整 grace period；更新会等待，然后再回收 |
| `skl.abix.lifetime:rwlock`   | `RwLockSlot`   | 完全安全；writer 会阻塞直到当前 reader 离开   |
| `skl.abix.lifetime:refcount` | `RefCountSlot` | 只要有调用正在进行，就返回 `busy`             |
| `skl.abix.lifetime:none`     | `UnsafeSlot`   | 无安全性保障；调用方自行负责所有同步          |

`RcuSlot` 在链接时需要 RCU 域；需链接 `abix.state`（或使用伞包）。其他策略则不需要任何运行时状态。`abix.dll` 保留了受 RCU 保护的 `dll::Object` / `dll::Function` 语义。

> **迁移说明**：当前工作区已将 CMake 目标名称替换为包名。`ABIX::runtime` / `libabix-runtime-rcu` / `libabix-runtime-pool` / `libabix-runtime-search` / `libabix-interface-abi` 仅为历史遗留名称，应使用 `abix.state`、`abix.runtime-capi`、`abix.interface-capi`、`abix.binary-capi` 和 `abix.loader-capi`。`v0.6.0` 标签仍保留 CMake 包结构。

### 尝试使用

首先单独构建并安装 AMC（详见 [AMC 代码仓库](https://github.com/Sukanle/AMC)），然后再使用 `amc`：

```bash
# Build an .abix artifact from an AMC fixture (AMC_SOURCE_DIR is an AMC checkout)
amc build -c "$AMC_SOURCE_DIR/tests/fixtures/amc_test.abic.toml" -B build/demo

# Inspect it
amc inspect build/demo/build/amc_test.abix

# Query a type and its layout
amc query build/demo/build/amc_test.abix --type AmcTestFoo --layout

# LLM-friendly ABI context
amc context build/demo/build/amc_test.abix --format llm
```

完整的入门示例请参阅 [`docs/getting-started/getting-started.md`](docs/getting-started/getting-started.md)。

## 文档指南

### 从这里开始

- [入门指南](docs/getting-started/getting-started.md)
- [架构设计](docs/architecture/architecture.md)
- [ABIX 规范](.agents/ABI-SPEC.md)
- [`.abix` — 标准 ABI 构件](docs/abix/abix.md)

### 核心概念

- [ABI 身份与兼容性](docs/architecture/compatibility.md)
- [`.abic` — ABI 配置](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md)
- [元数据模式](docs/abix/metadata_modes.md)
- [ABIX 接口](docs/abix/interface.md)
- [ABIX-STD](docs/abix/std.md)
- [WASM 投影 profile](docs/abix/wasm-profile.md)
- [自托管方案](docs/getting-started/self-hosting.md)

### 支持的语言

- [跨语言 ABI 投影](https://github.com/Sukanle/AMC/blob/main/docs/lang/README.md)
- [C++](https://github.com/Sukanle/AMC/blob/main/docs/lang/cpp.md)
- [Rust](https://github.com/Sukanle/AMC/blob/main/docs/lang/rust.md)
- [Zig](https://github.com/Sukanle/AMC/blob/main/docs/lang/zig.md)

### 运行时

- [运行时概览](docs/architecture/runtime.md)
- [API 参考文档](docs/abix/api.md)
- [性能与基准测试](docs/benchmark/benchmark.md)

### AMC 工具链

- [AMC 文档](https://github.com/Sukanle/AMC/blob/main/docs/README.md)
- [AMC 工具链与 CLI](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md)
- [语言插件](.agents/LANGUAGE-PLUGIN.md)
- [MCP：AI 智能体的 ABI 元数据](https://github.com/Sukanle/AMC/blob/main/docs/ai/MCP.md)

### 项目与开发

- [路线图](docs/development/roadmap.md) · [官方路线图](.agents/ROADMAP.md)
- [测试指南](docs/development/testing.md)
- [设计说明](docs/development/design-notes.md)
- [贡献指南](CONTRIBUTING.md)
- [智能体使用说明](.agents/AGENTS.md)

---

## 当前状态

**ABIX 0.7.1** —— 一个处于不稳定阶段的 1.0 版之前的跨语言预览版本。其 ABI 模型、标准化的 `.abix` 构件、AMC 工具链以及全进程运行的运行时支持库已可在实际工程中使用：

- **ABI 模型与构件**：`TypeID` / `LayoutHash` / `ABIHash`，标准化哈希算法、标准化布局编码，以及 `.abix` 读写器（压缩格式版本为 `400000`，CLE v2）。
- **ABI 工作流**：检查、查询、上下文分析、差异对比、兼容性分类、验证、适配器生成以及 `.abic.toml` 配置。
- **元数据**：三种模式、一个无指针的嵌入式 Metadata Region `.abix.meta`、符号服务器，以及 ELF / Mach-O / PE 文件的解析功能。
- **运行时**：类型/函数注册表、原生 DLL 绑定、RCU 热重载功能，以及 BinaryImage 能力层。
- **接口**：非侵入式的 contract、代理对象、静态/动态发现机制、lease 机制以及 Owner ABI。
- **AI 工具**：`amc context --format llm`、`amc-mcp`、结构化的 `abix.error/1` 错误信息，以及可选的 LLDB 插件。
- **语言提供方**：由 AMC 工具链提供的 C++ 前端/后端、Rust 前端/后端，以及仅后端的 Zig 实现。
- **Aue**：一个带有差异一致性测试的实验性 Lua 边界层。

`ABIX 0.7.1` 是 `ABIX 0.7.0`（在 0.6.0 基础上增量扩展的 loader 与插件版本）的打包补丁版：它新增 C ABI loader（`abix_module_open` / `abix_module_symbol` / `abix_module_close` 及 `abix.loader-capi`）、第三方 loader 后端、resolver 与完整性提供者、支持 RCU 安全 unmap 与分离式验签的自定义/加密镜像，以及插件图（manifest、依赖解析、静态注册表、事务式 reload 与 graph diff）。仓库现已提供基于 C++23 `mcpp` 的模块工作区：`abix.state`（分配器 + RCU）、`abix.runtime-capi`、`abix.interface-capi`、`abix.binary-capi`、`abix.loader-capi`、`abix.plugin`，以及无状态的按域 C++ 模块集合（`abix.rcu`、`abix.proxy`、`abix.runtime`、`abix.interface`）。`Function::call` / `LockGuard` 定义的热路径仍保持内联形式。支持 Linux、macOS（已在真实 Apple Silicon 上验证）与 Windows（MSYS2 UCRT64）。`.abix` 容器结构保持 `400000`；0.6.0 的运行时/表/manifest 布局、soname 与热路径均不变。

当前重点任务：

- 增强 ABIX 规范及兼容性规则
- 提升 AMC 的易用性及诊断功能
- 实现语言/工具链集成（增加更多前端、更广泛的绑定支持）
- 进行 ABI 兼容性分析及回归测试
- 编写文档、示例代码及基准测试
- 开展外部验证与推广工作

## 发展路线图

ABIX 的版本代表项目的不同阶段，而非功能列表：

- **ABIX 0.1.0 — 基础设施、自托管及工具链**（已发布，属于 1.0 版之前的测试版/不稳定版）
- **ABIX 0.2.0 — 跨语言支持**（已发布；已提供 Rust 提供程序及 Zig 后端）
- **ABIX 0.2.1 — 维护阶段**（修复现有行为，补充测试与文档；公共 ABI 不发生变更）
- **ABIX 0.2.2 — 内置类型 ID**（预定义的标准化原始 TypeId 常量）
- **ABIX 0.2.3 — 仅运行时包**（无需 AMC/LLVM/fmt 即可安装的 `ABIX::runtime`，包含由宿主管理的诊断功能）
- **ABIX 0.2.4 — 无异常的运行时**（不含异常处理及 RTTI 的 ABIX 运行时；AMC 仍保留这两项功能）
- **ABIX 0.3.0 — 生态系统建设**（AMC 分离为独立项目，实现接口去虚拟化，配套 LSP 与包管理功能；高级 MCP/agent 工具也在规划中）
- **ABIX 0.4.0 — 全进程运行时，打破 ABIX-STD 布局及实现高级跨语言 contract**（包含 RCU 布局验证与调用者作用域内的调用批量处理功能）
- **ABIX 0.5.0 — 加载器 API 优化及原始模式**（已发布；包含 `Status`、`LoadOptions`、`find_symbol`、`resolve_raw`，以及明确的 contract/原始/自动模式）
- **ABIX 0.6.0 — 大规模重构：打包内部 ABI，优化编译慢路径，重置 C ABI**（已发布；采用 CABI 组织结构，在 mcpp 上提供 `abix.state`、`*-capi` 包，支持 P1 handle，采用 `LoadOptions` 布局，以 MICS 0.6.0 作为基准）
- **ABIX 0.7.0 — 第三方 loader 后端、自定义镜像与插件图**（已发布；在 0.6.0 的基础上增量扩展；包含 loader C ABI、自定义镜像与完整性校验、插件图；基于 mcpp 的 C++23 工作区支持 Linux、macOS 与 Windows）
- **ABIX 0.7.1 — 打包补丁版**（当前版本；已发布；包清单改用索引版本依赖，消除 Form A 归档的依赖来源覆盖告警；无 API/ABI 变化）

```mermaid
graph LR
    A[ABIX Core] --> B[AMC]
    B --> C[ABI-aware Toolchain]
    C --> D[Native ABI Ecosystem]
    B --> E[C / C++]
    B --> F[Rust]
    B --> G[Zig]
    B --> H[other language frontends]
```

该路线图更注重互操作性及实际应用场景，而非不断增加运行时功能。详情请参阅 [`docs/development/roadmap.md`](docs/development/roadmap.md) 以及权威文档 [`ROADMAP.md`](.agents/ROADMAP.md)。

## 贡献指南

我们欢迎各类贡献：语言前端实现、ABI 提取、中间表示设计、代码生成、运行时集成、兼容性测试、构建系统集成、文档编写、示例代码以及基准测试。

请参阅 [`CONTRIBUTING.md`](CONTRIBUTING.md)。

## 社区

如果您发现 ABIX 很实用，请为该仓库添加星标，提交问题与讨论，分享实验案例与实际应用场景，或为文档与代码贡献力量。在模型与工具链仍在持续发展的阶段，来自外部的反馈尤为重要。

## 许可证

请参阅 [`LICENSE`](LICENSE)。

## 第三方声明

ABIX 使用了依据各自许可协议提供的第三方组件：

- **{fmt}** — MIT 许可证，版权所有 © 2012 至今，归属 Victor Zverovich 及 {fmt} 的贡献者们。

如需查看完整的声明内容，请参阅 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。
