# 入门指南

<p align="center">
  <a href="getting-started.md">English</a> · 中文
</p>

<details>

<summary>目录</summary>

- [1. 要求](#1-requirements)
- [2. 构建](#2-build)
- [3. 描述 ABI](#3-describe-an-abi)
- [4. 检查与查询](#4-inspect-and-query)
- [5. 比较与验证](#5-compare-and-verify)
- [6. 生成](#6-generate)
- [7. Metadata Region 与符号服务器](#7-metadata-region-and-symbol-server)
- [8. AI 智能体集成](#8-ai-agent-integration)
- [后续步骤](#next-steps)

</details>

本指南将指导您构建 ABIX，从简单的 C++ ABI 生成 `.abix` 形式的成果，并演示其核心操作：检查、查询、差异对比、验证以及生成。

> ABIX 目前正处于积极开发阶段；此处展示的命令与当前的 CLI 版本一致。

## 1. 要求

> **平台支持：** 支持 Linux、macOS 和 Windows 平台；Windows 版本使用 MSYS2 UCRT64 工具链（GCC 或 Clang）。详情请参见 [`../../CONTRIBUTING.md`](../../CONTRIBUTING.md#windows-msys2-ucrt64)。

- C++23 模块
- [mcpp](https://github.com/mcpp-community/mcpp)
- 一个受支持的 native toolchain（Linux/macOS 上为 GCC 或 Clang，Windows 上为 MSVC 或 clang-cl）
- 用于 ABI surface check 及 generated fixtures 的 Python 3
- 仅当同时构建 AMC 时才需要 LLVM / Clang 工具链

部分工具链组件及测试会用到以下可选组件：

- Lua 5.4 — 用于在 AMC 代码库中构建实验性的 Aue 边界层
- `readelf`、`strip`、`lldb`、`clang++` — 用于集成测试

## 2. 构建

```bash
git clone <repository>
cd ABIX
mcpp build
mcpp test
python3 scripts/check_abi_surfaces.py
```

单个包：

```bash
mcpp build -p abix.state
mcpp test -p abix.rcu
```

mcpp 工作区用于编译 C++23 模块以及四个 C ABI 库（`libstate`、`libruntime-capi`、`libinterface-capi`、`libbinary-capi`）。AMC 为独立的代码仓库，其生成的构建产物会存放在 AMC 构建过程中的 `bin/` 目录中：

## 3. ABI 的描述

AMC 是一个独立的代码仓库：<https://github.com/Sukanle/AMC>。请在该地址进行构建与安装；以下命令均假设 `amc` 已安装在 `PATH` 上。

ABI 的提取工作由 `.abic.toml` 配置文件控制。以下是一个最简示例：

```toml
[package]
name = "math_api"
version = "1.0"

[[import]]
language = "cpp"
flags = ["-std=c++17"]
files = ["math_api.hpp"]
symbols = ["math::add", "math::Point"]

[[export]]
output = "build/math_api.abix"
```

```cpp
// math_api.hpp
namespace math {
struct Point { int x; int y; };
int add(int a, int b);
}
```

接下来构建元数据：

```bash
amc build -c math_api.abic.toml -B build
# -> build/build/math_api.abix
# -> build/build/math_api.abix.meta
```

如需完整的配置参考信息，请参阅 [`abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md)。

## 4. 检查与查询

```bash
# one-line summary
amc inspect build/build/math_api.abix

# a single type, with its physical layout
amc query build/build/math_api.abix --type math::Point --layout

# a function signature
amc query build/build/math_api.abix --function math::add --format json

# an LLM-friendly ABI context (dense, index-addressable)
amc context build/build/math_api.abix --format llm
```

每个消费者还会收到一个编译后的二进制文件：生成的 C++ 头文件会将 ABI 作为 `.abix.metadata` 部分嵌入其中，因此即便没有 sidecar `.abix`，`amc inspect libfoo.so` 依然可以正常工作：

```bash
amc query libfoo.so --type math::Point --layout
```

## 5. 比较与验证

```bash
# compare two artifacts (source -> target)
amc diff v1.abix v2.abix

# exit 1 when incompatible
amc compatibility v1.abix v2.abix

# verify that current sources still match the frozen contract
amc verify -c math_api.abic.toml -B build

# editor-consumable diagnostics
amc verify v1.abix v2.abix --format diagnostics
```

`amc verify` 会将任何差异——包括新增的类型或函数——视为漂移，因为扩大 ABI 接口范围必须是一个明确的决策。

## 6. 生成

```bash
# native C++17 projection (descriptors for runtime::TypeRegistry)
amc generate build/build/math_api.abix -l cpp -o generated.hpp

# Aue (Lua) boundary contract
amc generate build/build/math_api.abix -l lua -o aue_contract.hpp
```

## 7. Metadata Region 与符号服务器

```bash
# emit and verify the self-describing Metadata Region
amc metadata build/build/math_api.abix -o math_api.abixmeta
amc metadata --verify math_api.abixmeta

# scan the region embedded in a compiled binary
amc metadata --from-elf libfoo.so --format json

# local symbol server keyed by ELF GNU BuildID
amc publish libfoo.so --root ~/.abix/symbols
amc fetch libfoo.so -o libfoo.abixmeta
```

## 8. AI 智能体集成

```bash
# start the MCP server over stdio
amc-mcp build/build/math_api.abix

# or drive it from a script
python3 path/to/AMC/tests/cli/mcp_compat_test.py --host host.abix --plugin plugin.abix \
        --amc-mcp amc-mcp
```

工具目录详见 AMC 代码仓库中的 [`MCP.md`](https://github.com/Sukanle/AMC/blob/main/docs/ai/MCP.md)。

## 后续步骤

- [`abix.md`](../abix/abix.md) — `.abix` artifact 格式
- [`compatibility.md`](../architecture/compatibility.md) — ABI 的一致性及兼容性
- [`amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md) — AMC 工具链
- [`architecture.md`](../architecture/architecture.md) — 各组件的协同工作方式
- [`design-notes.md`](../development/design-notes.md) — 设计原则与历史沿革
- [`bootstrap.md`](bootstrap.md) — 启动模型与关键里程碑
