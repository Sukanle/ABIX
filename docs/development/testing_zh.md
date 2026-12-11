# ABIX 与 AMC 的测试

<p align="center">
  <a href="testing.md">English</a> · 中文
</p>

> **仓库结构划分：** ABIX 的 mcpp 工作区仅用于测试 C++23 模块以及 C ABI 的状态所有者库（`abix.state`、`abix.runtime-capi`、`abix.interface-capi`、`abix.binary-capi`）。下述 AMC 测试层级由独立的 AMC 仓库（<https://github.com/Sukanle/AMC>）负责维护与运行；此处保留这些内容是为了作为工具链 contract 的参考。下文中的 AMC 相对路径均在该仓库的检出目录内解析。仅适用于 monorepo 的 `amc-integration-test` 和 `amc-cmdly-interop-test` 测试层级已被废弃；独立的测试套件涵盖了核心功能、端到端测试、包管理、特性实现、提供者功能、互操作性、暴露接口、取消机制以及 CMake 集成等内容。

本文档详细介绍了完整的测试流程：包括如何构建并运行测试套件、各测试层级要验证的内容、其存在的意义，以及正常运行时的状态。它是 [`CONTRIBUTING.md`](../../CONTRIBUTING.md) 的实用补充；每当代码变更可能影响程序行为时，务必运行对应层级的测试（至少运行 `mcpp test --workspace`）。

> 仓库规则：**除非实际执行了测试，否则不得声称测试已通过。** 下方列出的预期输出内容即为用于验证测试是否成功的依据。

<details>

<summary>目录</summary>

- [构建与运行](#build-and-run)
- [预期结果](#expected-result)
- [测试层级](#test-tiers)
  - [A. 运行时与单元测试（Catch2, `test/`）](#a-runtime--unit-catch2-test)
  - [B. AMC 单元测试（`amc-core-test`）](#b-amc-unit-amc-core-test)
  - [C. AMC 端到端测试（`amc-e2e-test`）](#c-amc-end-to-end-amc-e2e-test)
  - [D. AMC CLI 集成测试（`amc-integration-test`）](#d-amc-cli-integration-amc-integration-test)
  - [E. AMC 特性集测试（`amc-feature-test`）](#e-amc-feature-set-amc-feature-test)
  - [F. Rust/Zig 互操作测试（`amc-interop-test`）](#f-rustzig-interop-amc-interop-test)
  - [G. Rust 提供者合规性测试（`amc-rust-test`）](#g-rust-provider-conformance-amc-rust-test)
  - [H. cmdly 互操作测试（`amc-cmdly-interop-test`）](#h-cmdly-interop-amc-cmdly-interop-test)
  - [I. expose 接口互操作测试（`amc-expose-interop-test`）](#i-expose-interop-amc-expose-interop-test)
  - [J. CMake 集成测试（`amc-cmake-integration-test`）](#j-cmake-integration-amc-cmake-integration-test)
  - [K. 独立跨语言示例（`amc-example-test`）](#k-standalone-cross-language-example-amc-example-test)
- [手动特性演示与生成的文件](#manual-feature-walkthrough-and-generated-files)
- [Rust 原生绑定演示](#native-binding-rust-walkthrough)
- [临时生成文件的保存](#keeping-the-temporary-artifacts)
- [工具脚本（`tools/`）](#tool-scripts-tools)
- [净化工具与平台相关说明](#sanitizers-and-platform-notes)
- [如何解读测试失败结果](#reading-a-failure)

</details>

## 构建与运行

```bash
# Build every workspace member
mcpp build --workspace

# Run every test program
mcpp test --workspace

# Run one member
mcpp test -p abix.rcu

# Verify the ABI surfaces and shared-library closure
python3 scripts/check_abi_surfaces.py
```

在 Windows 系统上，请使用 MSYS2 UCRT64 工具链（详见 [`CONTRIBUTING.md#windows-msys2-ucrt64`](../../CONTRIBUTING.md#windows-msys2-ucrt64)）。

下述 AMC 层级由独立的 AMC 代码库管理；在 `mcpp` 分支中，它们仅作为参考资料，而非本地的 `ctest` 目标。本地的加载门禁为 `mcpp test --workspace`，此外还需进行 ABI surface check。

## 预期结果

一次正常的 mcpp 检查应使所有被检测到的 `mtest` 程序均通过测试；具体的通过数量由 `mcpp test --workspace` 报告。各测试层级及其对应的汇总行如下：

| #   | 测试项                       | 汇总行内容                                        |
| --- | ---------------------------- | ------------------------------------------------- |
| 1   | `amc-core-test`              | `amc-core-test: all checks passed`                |
| 2   | `amc-e2e-test`               | `=== Results: N passed, 0 failed ===`             |
| 3   | `amc-integration-test`       | `=== Results: N passed, 0 failed ===`             |
| 4   | `amc-feature-test`           | `AMC feature set: N passed, 0 failed, 0 skipped`  |
| 5   | `amc-cmake-integration-test` | `PASS`（或带有原因说明的 `[SKIP]`）               |
| 6   | `amc-rust-test`              | `N passed, 0 failed`                              |
| 7   | `amc-interop-test`           | `interop: N passed, 0 failed`                     |
| 8   | `amc-cmdly-interop-test`     | `PASS`（或 `[SKIP]`）                             |
| 9   | `amc-expose-interop-test`    | `PASS`（或 `[SKIP]`）                             |
| 10+ | Catch2 情况（`test/`）       | `All tests passed (N assertions in M test cases)` |

当层级 5、8、9 所依赖的可选工具链缺失时（`rustc`、`fmt`/`cmdly`），该层级仍会显示 `[SKIP]`（仍在通过）的状态。其余所有项的状态均应为绿色。

## 测试层级

每个层级都会说明其所测试的内容（**功能特性**）、存在的理由（**目的**）以及可观察到的成功结果（**预期结果**）。

### A. 运行时与单元测试（mtest, `packages/*/tests/`）

该套件的源代码按模块进行分组（`test/model`、`test/dll`、`test/interface`、`test/rcu`、`test/error`、`test/logging`、`test/std`）；`test_all` 会一次性编译带有默认标志的源代码，而针对不同编译时选项生成的版本则各自拥有独立的微型可执行文件。

- **功能特性** — 在真实共享库环境下对 ABIX 运行时进行的测试：
  - ABIX 运行时目标默认使用 `-fno-exceptions -fno-rtti` 进行编译（也可使用 `ABIX_RUNTIME_NO_EXCEPTIONS`、`ABIX_RUNTIME_NO_RTTI`；AMC 同时支持这两种方式）；
  - 通过名称+签名表实现 DLL 的加载、解析与调用；
  - 热重载功能；RCU 引导下的卸载、超时及僵尸进程生命周期管理；日志记录功能；
  - 边界情况及调用约定相关的测试场景；
  - 跨编译器及跨 CRT 的不同版本测试；
  - 与 MICS 的集成；
  - 非侵入式的 **Interface** 层；
  - `atomic`、`mem::create_array` / `destroy_array`，以及 `BinaryImage` 能力层（ELF/Mach-O/PE 区域及导出解析功能）；
  - 通过独立的进程级 `operator new` / `delete` 探针，可选地支持 `abix-new-bridge` 目标。
- **测试目的** — 验证运行时能够保持原生执行模式（无调度器介入），生命周期规则得以遵守（lease/所有者句柄可确保模块始终处于映射状态），且布局、哈希及调度机制不会发生隐性退化。
- **预期结果** — 所有测试套件均会报告 `All tests passed (N assertions in M test cases)`。
  - 主要测试套件包括：
    - `interface_dll_test` 包含 lease 固定测试场景（即“通过 lease 确保模块在卸载后仍保持映射状态”）；
    - `interface_module_test` 包含多线程环境下的寄存器/取消注册以及 lease/卸载压力测试；
    - `logging_single_thread_test` 使用显式的 `SingleThreadedLogState` 机制，用于验证固定接收端策略。
  - 可选的后端集成方案：通过 `-DABIX_ENABLE_QUILL_TEST=ON -DABIX_QUILL_ROOT=/path/to/quill` 进行配置以构建 `logging_quill_test`，该组件能够从多个线程通过 Quill 文件接收器转发 ABIX 的诊断信息。默认构建版本无需 Quill。

### B. AMC 单元 (`amc-core-test`)

- **功能特性** — AMC 核心库直接实现以下功能：
  - 类型/符号哈希及布局处理；
  - `validate`、`.abix` 的读写往返操作；
  - Metadata Region 管理；
  - 实例化缓存功能；
  - 字符串/JSON 处理工具；
  - 二进制读取器（支持 ELF/Mach-O/PE 格式以及 CodeView 构建标识）；
  - 实际兼容性矩阵（涵盖字段的插入/删除、字段类型变更、调用约定变更以及所有权不匹配等情况）。
- **设计目的** — 确保格式验证核心功能能够独立于 CLI 以及任何宿主工具链而保持正确性。
- **预期结果** — `amc-core-test: all checks passed`。

### C. AMC 端到端流程 (`amc-e2e-test`)

- **功能** — `.abix` 包括生成 → 序列化 → 反序列化 → 比较 → 兼容性检测，以及 v4 版本的节目录出（含接口相关节选）、符号投影与后端投影的生成。
- **目的** — 验证中间表示形式的往返转换在字节级上完全一致，同时确认可选节选在版本升级前后具备兼容性。
- **预期结果** — `=== Results: N passed, 0 failed ===`（目前已有 366 项测试通过）。

### D. AMC CLI 集成 (`amc-integration-test`)

- **功能特性** — 负责驱动整个 CLI 的端到端流程：
  - `frontend`、`validate`、`inspect`、`generate`（cpp/lua）；
  - 对生成的头文件进行编译检查；
  - `build`、`dump`、`diff`、`compatibility`；
  - 自描述式引导机制；
  - 提供方之间的 IPC 握手及能力发现过程；
  - `context`、`verify`（一致性检测与漂移检测）；
  - 统一的 JSON 错误封装格式；
  - Metadata Region（用于数据输出、验证及防篡改）；
  - `query`、符号服务器；
  - 区域到模块的映射路径；
  - 适配器、ABI 检查及填充代码的处理流程。
- **用途** — CLI contract 是用户及持续集成系统所依赖的核心部分；它最接近于“构建服务器实际运行的内容”。
- **预期结果** — `=== Results: N passed, 0 failed ===`（目前为 106 项）。那些需要仅支持 ELF/Mach-O 格式的工具的步骤（`readelf`、LLDB、`dlopen` 填充代码）在 Windows 环境下会输出 `[INFO] ... skipping`，且不会导致失败。

### E. AMC 功能集 (`amc-feature-test`)

一个跨平台测试（`tests/cli/feature_test.py`），可直接验证五种 AMC 能力。
| 方面 | 检查项 |
| ----------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 前端/后端分离 | `--list-languages`/`--describe-language` 与 `providers.toml`（cpp/lua/rust/zig）的分离；`AMC_PROVIDERS_FILE` 的重写；`amc-cpp`/`amc-rust` `--ipc` **READY + CAPABILITIES** 状态以及 `abix.plugin/1` 封装结构 |
| 代码解析 | `amc build` 负责将 **C++** (`amc-cpp`) 和 **Rust** (`amc-rust`，其为内置前端，无需 `rustc`) 解析为 `.abix` |
| 中间表示生成 | `validate`、`inspect`、`query --layout`、`context --format json` |
| 原生语言绑定 | 一种 `.abix` → `generate -l cpp\|zig\|rust\|lua` 的映射关系；**C++** 和 **Rust** 的绑定均需经过编译 |
| 中间表示复用 | 同一的 `.abix` 用于驱动所有四种后端 |

- **用途** — 简洁高效地阐述 AMC 的核心优势：统一的中间表示格式、对多种语言的支持，以及清晰的前端/后端分离架构。
- **预期结果** — `AMC feature set: 26 passed, 0 failed, 0 skipped`（当 `rustc` 不存在时，Rust 编译检查会触发 `[SKIP]`，因此 `skipped` 的值可能为 1）。

### F. Rust/Zig 互操作 (`amc-interop-test`)

- **功能特性** — 完整的跨语言循环流程：首先构建一个基于 C-ABI 的原生共享库 `demo_lib.cpp`，接着依次执行 `amc build` → `.abix`、`amc generate -l rust` 以及 `-l zig`；随后编译并**运行** Rust 与 Zig 编写的消费者程序，这些程序会链接该原生库，并通过生成的绑定接口来调用其功能。
- **目的** — 证明 `.abix` 是一种可复用的中间表示形式，同时证明这些转换后的结果不仅是文本，而是真正可用的原生绑定。
- **预期结果** — 输出 `interop: 16 passed, 0 failed`，同时各消费者程序会打印 `cpp interop ok` / `interop ok: ...` / `zig interop ok`。若 `rustc`/`clang++` 不存在或当前平台不受支持，则会打印 `[SKIP]`。

### G. Rust 提供程序合规性 (`amc-rust-test`)

- **功能特性** — Rust 前端（源码级 `#[repr(C)]` / `extern "C"` 提取）与后端（ABIX → Rust `repr(C)` 投影）：基于 JSONL 协议的接口定义、生成物创建、投影编译功能，以及**确定性**（相同输入始终生成完全一致的二进制输出）。
- **设计目的** — 语言插件必须具备可复现性且逻辑自洽。
- **预期结果** — `18 passed, 0 failed`。该协议还包含一项专用的协同取消测试（`amc-cancellation-test`）：测试提供方会轮询取消令牌，针对正在运行的 `PROJECT` 获取 `CANCEL`，并且必须在驱动程序发送 `DONE` 之前返回最终的 `CANCELLED`。

### H. cmdly 互操作功能 (`amc-cmdly-interop-test`)

- **功能** — 通过 ABIX 接口层构建的真正 C++ 库（`cmdly`），并配有 Rust 语言的消费者；该库通过 expose → thunk → manifest → registry → binding 这一循环来使用某种较为复杂的类型。
- **目的** — 在真实的库而非专用测试 fixture 上，验证整个端到端流程的正确性。
- **预期结果** — `PASS`；若 `rustc`/`fmt`/`cmdly` 不可用，则为 `[SKIP]`。

### I. 暴露互操作接口 (`amc-expose-interop-test`)

- **功能特性** — 自动能力生成：`amc build` 会为已公开的 C++ 类生成 thunk、发现 manifest 以及对应的 Rust 绑定，随后由 Rust 消费者在模块边界之间创建、调用或销毁该对象。
- **设计目的** — 验证“无需手动编写适配器”的方案（`.abic.toml` → 能力）是否可行。
- **预期结果** — `PASS`；若 `rustc` 不可用，则为 `[SKIP]`。

### J. CMake 集成 (`amc-cmake-integration-test`)

- **功能特性** — 通过 CMake（一个实际的消费端项目）、CLI contract 以及生成的构建产物来驱动 `amc build`。
- **设计目的** — 该工具链能够与用户实际使用的构建系统相集成。
- **预期结果** — 为 `PASS`，若未能实现则为 `[SKIP]`，并需附带相应原因说明。

### K. 独立跨语言示例 (`amc-example-test`)

- **功能** — 执行 `example/cross_language/run_example.py`：构建一个本地的 C++ 库，运行 `amc build`，生成 C++/Rust/Zig 语言版本的代码，随后针对同一库编译并运行这三种语言的 guest 程序。
- **目的** — 在不依赖那些更为庞大的互操作框架的情况下，确保该可复用的示例仍能正常运行。
- **预期结果** — 当缺少可选的 guest 工具链时，将输出 `cpp example ok`、`rust example ok`、`zig example ok` 或 `[SKIP]`。

## 手动功能演示与生成的文件

这些测试套件会生成到临时目录中，随后会被清理。若需查看生成的文件，可手动执行相关步骤，或通过[`SKL_ABIX_KEEP_TEST_ARTIFACTS`](#keeping-the-temporary-artifacts)保留这些目录：

```bash
AMC=$(command -v amc)                           # run from an AMC checkout

# parse source -> IR
"$AMC" build -c tests/fixtures/amc_test.abic.toml -B build/amc-demo

# one IR -> four language bindings
ABIX=build/amc-demo/build/amc_test.abix
"$AMC" generate "$ABIX" -l cpp  -o build/amc-demo/bindings/cpp
"$AMC" generate "$ABIX" -l rust -o build/amc-demo/bindings/rust
"$AMC" generate "$ABIX" -l zig  -o build/amc-demo/bindings/zig
"$AMC" generate "$ABIX" -l lua  -o build/amc-demo/bindings/lua
```

| 后端语言 | `-l`        | 生成的文件                                                         |
| -------- | ----------- | ------------------------------------------------------------------ |
| IR       | `amc build` | `build/amc-demo/build/amc_test.abix` (+ `.abix.meta`)              |
| C++      | `cpp`       | `bindings/cpp/amc_generated.hpp`, `bindings/cpp/amc_abi_check.hpp` |
| Rust     | `rust`      | `bindings/rust/amc_generated.rs`                                   |
| Zig      | `zig`       | `bindings/zig/amc_generated.zig`                                   |
| Lua      | `lua`       | `bindings/lua/amc_lua_contract.hpp`                                |

`-o` 可接受一个目录（文件名如上所述为固定值）或明确的文件路径。

测试用例：

- C++ `tests/fixtures/amc_test.abic.toml`；
- Rust 前端 `tests/fixtures/rust_demo.abic.toml`。

## 原生绑定（Rust）实现指南

该互操作性测试会在临时目录中执行完全相同的操作：

```bash
# native C-ABI library (Windows also emits the import library rustc links against)
clang++ -std=c++17 -shared -O2 tests/interop/demo_lib.cpp \
    -o /tmp/interop_demo.dll -Wl,--out-implib,/tmp/libinterop_demo.dll.a
# Linux: clang++ -std=c++17 -shared -fPIC -O2 ... -o /tmp/libinterop_demo.so

amc build -c tests/interop/interop_demo.abic.toml -B /tmp/abix     # -> /tmp/abix/interop_demo.abix
amc generate /tmp/abix/interop_demo.abix -l rust -o /tmp/gen           # -> /tmp/gen/amc_generated.rs

# rust_consumer.rs includes the projection via #[path = "gen/amc_generated.rs"]
rustc --edition 2021 -O /tmp/rust_consumer.rs --cfg abix_link -L /tmp -o /tmp/rust_consumer
/tmp/rust_consumer
```

`--cfg abix_link` 会启用该投影的 `#[link(name = "interop_demo")]` 功能，从而使符号与原生库建立绑定关系。预期的最终输出应为：`interop ok: add=5 scale=13 div=5 err=1 types=31`。而消费者代码中的 assert_eq! 语句则用于执行真正的断言检查，涵盖布局、所有权、错误边界、ABIX-STD 规范以及接口相关内容。

## 保留临时生成文件

所有在临时目录中生成结果的测试套件在运行结束后都会删除该目录，因此正常运行后不会留下任何可供检查的文件。可通过 `-DSKL_ABIX_KEEP_TEST_ARTIFACTS=ON` 进行配置，让这些套件改为使用 `KEEP_ARTIFACTS=1` 运行：如此一来，每个测试套件都会保留其工作目录，并输出该目录的路径。

```bash
cmake -B build/Release -DSKL_ABIX_KEEP_TEST_ARTIFACTS=ON -G Ninja -S .
cmake --build build/Release --parallel
ctest --test-dir build/Release -R amc- --output-on-failure
```

```
  [KEEP] retained artifacts: C:/Users/.../Temp/amc-feature.a1b2c3
```

无需重新配置，即可通过环境变量或每个测试套件支持的标志来启用单次运行时的相同设置：

```bash
KEEP_ARTIFACTS=1 python tests/cli/feature_test.py build/Release/bin .
python tests/interop/interop_test.py build/Release/bin . --keep-artifacts
```

会被保留的文件位置（均在平台临时目录下）：

| 测试套件                     | 保留内容                                                      |
| ---------------------------- | ------------------------------------------------------------- |
| `amc-integration-test`       | `amc-integration.*` (`autogen-separate/`, `autogen-full/`)    |
| `amc-feature-test`           | `amc-feature.*` (`.abix`, 生成的 `cpp/rust/zig/lua` 投影文件) |
| `amc-cmake-integration-test` | `amc-cmake.*` (已配置的 CMake 固定构建树)                     |
| `amc-rust-test`              | `amc-rust.*` (提供者生成的文件及投影结果)                     |
| `amc-interop-test`           | `amc-interop.*` (本地库、相关消费者程序及 `.abix`)            |
| `amc-cmdly-interop-test`     | `amc-cmdly.*`                                                 |
| `amc-expose-interop-test`    | `amc-expose.*` (中间函数、manifest 文件及绑定代码)            |
| `amc-e2e-test`               | `amc_e2e_*` 文件                                              |
| `amc-core-test`              | `amc_cache_test_*`, `amc_symbol_test_store`                   |

这些目录是刻意保留的，运行结束后不会被自动清除，因此请在检查完毕后及时清理。

此设置仅适用于在 `ctest` 中注册的测试套件（CMake 会为它们注入 `KEEP_ARTIFACTS=1`）。而 `tools/` 脚本并未被注册，它们拥有自己的保留设置选项（`--keep`、`--keep-artifacts`、`KEEP_ARTIFACTS=1`），详情请参见下一节。

## 工具脚本 (`tools/`)

这些脚本**未在 `ctest` 中注册**，需要手动运行。`run_test.py` 会运行完整的 ABIX CTest 测试套件；而 `--catch2` 仅运行汇总后的 `test_all` 烟雾测试。AMC 工具链相关脚本均存放在 AMC 代码仓库中。

### 构建与代码生成辅助脚本

| 脚本名称              | 功能描述                                                                                                                                                                                                                                                                  | 用途                                                                                                                                                                                                        | 预期输出                                                                                                                                  |
| --------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- |
| `run.py`              | 配置并构建 CMake 项目，随后将任务委托给 `build_variants.py`，最后根据需求运行 CTest 测试套件以及 `bench_all` 中指定的 `build/<type>/bin/` 脚本                                                                                                                            | 提供一套命令来完成常规的“构建 -> 变体生成 -> 测试 -> 基准测试”流程                                                                                                                                          | `== Build complete ==` -> `== Running variant build: ... ==` -> `== Running tests ==`（CTest 测试通过） -> `== Running benchmarks ==`     |
| `build_variants.py`   | 使用 `g++` (`tool_x`) / `clang++` (`tool_y`) 将插件 DLL 的不同变体编译为 `build/<type>/bin/variants/<tag>/` 格式；在 Windows 环境下，结合 `--with-msvc` 还会通过 `cl.exe`（带有 `msvc_x64` 标签）生成 `version_dll` / `resource_dll` / `interface_dll` / `owner_dll` 文件 | 将“跨编译器/跨 CRT”配置转化为实际可执行的成果，这些成果正是 `2.cross_compiler_variant`、`12.socket_resource_lifecycle`、`13.cross_crt_msvc_resource` 和 `13b.…across a cross-CRT MSVC DLL` 脚本所处理的对象 | 每个 DLL 对应 `== [<tag>] <compiler> ==` 加 `Generated: <path>` 的输出，最终生成 `== Variant build complete ==`；前提是主构建步骤已经完成 |
| `gen_hotcache_dll.py` | 生成 `dlls/hotcache_dll.cpp`（通过 `SKL_ABIX_DEFINE_TABLE` 注册了 1000 个普通导出项以及 20 个高频导出项）                                                                                                                                                                 | 为 `SKL_ABIX_HASH_THRESHOLD` 及之后的表格提供稳定的示例数据，无需手动编写                                                                                                                                   | `generated .../dlls/hotcache_dll.cpp: 1000 regular + 20 hot functions`。该脚本为代码生成工具，不会输出测试结果                            |

```bash
python tools/run.py                          # build + tests + benchmarks
python tools/run.py --build-only             # build only (delegates to run_build.py)
python tools/run_build.py --clean            # build stage alone, clean first
python tools/run.py --with-msvc --vs-path "C:/Program Files/Microsoft Visual Studio/2022/Community"
python tools/build_variants.py --with-msvc   # rebuild the cross-compiler/MSVC variants alone
```

`run.py` 会通过 `--build-only` / `--test-only` / `--bench-only` / `--build-test` / `--build-bench` 选择特定阶段，并将剩余的标志位传递给对应阶段的脚本（`run_build.py`、`run_test.py`、`run_bench.py`）。构建相关选项包括：`--clean`、`--build-type`、`--generator`、`--with-dev`、`--skip-variants`、`--skip-hotcache`；`--cmake-env KEY=VALUE` 和 `--cmake-var KEY=VALUE` 具有可重复执行性，可将环境变量传递给 CMake 的 configure/build 过程，同时 `-DKEY=VALUE` 会缓存相关变量。测试阶段会运行完整的 ABIX CTest 测试套件；若需快速进行 `test_all` 烟雾测试，则可使用 `run_test.py --catch2`。AMC 的测试层级均在 AMC 代码仓库中运行。基准测试阶段则委托给 `run_bench.py`（每个功能族对应一个进程），其参数由 `--bench-repetitions`、`--bench-out` 和 `--bench-min-time` 调整；`--bench-raw` 可恢复为旧式的单进程 `bench_all` 运行模式。该阶段用于运行汇总后的可执行文件，因此**不能**替代 `ctest`。

### 测试与验证

| 脚本名称       | 功能描述                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      | 用途                                                                                                                                                                                                                                                | 预期结果                                                                                                              |
| -------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- | ------ | --------- | ------- | ------- | --- | ------------------------------------------ |
| `run_test.py`  | 运行 `ctest --test-dir build/<type>`，即完整的 ABIX 测试套件：包括按 `test/` 下的模块分类组织的汇总后的 `test_all` 可执行文件，以及编译时生成的各类变体（`rcu_stats_test`、`logging_single_thread_test`，可选 Quill 版本）。而 `--catch2` 仅运行 `test_all`。AMC 的元数据、引导程序、MCP 以及互操作相关脚本均存放在 AMC 代码仓库中，并已在其 CTest 测试套件中完成注册                                                                                                                                                                         | 输出 ABIX 端的测试结果，并针对每个测试案例提供详细报告                                                                                                                                                                                              | CTest 测试通过（在当前项目结构下为 `203/203`）；若存在未完成的构建，则会输出 `Build first: python tools/run_build.py` |
| `run_bench.py` | 在独立的进程内运行每个基准测试**功能族**，并汇总相关结果（`mean`/`stddev`）；`--list` 会显示原本应该运行的内容。该脚本通过 `--benchmark_list_tests` 在 `bench_all` 中查找所有功能族，且所有的 Google Benchmark 测试套件都会被链接到 `bench_all` 中，因此默认情况下不会运行独立的可执行文件；可通过显式过滤器缩小测试范围；它会提前读取 `cpu0` 中的 CPU 频率调节策略，当 CPU 调频处于激活状态时会输出对应的修复命令，同时 `--pin`（默认为 `auto`）会限制每个子进程仅使用最高频率的核芯（`--pin off` 可禁用此功能，`--pin 0-7` 可显式指定核芯） | EBR/RCU 类型的功能族会共享整个进程的 `rcu::Domain` 资源，因此在其他功能族测试完成后才运行的功能族，其测试速度会慢数倍（`BM_EBR_SyncPhase/1T` 的时间跨度约为 6 纳秒至 1 微秒）；只有将它们隔离开来，才能实现不同功能族及不同机器之间的测试结果可比性 | 先输出每个功能族的 `N benchmarks -> <json>` 结果，随后给出 `                                                          | family | benchmark | threads | mean ns | sd  | ` 格式的表格；每个功能族对应一个 JSON 文件 |

```bash
python tools/run_test.py                                   # full ABIX CTest suite
python tools/run_test.py --catch2                          # quick test_all smoke
python tools/run_test.py --build-dir build/Debug           # non-default build
```

AMC 端的测试层级及分析脚本均存放在 AMC 代码仓库中：

```bash
ctest --test-dir <amc-build> -R amc-elf-pe-metadata-test --output-on-failure
ctest --test-dir <amc-build> -R amc-bootstrap-test --output-on-failure
python3 path/to/AMC/tests/cli/mcp_compat_test.py --host host.abix --plugin plugin.abix
python3 path/to/AMC/scripts/abix_token_cost.py --abix module.abix --source a.hpp b.hpp
```

### 调试器集成

| 文件名称        | 功能描述                                                                                                               | 用途                                                                                                                                                                    | 预期输出                                                                                                           |
| --------------- | ---------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| `lldb_abix.cpp` | 由 CMake 目标 `abix-lldb` 构建的本地插件（在找到 LLDB 头文件及库文件时生成），可产生 `build/<type>/bin/abix_lldb` 文件 | 通过调试器从已加载的二进制文件中查询嵌入的 `.abix.metadata` 数据（通过 `abix info` / `type` / `function` / `verify` / `check` 实现），解析与查询任务则委托给 `amc` 处理 | 在 LLDB 会话中首先输出 `plugin load build/Release/bin/abix_lldb`，随后输出 `abix …`；若未找到 LLDB，则跳过该目标   |
| `lldb_abix.py`  | 以脚本形式实现相同的命令                                                                                               | 作为本地插件的替代方案，适用于没有 LLDB C++ 工具链的环境                                                                                                                | 先输出 `command script import tools/lldb_abix.py`，随后输出 `abix …`；若 `amc` 不在系统路径中，则需设置 `ABIX_AMC` |

这两种方案均遵循“LLDB 不会生成第二个 `.abix`/ELF 解析器”的原则。`tools/__pycache__/` 仅是 Python 的缓存目录，并非脚本文件。

## 清理器与平台相关说明

- **清理器** — 调试版本支持 `-DSANITIZER=asan` / `-DSANITIZER=tsan`（仅限 Linux/macOS，Windows 上已禁用）。可在 TSan 环境下运行并发测试套件（`interface_module_test`、`concurrency_test`），以检测数据竞争问题。
- **Windows** — 需使用 MSYS2 UCRT64（GCC 或 Clang）。测试为 `*.exe`，并在 `build/<type>/bin` 指定的工作目录下运行，这样插件（`*.dll`）以及分阶段的跨工具链版本（`bin/variants/...`）才能被正确加载。若需覆盖跨 CRT 场景，则需使用 `tools/build_variants.py --with-msvc`（用于构建 MSVC `*_dll` 版本）；随后再运行 `13.cross_crt_msvc_resource` 和 `13b.owner and interface across a cross-CRT MSVC DLL`，而非直接跳过。
- **仅适用于 ELF/Mach-O 的步骤**（`readelf`/`objdump`/`otool`、LLDB、`dlopen` shims）在 Windows 上会被跳过，而在 Linux/macOS 上则会执行。

## 读取故障信息

- 使用 `--output-on-failure` 重新运行单层测试，或直接运行脚本/可执行文件（参见 [构建与运行](#build-and-run) 相关命令）。
- 各层级的顺序设计旨在让故障定位到特定层级：`amc-core-test`（核心层）→ `amc-e2e-test`（IR 往返处理层）→ `amc-feature-test`（解析/IR/绑定/复用/前后端处理层）→ `amc-interop-test`（跨语言层）→ `amc-integration-test`（CLI 层）。
- 出现 `[SKIP]` 状态并非偶然，它表示该层级对应的可选工具链缺失。需安装相关工具链（`rustc`、`zig`、`lldb`）才能对该层级进行测试。
