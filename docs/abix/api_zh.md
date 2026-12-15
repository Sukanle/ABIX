# ABIX API 参考文档

<p align="center">
  中文 · <a href="api.md">English</a>
</p>

<details>

<summary>目录</summary>

- [架构概览](#架构概览)
- [可组合的 loader 与 contract（v0.6.0）](#可组合的-loader-与-contractv060)
- [ABI 元数据运行时与 AMC](#abi-元数据运行时与-amc)
- [1. `SKL/ABIX/Util/Config.h` — 平台检测与核心枚举](#1-abixutilconfigh--平台检测与核心枚举)
- [2. `SKL/ABIX/Runtime/Type.h` — 核心类型](#2-abixruntimetypeh--核心类型)
- [3. `SKL/ABIX/DLL/Export.h` — 注册宏](#3-abixdllexporth--注册宏)
- [4. `SKL/ABIX/DLL/Object.h` — DLL 模块包装器](#4-abixdllobjecth--dll-模块包装器)
- [5. `SKL/ABIX/DLL/Function.h` — 类型化函数句柄](#5-abixdllfunctionh--类型化函数句柄)
- [6. `SKL/ABIX/DLL/FnSig.h` — 编译期签名哈希](#6-abixdllfnsigh--编译期签名哈希)
- [7. `SKL/ABIX/Runtime/TypeSig.h` — 类型签名哈希](#7-abixruntimetypesigh--类型签名哈希)
- [8. `SKL/ABIX/Runtime/Search.h` — 表查找函数](#8-abixruntimesearchh--表查找函数)
- [9. `SKL/ABIX/Runtime/Closure.h` — 跨边界闭包](#9-abixruntimeclosureh--跨边界闭包)
- [10. 智能指针（`SKL/ABIX/DLL/DLLPtr.h`）](#10-智能指针abixdlldllptrh)
- [11. `SKL/ABIX/Bridge/Refl.h` — 动态反射集成](#11-abixbridgereflh--动态反射集成)
- [12. `SKL/ABIX/Error/` — 错误身份](#12-abixerror--错误身份)
- [13. 完整使用示例](#13-完整使用示例)

</details>

本文档涵盖 ABIX 跨 DLL 函数调用库（`SKL/ABIX/`）。

## 架构概览

```mermaid
flowchart TB

    A["注册层<br/>Compile Time"]

    B["ABI 描述层<br/>ABI Metadata"]

    C["动态加载层<br/>Runtime"]

    D["调用封装层<br/>C++ Wrapper"]

    A --> B --> C --> D

    A --- A1["注册宏<br/>SKL_ABIX_DEFINE_TABLE<br/>SKL_ABIX_ENTRY"]

    A --- A2["模板生成<br/>constexpr 哈希<br/>函数签名"]

    B --- B1["table（POD 导出表）"]

    B --- B2["entry[ ]<br/>名称 / 签名 / 版本<br/>函数指针 / 哈希"]

    B --- B3["magic<br/>format_version"]

    C --- C1["dll::Object"]

    C --- C2["load / unload<br/>reload / ref_count"]

    C --- C3["abi_get_table()<br/>符号解析"]

    D --- D1["dll::Function&lt;Sig,CC&gt;"]

    D --- D2["runtime::Closure&lt;R(Args...)&gt;"]

    D --- D3["*_dll_ptr<br/>智能指针体系"]
```

## 可组合的 loader 与 contract（v0.6.0）

v0.6.0 把 loader 栈拆开：宿主只想调用 `dlopen + dlsym` 时，不再被迫链接 ABIX 的私有 runtime。

| 包                    | 提供                                                                                       | 不依赖                                             |
| --------------------- | ------------------------------------------------------------------------------------------ | -------------------------------------------------- |
| `abix.loader`         | `loader::Module`、`loader::Options`、`loader::AllocatorOps`                                | RCU 状态、ABIX 表、MICS                            |
| `abix.proxy`          | `contract::View`、`NullContract`、`find_expected`、`InterfaceRef` / `Proxy`、`DomainProxy` | OS loader、RCU 状态                                |
| `abix.lifetime`       | `RcuSlot`、`RwLockSlot`、`RefCountSlot`、`UnsafeSlot`                                      | RCU 状态/表/OS loader；`RcuSlot` 链接 `abix.state` |
| `abix.wasm`           | `CABI/WASM/ABI.h`、`CABI/WASM/Codec.h`、`CABI/WASM/Contract.h`                             | runtime、MICS、OS loader、ABIX 表                  |
| `abix.dll`            | `dll::Object`、`dll::Function`、RCU 生命周期                                               | —                                                  |
| `abix.state`          | allocator 与 RCU 域（`libstate.so`）                                                       | OS loader、ABIX 表                                 |
| `abix.runtime-capi`   | hash-index build/lookup 与 slot pool（`libruntime-capi.so`）                               | C++ 转发层                                         |
| `abix.interface-capi` | interface catalog、module lease、discovery（`libinterface-capi.so`）                       | C++ 转发层                                         |
| `abix.binary-capi`    | ELF / Mach-O / PE parser（`libbinary-capi.so`）                                            | C++ binary model                                   |
| `abix.abix`           | dll、runtime、interface、proxy 的伞包                                                      | —                                                  |

`loader::Module` 持有一个 OS 模块引用，复制路径用于诊断；默认使用 malloc/free，调用方可以注入 `AllocatorOps`。它等价于 boost::dll 层：**不承诺** reload 安全，`close()` 后符号失效。

`contract::View` 借用 `runtime::Table`，执行与 `runtime::find_linear` 相同的线性 name/hash/signature/version 查找。它刻意不 include `Runtime/Search.h`（因此也不会拉入 `Util/Mem.h` 或 runtime 支持库）。运行时仍然提供 `HashIndex` / `find_index`；build/lookup 算法已编译进 `libruntime-capi`，通过 `CABI/Search.h` 供大表使用。

`ABIX::lifetime` 为每个 slot 发布一个对象，并显式选择策略。`RcuSlot`（`Lifetime/Rcu.h`）等待真正的 grace period，链接时需要 RCU domain，使用 `ABIX::lifetime_rcu`。`RwLockSlot`（`Lifetime/RwLock.h`）使用共享/独占锁，读者之间不串行，writer 等待。`RefCountSlot`（`Lifetime/RefCount.h`）在调用活跃时返回 `busy`，不等待。`UnsafeSlot`（`Lifetime/None.h`）没有保护，命名即提示风险。只有 `RcuSlot` 是 `ABIX::dll` 的默认路径。

`ABIX::wasm` 是 header-only WASM profile 表面。`CABI/WASM/ABI.h` 携带 C 值形状与 `abix_wasm_check_contract`；`CABI/WASM/Codec.h` 编解码 canonical scalar、string、span、POD、handle、error、interface、event；`CABI/WASM/Contract.h` 在 canonical `.wasmcontract` body 上计算 `abix_wasm_contract_id`。它不链接 runtime 或 MICS。见 [`wasm-profile_zh.md`](wasm-profile_zh.md) 与 [`wasm-contract_zh.md`](wasm-contract_zh.md)。

```cpp
#include "SKL/ABIX/Contract/View.h"
#include "SKL/ABIX/DLL/Export.h"
#include "SKL/ABIX/DLL/FnSig.h"
#include "SKL/ABIX/Loader/Module.h"

auto module = skl::abix::loader::Module::open("plugin.so");
if (!module) return 1;

auto *getter =
    reinterpret_cast<const skl::abix::runtime::Table *(*)(void)>(module->symbol(SKL_ABIX_TABLE_GETTER));
const auto *table = getter ? getter() : nullptr;
const auto view = skl::abix::contract::View::from_table(table);

skl::abix::runtime::index_t index = ~skl::abix::runtime::index_t{0};
if (view.find("add", skl::abix::dll::FnSig<int(int, int)>::value, 0, index)
    == skl::abix::contract::LookupResult::ok) {
    auto *fn = reinterpret_cast<int (*)(int, int)>(view.entry(index)->fnptr);
    return fn(1, 2);
}
```

现有 `dll::Object` API 不变；内部已改为通过 `loader::Module` 加载，并通过同一 OS 层解析 raw 符号。

## ABI 元数据运行时与 AMC

下文的 POD DLL 导出表仍是 ABIX 的公共调用 ABI。AMC 元数据与该表分离：它将选定的原生 C++ ABI 接口描述为 `.abix` artifact，并可将 record 投影为 C++17 `constexpr` descriptor。artifact 包含 type/layout、field、function、symbol、hash、compatibility 和 map 数据；wire format 见 [`.abix` 格式说明](abix.md)。

### 构建、检查与比较 artifact

```sh
amc build -c package.abic.toml -B build
amc validate build/build/package.abix
amc inspect build/build/package.abix
amc generate build/build/package.abix -l cpp -o package_metadata.hpp
amc diff old.abix new.abix -o compatibility.abix
amc compatibility old.abix new.abix
amc-dump diff old.abix new.abix
amc-dump diff old.abix new.abix --json compatibility.json
```

`amc diff` 为 type 记录 identical、layout-compatible、map-compatible 或 incompatible。生成的 `MapPrivate<A, B>` 计划执行 copy/default 操作；整数和浮点转换必须提供显式 native converter，绝不会静默重解释数值。

`amc-dump diff` 是面向人工/JSON 检查的对应命令：它复用 core 的 compatibility 计算而不写出 artifact，并同时打印两端 artifact identity、compatibility record 与 Map operation。普通 `amc-dump` 现已反映全部已定义的 `.abix` section，包括可选的 compatibility、map 和 map-operation section。

### `runtime::TypeRegistry`

头文件：`SKL/ABIX/Metadata/Descriptor.h`、`SKL/ABIX/Runtime/TypeRegistry.h`。

`ModuleDescriptor` 是一个 metadata module 的生成静态视图。`runtime::TypeRegistry<Capacity>::register_module()` 会先校验完整 module（包括 type 引用和重复 ID），随后从调用者视角原子地完成注册。Registry 同时保留 canonical 的 `model::TypeDesc`/`TypeLayout` 视图和生成 descriptor。注册以 `(TypeID, version)` 为键：同一 version 内重复的 `TypeID` 必须具有相同的 `LayoutHash`（Boundary #1）；而更新的 version 可以携带不同 layout，作为独立 entry 共存。

| API                                                                      | 结果                                                                       |
| ------------------------------------------------------------------------ | -------------------------------------------------------------------------- |
| `register_module(const ModuleDescriptor&)`                               | `runtime::RegisterStatus`；拒绝格式错误、重复、超容量或未解析引用的 module |
| `register_module(const ModuleDescriptor&, uint32_t version)`             | 按版本注册；同一 `TypeID` 可跨版本以不同 layout 共存                       |
| `find_by_id(TypeId)`                                                     | 生成的 `runtime::RegistryEntry`，或 `nullptr`；返回最新版本                |
| `find_type(TypeId, uint32_t version)`                                    | 精确匹配该 `(TypeID, version)` 的 entry，或 `nullptr`                      |
| `module_version(const ModuleDescriptor&)` / `parse_version(const char*)` | module version 字符串的前导十进制整数（`"2.1"` → `2`）                     |
| `type_of<T>()`                                                           | 由生成的 `TypeTraits<T>::type_id` 选中的 entry                             |
| `canonical()`                                                            | 底层有界 `metadata::TypeRegistry` 视图                                     |

`type_of<T>()` 只对生成头文件定义了 `TypeTraits<T>` 的类型可用，这是刻意设计。显式启用这些特化：

```cpp
#include "my_native_types.hpp"
#define AMC_GENERATED_DECLARE_NATIVE_TYPE_TRAITS
#include "package_metadata.hpp"

skl::abix::runtime::TypeRegistry<128> registry;
if (registry.register_module(amc_generated::amc_module) ==
    skl::abix::runtime::RegisterStatus::ok) {
    const auto *metadata = registry.type_of<my::NativeType>();
    // 注册成功后 metadata 非空。
}
```

ABIX Runtime 和 AMC core metadata 均有可重复的 self-description 测试。这是 metadata 自举，而非 C++ 编译器源码自举：AMC 的 C++ provider 仍依赖 Clang/LLVM 的语义分析。

## 1. `SKL/ABIX/Util/Config.h` — 平台检测与核心枚举

**命名空间：** `skl::abix`

### 平台宏

| 宏                      | 值                                   | 说明                                                                                                                           |
| ----------------------- | ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------ |
| `SKL_ABIX_WINDOWS`      | `1` 或 `0`                           | Windows 平台检测                                                                                                               |
| `SKL_ABIX_CALL_CDECL`   | `__cdecl` 或空                       | `__cdecl` 调用约定属性                                                                                                         |
| `SKL_ABIX_CALL_STDCALL` | `__stdcall` 或空                     | `__stdcall` 调用约定属性                                                                                                       |
| `SKL_ABIX_DLL_EXPORT`   | `__declspec(dllexport)` 或可见性属性 | provider 侧固定 C 模块入口（`abi_get_table`、`abix_module_query`、provider handle）的导出标记。ABIX 没有需要导入的共享核心库。 |
| `SKL_ABIX_MAGIC64`      | `0xFDFDFDFDFDFDFDFDULL`              | 控制块的魔数                                                                                                                   |

## 2. `SKL/ABIX/Runtime/Type.h` — 核心类型

**命名空间：** `skl::abix`

### 类型别名

| 符号          | 类型       | 说明                                 |
| ------------- | ---------- | ------------------------------------ |
| `sig_t`       | `uint64_t` | 函数签名哈希（FNV-1a 64 位）         |
| `name_hash_t` | `uint32_t` | 函数名哈希（FNV-1a 32 位）           |
| `version_t`   | `uint64_t` | 版本令牌（版本字符串的 FNV-1a 哈希） |
| `index_t`     | `uint32_t` | 表中条目索引                         |

### 常量

| 常量                            | 值             | 说明             |
| ------------------------------- | -------------- | ---------------- |
| `SKL_ABIX_TABLE_MAGIC`          | `0xAB1E7A81U`  | 表魔数，用于校验 |
| `SKL_ABIX_TABLE_FORMAT_VERSION` | `0.1.0` packed | 表格式版本       |
| `SKL_ABIX_ENTRY_HOT`            | `0x1ULL`       | 热点条目标志     |

### `runtime::Entry` — 函数表条目

```cpp
struct Entry {
    const char *name;       // 函数名称（以 '\0' 结尾的 C 字符串）
    sig_t sig;              // 编译期签名哈希
    version_t version;      // 版本令牌（0 = 无版本号）
    uintptr_t fnptr;        // 函数指针（uintptr_t 以保证可移植性）
    name_hash_t name_hash;  // 32 位 FNV-1a 名称哈希
    uint32_t flags;         // 位标志（SKL_ABIX_ENTRY_HOT = 0x1）
};
```

### `runtime::Table` — 导出表

```cpp
struct Table {
    uint32_t count;          // 条目数量
    uint32_t magic;          // 必须等于 SKL_ABIX_TABLE_MAGIC
    uint32_t format_version; // 必须等于 SKL_ABIX_TABLE_FORMAT_VERSION
    uint32_t reserved;       // 预留，供未来使用
    const Entry *entries;    // 指向条目数组的指针（count 个元素）
};
```

### `runtime::make_table()`

```cpp
template<size_t N>
inline const Table *make_table(const Entry (&arr)[N]) noexcept;
```

从编译期条目数组创建静态 `Table`。由 `SKL_ABIX_DEFINE_TABLE` 内部使用。

## 3. `SKL/ABIX/DLL/Export.h` — 注册宏

**命名空间：** `skl::abix`

### 导出表宏

| 宏                                                  | 说明                                                                    |
| --------------------------------------------------- | ----------------------------------------------------------------------- |
| `SKL_ABIX_DEFINE_TABLE(...)`                        | 用逗号分隔的 `SKL_ABIX_ENTRY*` 宏列表定义导出表。生成 `abi_get_table()` |
| `SKL_ABIX_ENTRY(name, func)`                        | 以 `Cdecl` 调用约定和版本 `0` 注册函数                                  |
| `SKL_ABIX_ENTRY_CC(name, func, cctype)`             | 以指定调用约定（`Cdecl` 或 `Stdcall`）注册函数                          |
| `SKL_ABIX_ENTRY_FULL(name, func, cctype, ver, flg)` | 以全部参数注册函数：调用约定、版本和标志                                |
| `SKL_ABIX_VERSION("1.0")`                           | 从版本字符串创建版本令牌（FNV-1a 哈希）                                 |

### 调用约定选择器

| 宏                         | 展开为                          |
| -------------------------- | ------------------------------- |
| `SKL_ABIX_CCPICK(Cdecl)`   | `::skl::abix::cc::tag::Cdecl`   |
| `SKL_ABIX_CCPICK(Stdcall)` | `::skl::abix::cc::tag::Stdcall` |

### 内存分配

ABIX 的所有内部分配都经过 `SKL/ABIX/CABI/Allocator.h` 中的进程级 `abix_allocator` 表。默认路径委托给 MICS 的对齐 malloc/free policy；安装表后仍保留 ABIX 自己的 set-once 与临时分配语义。宿主必须在第一次 ABIX 分配之前调用 `abix_allocator_set()` 安装自己的表；之后路径被冻结，避免 free 跨 allocator。

| ABI 函数                                      | 说明                                                                  |
| --------------------------------------------- | --------------------------------------------------------------------- |
| `abix_allocator_set(table)`                   | 仅设置一次：`OK`、`INVALID`、`ALREADY_SET`，或首次分配后的 `TOO_LATE` |
| `abix_allocator_get()`                        | 已安装的表，默认路径下返回 `nullptr`                                  |
| `abix_allocator_alloc(size, align)`           | 持久化分配，`mem::alloc` / `mem::create` 使用                         |
| `abix_allocator_free(ptr)`                    | 持久化释放                                                            |
| `abix_allocator_alloc_temporary(size, align)` | 临时分配；未安装临时对时回退到持久化对                                |
| `abix_allocator_free_temporary(ptr)`          | 临时释放，回退规则相同                                                |

`abix_allocator` 包含 `abi_version`、`struct_size`、`context`、`allocate`、`deallocate`，以及可选的 `temporary_context`、`allocate_temporary`、`deallocate_temporary`。临时对可选；为空时临时路径调用持久化实现。`temporary_context == nullptr` 表示使用 `context`。对齐、线程安全以及两个 context 的生命周期由适配方负责。

ABIX 与 MICS 不维护两套竞争的内存域。ABIX 拥有进程级 allocator ABI，MICS 通过 `alloc_policy` 消费它。`SKL/ABIX/Bridge/MICSAllocator.h` 提供：

| 函数                                        | 说明                                                      |
| ------------------------------------------- | --------------------------------------------------------- |
| `bridge::mics_allocator_policy()`           | 由 `abix_allocator_alloc/free` 支撑的 MICS `alloc_policy` |
| `bridge::mics_temporary_allocator_policy()` | 同上，走临时分配对（未安装时回退到持久化对）              |

用于 MICS 容器与 `TypeStorage`：

```cpp
URefl::vector_builder<T> builder(skl::abix::bridge::mics_allocator_policy());
DRefl::TypeStorage storage =
    DRefl::TypeStorage::from_policy(skl::abix::bridge::mics_allocator_policy());
```

不要把 `abix_allocator` 直接别名成 `mics::util::alloc_policy`：前者有 set-once、C ABI 和临时分配语义，后者只是容器级注入点。

`SKL/ABIX/Util/Mem.h`（`skl::abix::mem`）中的 C++ helper：

| 函数                                                                 | 说明                          |
| -------------------------------------------------------------------- | ----------------------------- |
| `mem::alloc(n)` / `mem::alloc_aligned(n, align)`                     | 持久化分配                    |
| `mem::alloc_temporary(n)` / `mem::alloc_temporary_aligned(n, align)` | 临时分配                      |
| `mem::alloc_array(count, elem, align)`                               | 带溢出检查的持久化数组分配    |
| `mem::alloc_array_temporary(count, elem, align)`                     | 带溢出检查的临时数组分配      |
| `mem::create<T>(args...)` / `mem::destroy<T>(p)`                     | 在持久化路径上 placement 构造 |
| `mem::create_array<T>(n)` / `mem::destroy_array<T>(p, n)`            | `new T[n]` / `delete[]` 替代  |
| `mem::create_temporary<T>(args...)` / `mem::destroy_temporary<T>(p)` | 在临时路径上 placement 构造   |
| `mem::zalloc(n)`                                                     | 清零的持久化分配              |
| `mem::dealloc(p)` / `mem::dealloc_aligned(p)`                        | 持久化释放                    |
| `mem::dealloc_temporary(p)`                                          | 临时释放                      |

当前分类：

- 持久化：`Closure`、`Object::Control`/`Image`、`ModuleControl` 的 wait state、`SharedPtr`/`RefPtr` control block、hash-index slot buffer、永生 RCU domain、`OwnedText`（Function 名称 / Object 路径）。
- 临时：RCU `RetiredNode`（retire 队列，直到 grace period 回收）。

### 运行时 profile（`ABIX_RUNTIME_PROFILE=c`）

默认 profile 使用 C++ 标准同步类型；C profile 把它们从公共运行时头中移除：

```bash
cmake -S . -B build/freestanding -G Ninja \
  -DABIX_RUNTIME_PROFILE=c \
  -DBUILD_TESTING=ON \
  -DBUILD_BENCHMARKS=OFF
```

| 默认 profile                | C profile                                                            |
| --------------------------- | -------------------------------------------------------------------- |
| `std::mutex`                | `pthread_mutex_t` / `SRWLOCK`                                        |
| `std::condition_variable`   | `pthread_cond_t` / `CONDITION_VARIABLE`                              |
| `std::unordered_map`        | 固定 `ModuleTable` 数组（`SKL_ABIX_MODULE_TABLE_CAPACITY`，默认 64） |
| `std::chrono::milliseconds` | `wait_for_idle_ms(control, ms)`                                      |
| `std::this_thread::yield()` | `sched_yield()` / `SwitchToThread()`                                 |

`SKL/ABIX/Util/Sync.h` 是唯一选择实现的地方。`ModuleControl` 仍只保存运行时等待状态的指针，因此 profile 不改变调用方可见的结构布局。构建还会用 `-ffreestanding -fno-exceptions -fno-rtti -nostdlib++` 编译 `test/freestanding/profile_compile.cpp`（仅 OBJECT，不链接）；如果被移除的 STL 依赖重新进入运行时头，它会直接编译失败。

公共运行时头使用 `SKL/ABIX/Util/Atomic.h`（GCC/Clang `__atomic`、MSVC interlocked intrinsics）而不是 `std::atomic`；可选的 `BinaryImage` 头使用 MICS `vector` / `string_view` 与自持有的 `Text` 类型，而不是 `std::vector` / `std::string`。如果应用需要普通 `new`/`delete` 走 ABIX allocator，可以显式链接独立、仅静态的 `abix-new-bridge` 目标；强制部署要求见 [`new-bridge_zh.md`](new-bridge_zh.md)。

可运行 smoke 覆盖 lease acquire/release、idle 等待、ModuleTable reservation 和 manifest 校验：

```bash
cmake --build build/freestanding --target abix_freestanding_smoke
ctest --test-dir build/freestanding -R abix-freestanding-smoke --output-on-failure
```

smoke 可执行文件本身用 `-nostdlib++` 链接；运行时 DSO 仍需要 C++ TLS 析构支持，因为 RCU reader slot 是 `thread_local`。C profile 移除的是公共头里的 STL，不是 TLS ABI 要求。

Size 报告（Release，x86-64，当前主机）：

| 产物                 | default text | C text | default total | C total |
| -------------------- | -----------: | -----: | ------------: | ------: |
| `libstate.so`        |            — |      — |             — |       — |
| `libruntime-capi.so` |            — |      — |             — |       — |

当前 mcpp 工作区在 CI 中跟踪 freestanding size 与 ABI closure；旧的 CMake size probe 属于 v0.6.0 线。

## 4. `SKL/ABIX/DLL/Object.h` — DLL 模块包装器

**命名空间：** `skl::abix`

### `dll::CallError` 枚举

| 值                     | 说明                                                                                  |
| ---------------------- | ------------------------------------------------------------------------------------- |
| `none`                 | 无错误                                                                                |
| `not_loaded`           | DLL 未加载                                                                            |
| `not_found`            | 导出表中未找到函数名，或 raw 符号不存在                                               |
| `sig_mismatch`         | 签名哈希不匹配                                                                        |
| `version_mismatch`     | 版本令牌不匹配                                                                        |
| `stale_handle`         | 存在活跃句柄引用模块时无法卸载                                                        |
| `table_changed`        | 句柄解析后表内容已变更                                                                |
| `invalid`              | 无效句柄或损坏的闭包                                                                  |
| `load_failed`          | DLL 加载失败（文件缺失、表损坏等）                                                    |
| `unloading`            | DLL 正在卸载中（RCU 宽限期）                                                          |
| `lock_timeout`         | 未能在配置的回收超时内取得 Control 写锁（仅在 `set_reclaim_timeout_ms()` 非零时可能） |
| `runtime_unavailable`  | 无法取得读者槽位：进程读者表已满，或本镜像的 RCU 布局与 `libstate` 不一致。调用未发生 |
| `loader_missing`       | `LoadOptions::loader_id` 非零，但没有注册对应 backend；不回退 `dlopen`                |
| `loader_abi_mismatch`  | 注入的 backend/resolver/integrity 记录 `abi_version` 错误或 `struct_size` 过小        |
| `metadata_unavailable` | backend 没有可读的 ABIX metadata region                                               |
| `image_invalid`        | 自定义 backend 返回不可用镜像，或其 map/初始化步骤失败                                |
| `resolver_missing`     | 自定义镜像没有 resolver，backend 也没有 `symbol` 回调                                 |
| `integrity_failed`     | artifact 摘要或签名校验失败                                                           |

### 显式错误上报

不存在 TLS 错误槽。失败一律通过返回值/`CallError`/`Status` 报告；恢复性调用使用 `Function::try_call()`：

```cpp
const Status loaded = lib.load(path);
if (!loaded) {
    // loaded 给出原因；lib 保持原状
}

const Status reloaded = lib.reload(path);
if (!reloaded) {
    // reloaded == load_failed；之前的 image 仍然加载
}

const Status unloaded = lib.unload();
if (!unloaded) {
    // 仍有 Function / RawFunction 句柄存活时 unloaded == stale_handle
}
```

`dll::Function::try_resolve()` 是对应的符号解析显式形式。`call(args...)` 是带检查的调用：非 void 形式返回 `StatusOr<R>`，void 形式返回 `Status`，因此失败绝不会与合法的 `0`/`nullptr` 结果混淆。需要输出引用时用 `try_call(out, args...)`，或在 Interface 边界使用带 `InterfaceStatus` 的 checked 路径。

### `dll::Object`

| 方法                         | 返回值                       | 说明                                                                                                                                                                        |
| ---------------------------- | ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `load(path, options = {})`   | `Status`                     | 加载 DLL/SO，按 `LoadOptions::mode` 解析 `abi_get_table()`，校验魔数/版本并建索引——**全程不持锁**，最后在写锁下发布 image。加载失败时**保留**原 image（与 `reload()` 一致） |
| `unload()`                   | `Status`                     | 标记卸载 → 等待 RCU 读者 → 若 `ref_count() == 0` 则卸载；若有活跃 `Function` / `RawFunction` 句柄则返回 `stale_handle`。`nodelete` 只释放引用，镜像保持 mapped              |
| `force_unload()`             | `void`                       | 无条件卸载，忽略引用计数（绕过 RCU，调用者需保证无并发读者）                                                                                                                |
| `reload(path)`               | `Status`                     | 用当前 options 在锁外加载新模块并建索引，原子换入，再退休旧 image（受 EBR 保护，**不是** `force_unload()` + `load(path)`）。raw 对象保持 raw                                |
| `reload(path, options)`      | `Status`                     | 用显式 options 重载；成功后成为后续 `reload(path)` 继承的值                                                                                                                 |
| `is_loaded()`                | `bool`                       | 模块当前是否已加载且未处于卸载中                                                                                                                                            |
| `load_mode()`                | `LoadMode`                   | 当前 image 的实际模式（`automatic` 会解析为 `contract` 或 `raw`）                                                                                                           |
| `is_degraded()`              | `bool`                       | 仅当 `automatic` 因无表回退到 raw 时为 true                                                                                                                                 |
| `get_table()`                | `const runtime::Table*`      | 获取已校验的导出表指针；raw 模式下为 `nullptr`                                                                                                                              |
| `module()`                   | `module_handle`              | 原始操作系统模块句柄（Windows 上为 `HMODULE`，POSIX 上为 `void*`）                                                                                                          |
| `find_symbol(name)`          | `void*`                      | 无类型、无保护的 OS 符号查找（固定入口，如 `abi_get_table`）；不走名字+sig 表，也不持保护：只在模块驻留期间有效，reload 后必须重新解析                                      |
| `resolve_raw<Sig>(name)`     | `StatusOr<RawFunction<Sig>>` | 在 RCU 读段内做类型化 raw 查找；不校验签名/版本/布局；句柄持有 Control，reload 后返回 `table_changed`                                                                       |
| `ref_count()`                | `uint32_t`                   | 当前活跃 `Function` / `RawFunction` 等句柄数量（共享 Control 的强引用数）                                                                                                   |
| `enter_read()`               | `const runtime::Table*`      | 进入 RCU 读侧临界区（委托至全局 `rcu::Domain`），返回已验证的导出表指针；若模块未加载或已僵尸则返回 `nullptr` 并设置 `dll::CallError::unloading`                            |
| `exit_read()`                | `void`                       | 退出 RCU 读侧临界区（委托至全局 `rcu::Domain`）                                                                                                                             |
| `set_reclaim_timeout_ms(ms)` | `void`                       | 给"等待被换出 image 的宽限期"设上限；该值是**时长**，每个操作现算 deadline，0 = 无界。见"给回收等待设上限"                                                                  |
| `reclaim_timeout_ms()`       | `uint64_t`                   | 当前配置的时长                                                                                                                                                              |
| `reclaim_outcome()`          | `ReclaimOutcome`             | 最近一次操作中被换出 image 的处置结果                                                                                                                                       |

**写锁覆盖范围。** `load`/`reload`/`unload` 只在**镜像交换**期间持有每 `Object` 的 Control 写锁：加载模块、建索引、等待被换出 image 的宽限期都在锁外（image 在解锁之后才退休）。这样"等待该锁"从 O(加载 + 建索引 + 宽限期) 降为 O(一次交换)。`set_reclaim_timeout_ms()` 非零时，该时长**同样约束取锁**，超时以 `CallError::lock_timeout` 上报且不改动任何状态；默认（0）与以前一样无限等待。

**加载模式。** `LoadMode` 决定契约边界，`LoadOptions` 同时携带平台加载标志。默认仍是历史上的 contract-only、`NOW | LOCAL`，因此 raw 必须显式开启。

```cpp
enum class LoadMode : uint8_t { contract = 0, raw = 1, automatic = 2 };

struct LoadOptions {
    // 可扩展布局：头部在前，0.7.0 loader 字段随后。
    uint32_t abi_version = ABIX_LOAD_OPTIONS_VERSION;   // 0.1.0
    uint32_t struct_size = 0;                           // 由 Object 填为 sizeof(LoadOptions)
    LoadMode mode = LoadMode::contract;
    bool lazy = false;       // POSIX RTLD_LAZY；Windows 无操作（/DELAYLOAD 是链接期）
    bool global = false;     // POSIX RTLD_GLOBAL；Windows 无操作
    bool nodelete = false;   // POSIX RTLD_NODELETE；Windows 固定模块
    uint32_t loader_id = 0;  // 0 = 内置 OS loader；否则为 registry id
    uint32_t reserved0 = 0;
    uintptr_t resolver = 0;  // 自定义 backend 的可选 abix_symbol_resolver*
    uintptr_t integrity = 0; // 自定义 backend 的可选 abix_integrity_provider*
    uint64_t reserved1 = 0;
};
```

- `contract` 要求合法 ABIX 表：getter 缺失、表为空或 magic/version 错误都返回 `load_failed`。
- `raw` 完全不调用表 getter，即使模块导出了它；`get_table()` 为 `nullptr`。
- `automatic` 有合法表时走 contract；getter 缺失时回退 raw 并令 `is_degraded() == true`。**表存在但损坏仍是硬失败**，不会把坏契约当成"无契约"。
- `reload(path)` 继承 `Control` 上保存的规范 options 快照；`reload(path, options)` 替换它。`load_options()` 返回该快照。
- 未知 `abi_version`、小于本库布局的 `struct_size`、越界的 `mode` 都以 `CallError::invalid` fail-closed，且不发布任何 image。
- `loader_id == 0` 选择内置 OS loader。非零 id 在进程 loader registry 中查找；未知 id 返回 `loader_missing`，绝不回退 `dlopen`。
- 自定义 backend 下，`resolver` / `integrity` 是可选直连指针，指向 `abix_symbol_resolver` / `abix_integrity_provider`。resolver 优先于 backend 的可选 `symbol`；任一记录的 `abi_version`/`struct_size` 不匹配都以 `loader_abi_mismatch` 失败。
- `loader_id == 0` 时设置 `resolver` 或 `integrity` 是配置错误（`invalid`）：内置 OS loader 已使用 `DlResolver`，且没有注入的签名信封。
- `nodelete` 的语义是"释放引用但保持镜像 mapped"，不是泄漏：`unload()` 成功，但 OS 镜像固定到进程结束。

**raw 模式。** `resolve_raw<Sig>(name)` 是 `dll::Function` 在无 ABIX 表模块上的类型化、带生命周期检查的对应物。`dlsym`/`GetProcAddress` 只保证名字，签名、版本与布局由调用方负责。句柄和 `Function` 一样持有 `SharedPtr<Control>`，因此存活期间 `unload()` 会被拒绝；reload 后旧句柄返回 `table_changed`。`Function::raw()` 返回 `RawPointer<Fn>`（指针 + image 快照，不可调用）；`RawFunction` 才是可调用句柄。

```cpp
dll::Object lib;
dll::LoadOptions options;
options.mode = dll::LoadMode::raw;
if (!lib.load("plain_plugin.so", options)) return;

auto add = lib.resolve_raw<int(int, int)>("raw_add");
if (!add) return;                    // not_loaded / not_found / runtime_unavailable
auto result = add->call(2, 3);       // StatusOr<int>；不做签名校验
```

**使用示例：**

```cpp
dll::Object lib;
if (lib.load("my_plugin.dll")) {
    const runtime::Table *t = lib.get_table();
    // 使用表...
    lib.unload();  // 仅当无活跃句柄且无活跃读者时成功
}
```

### RCU 非阻塞卸载

ABIX 使用全局 **`rcu::DomainProxy`**（基于 Epoch-Based Reclamation）实现线程安全 DLL 卸载。`dll::Object` 通过 `rcu::DomainProxy::process()` 委托所有读写操作，自身不再维护独立的读者计数器。

**架构：**

| 角色 | 操作                                      | 说明                                                   |
| ---- | ----------------------------------------- | ------------------------------------------------------ |
| 读者 | `enter_read()` → `rcu::Domain::enter()`   | 记录当前全局 epoch，无锁、无竞争                       |
| 读者 | `exit_read()` → `rcu::Domain::exit()`     | 标记本线程为静止态（epoch=0）                          |
| 写者 | `unload()` → `retire()` + `synchronize()` | 将旧 image 推入 retired 列表 → 等待所有读者通过 → 回收 |
| 写者 | `reload()` → `retire()` + `synchronize()` | 原子交换新旧 image，旧 image 异步回收                  |

**设计要点：**

- **全局 EBR 域**：所有 `dll::Object` 实例共享同一个 `rcu::Domain` 单例，epoch 推进对所有模块生效。
- **线程局部状态**：每个线程首次调用 `enter()` 时自动注册，`exit()` 仅写本地 cache-line，无竞争。
- **Retire 批量化**：`retire()` 在本地累积 64 个对象后才发布到全局列表，减少锁竞争。
- **零 `<atomic>` 依赖**：原子操作使用编译器内建函数，避免跨 STL 实现的 ABI 兼容性问题。
- **`force_unload` 绕过宽限期**：它立即摘除并释放 image，因此调用者必须自行保证无并发读者。`unload()` 与 `reload()` **不走这条捷径**：它们把旧 image 推入 retired 列表，由域在读者通过后回收。

**使用示例：**

```cpp
// 线程 1：读者
auto add = dll::Function<int(int, int)>(lib, "add");
auto result = add.call(2, 3);  // call() 自动调用 enter_read/exit_read

// 线程 2：卸载者
lib.unload();  // retire 旧 image → synchronize → 回收
```

### 谁保证有效性

宽限期保护的是**调用**：`dll::Function::call()` 在整个调用期间持有读侧临界区，并按当前 image 复核缓存条目，因此 reload 永远不会让它调进已退休的模块。它**不**保护从模块里拷出来的裸指针——没有任何东西把那个指针绑到活着的 image 上：

| 触达模块代码的方式               | 调用期间的保护                                        | 跨 reload 靠什么保持有效                                    |
| -------------------------------- | ----------------------------------------------------- | ----------------------------------------------------------- |
| `dll::Function::call()`          | 读侧临界区 + 每次调用复核条目                         | `dll::Function` 句柄（且只要句柄存活，`unload()` 会被拒绝） |
| `dll::Function::raw()`           | 无                                                    | 无：reload 后必须重新解析                                   |
| `Object::find_symbol(name)`      | 无                                                    | 无：reload 后必须重新解析                                   |
| `Object::resolve_raw<Sig>(name)` | 读侧临界区 + 绑定 image 身份                          | `RawFunction` 句柄（只要句柄存活，`unload()` 会被拒绝）     |
| `runtime::Closure`（闭包）       | 无                                                    | 无：需要调用者自己保证模块不被卸载                          |
| `UniqueInterfaceProxy::call`     | 自带 **lease** 模型（`ModuleControl`、`pin`/`unpin`） | lease：只要调用者持有 lease，绑定就一直有效                 |

因此：**如果调用目标要跨越 reload，请持有句柄或 lease，而不是指针。**

### 宽限期与回收延迟

宽限期在 `while (!readers_passed(old_epoch)) {}` 中等待，直到所有读者离开临界区。**默认无界**，因此停留在临界区里的读者（卡住的调用、`enter_read()` 后忘了 `exit_read()`、把临界区跨在阻塞点上）会让 `unload()` 与 `reload()` **一直阻塞到它离开为止**；`force_unload()` 是逃生口，且要求调用者已自行排除读者。`dll::Object` 可以给这个等待**设上限**（见下节"给回收等待设上限"），把阻塞变成一次可上报的延迟回收，而**不会**提前卸载任何东西。

在此之上没有自动策略：**不会**因为超时而强制卸载（超时不是"没有读者在里面"的证明），ABIX 也不接受来自宿主的帧/时钟输入。此前的 `TimeoutConfig` / `TimeoutPolicy` / 饥饿防护配置面已在 0.x 阶段删除，而不是保留成一组"承诺了行为却并不存在"的接口。

**读侧契约。** 读侧临界区必须在**所有路径**上配平：

- `dll::Function::call()` 用 `rcu::LockGuard` 持有临界区，所有返回路径都会释放。被调方仍**不得让异常跨越 C ABI 边界**：通过被调方抛异常不受支持。
- 手工的 `enter_read()` / `exit_read()` 对同样有此义务；临界区若跨越可能抛异常或提前返回的代码，请使用 `rcu::LockGuard`。
- 线程离开后会释放槽位供后续线程复用，不会被留在扫描表中。需要更多并发读者时，应在所有 DSO 中同步提高 `SKL_ABIX_RCU_MAX_READERS`；运行时布局校验会拒绝不匹配的镜像，而不是用错误的 stride 索引读者表。

**状态机**（`SKL/ABIX/RCU/Config.h` 的 `rcu::State`）：

```
创建 Control            -> zombie   （is_loaded() == false，调用被拒）
load() / reload() 成功  -> active   （image 已发布，is_loaded() == true）
unload() / force_unload() -> zombie （image 已摘除，稍后回收）
```

`is_loaded()` = `state == active && image != nullptr`；`Function::valid()` 与 `Object::enter_read()` 都会复核这两者，因此来自旧 image 的句柄会被拒绝而不是被调用。

### 给回收等待设上限（`dll::Object`）

| 方法                         | 返回值           | 说明                                                                                                                                                                     |
| ---------------------------- | ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `set_reclaim_timeout_ms(ms)` | `void`           | 给"load/reload/unload 等待被换出 image 的宽限期"设上限。该值是**时长**：每个操作都会据此现算一个 deadline，所以配置的超时**不会**被当成绝对时间点复用。`0`（默认）= 无界 |
| `reclaim_timeout_ms()`       | `uint64_t`       | 当前配置的时长                                                                                                                                                           |
| `reclaim_outcome()`          | `ReclaimOutcome` | 最近一次操作中被换出 image 的处置结果                                                                                                                                    |

`ReclaimOutcome` 描述的是**被换出的 image**，不是操作本身——一次成功换入新模块的 reload 依然算成功，即使旧 image 被延迟：

| 值                 | 含义                                                                |
| ------------------ | ------------------------------------------------------------------- |
| `not_attempted`    | 本次操作没有换出任何 image（此前未加载）                            |
| `reclaimed`        | 被换出的 image 已释放                                               |
| `deferred_batched` | 未配置超时，且批量节奏尚未推进；由后续操作释放                      |
| `deferred_timeout` | 配置了超时且宽限期未能在时限内被证明；image 保持退休状态且仍 mapped |

启用上限是一笔**显式取舍**（见上文"给宽限期设上限"）：此后每次操作都要求一次真实宽限期，而不是共享批量推进，因此 **~4.97×** 的交替重载成本会落在**主动启用**的 Object 上。延迟回收不是泄漏：一旦宽限期可被证明，下一次操作就会回收所有待回收 image——这正是既有的、拉取式的"稍后回收"机制。

### `rcu::Domain`（`SKL/ABIX/RCU/Domain.h`）

**命名空间：** `skl::abix::rcu`

全局 EBR（Epoch-Based Reclamation）域，为所有 `dll::Object` 实例提供线程安全的内存回收。

| 方法                            | 返回值                  | 说明                                                                                                                                                                                                                                                                                                         |
| ------------------------------- | ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `process()`                     | `DomainProxy&`          | 由 `libstate` 持有的进程唯一 Domain（不是 module-local static），所有 DSO 共享。地址在每个镜像内通过 C ABI 解析一次后缓存；缓存只是指针，不是第二个 owner                                                                                                                                                    |
| `shared_layout_ok()`            | `bool`                  | `SKL_ABIX_RCU_MAX_READERS`、cache line 大小以及 reader/epoch 布局是否与 `libstate` 一致。不匹配时 `enter()` 返回 false，`dll::Function::call()` 报告 `runtime_unavailable`                                                                                                                                   |
| `enter()`                       | `bool`                  | 进入读侧临界区：发布当前全局 epoch 并复查写者是否在中间推进，无锁。无法取得读者槽位时返回 false（进程表已满，或运行时布局不匹配），此时没有进入任何保护区。返回 true 之前不要读取受保护指针——请使用 `LockGuard::load()`                                                                                      |
| `exit()`                        | `void`                  | 退出读侧临界区：用 release store 发布静止态（epoch=0）；写者的 acquire 扫描建立"读者最后一次访问 happens-before 回收"。对应的 `enter()` 返回 false 时为空操作                                                                                                                                                |
| `retire(obj, reclaim)`          | `void`                  | 将对象加入本地 retired 批次（**批量类**）；累积 64 个后自动发布到全局列表；由 `synchronize()` 每 `SKL_ABIX_RCU_EPOCH_BATCH` 次（默认 8）推进 epoch 时回收                                                                                                                                                    |
| `retire_eager(obj, reclaim)`    | `void`                  | 同上，但属于**即时类**：由下一次 `synchronize_eager()` 回收。用于"越早可复用越好"的对象（如换出的索引缓冲），而不缩短批量类的延迟                                                                                                                                                                            |
| `retire_token(obj, reclaim)`    | `uint64_t`              | 同 `retire()`，但返回该对象入队的 epoch（未能入队时为 0）。配合 `reclaimed_through()` 可回答"域是否已经释放它"，无需自己观测回调                                                                                                                                                                             |
| `reclaimed_through(token, cls)` | `bool`                  | 该类是否已回收至 `token`，即所有在该 epoch 或更早入队的对象都已执行回收回调。每类各自单调，且只在宽限期被证明后才推进                                                                                                                                                                                        |
| `synchronize()`                 | `void`                  | 推进全局 epoch（每 `SKL_ABIX_RCU_EPOCH_BATCH` 次调用才实际推进），等待所有线程通过，回收**批量类**安全对象                                                                                                                                                                                                   |
| `synchronize_eager()`           | `void`                  | **立即**推进全局 epoch 并只回收**即时类**安全对象；批量类的延迟不受影响。无对象可回收时很便宜                                                                                                                                                                                                                |
| `synchronize_until(deadline)`   | `bool`                  | 请求一次宽限期，最多等待到 `Deadline`。`true` 只表示**宽限期已被证明**——仅此而已：不承诺回收扫描已运行，也不承诺任何回调已执行。`false` 表示**未被证明**（截止时间到，或推进权在别的写者手里）：不知道有任何读者已离开、水位未推进、回调未运行。它总是要求一次真实宽限期，因此启用它就放弃了批量延迟（见下） |
| `try_collect()`                 | `void`                  | 尝试回收：若获取写锁成功，扫描并回收已通过的两类 retired 对象                                                                                                                                                                                                                                                |
| `global_epoch()`                | `uint64_t`              | 诊断用：返回当前全局 epoch 值                                                                                                                                                                                                                                                                                |
| `stats()`                       | `Stats`                 | 可选推进诊断的快照（见下）。未启用诊断的构建返回全零且不加锁                                                                                                                                                                                                                                                 |
| `reset_stats()`                 | `void`                  | 清零诊断计数器；诊断被编译掉时为空操作                                                                                                                                                                                                                                                                       |
| `stats_enabled()`               | `static constexpr bool` | 本构建是否采集诊断                                                                                                                                                                                                                                                                                           |

**设计要点：**

- **线程局部状态**：每个线程首次调用 `enter()` 时在 TLS 中注册 `rcu_thread`，`exit()` 仅写本地 cache-line，零竞争。
- **`LockGuard` 是 C++ 作用域对象，不是 ABI 类型**：它只持有一个 `Domain*`，不可拷贝、不可移动，也不经过 C ABI。`domain()` 返回受保护的 Domain。析构函数会清空该成员，因此过期的 `valid()` 检查会失败而不是通过；Debug 还要求这个对象位于调用线程的 TLS 构造账本中。使用已析构的 Guard 仍然是未定义行为——检查只是纵深防御，不是受支持的生命周期。账本用线程局部存储本身作为身份，不依赖可能复用的 OS thread id。Guarded 的 `dll::Function` 重载在所有构建中检查有效性与 Domain，线程归属只在 Debug 中检查。
- **读侧内存序**：`enter()` 用 seq_cst store 发布 epoch，然后复查全局 epoch，因此发布不能被重排到复查之后；`exit()` 用 release store 发布 0。exit 侧 release 就够了，因为 `readers_passed()` 用 acquire 语义读槽位：扫描看到 0 时，"读者最后一次访问 → 回收"的 happens-before 边成立；看到旧 epoch 时只是等待。把 `enter()` 的发布放宽成 release 会重新打开这个握手要关闭的读者注册窗口。`test/rcu/rcu_tso_check.py` 是对这两种情况的穷举 TSO 模型，内存序变化会直接失败。
- **读者表固定且可复用**：`SKL_ABIX_RCU_MAX_READERS`（默认 4096）个槽位在首次 `enter()` 时认领，线程退出时由进程级 TLS owner 释放，后续线程复用同一槽位。`readers_passed()` 只扫描已认领的高水位范围，因此线程 churn 不会增长内存或轮询成本。`stats().registered_threads` 报告当前认领的槽位数，而不是宿主曾经创建过的线程总数。需要更多并发读者的宿主在构建期配置该宏；所有 DSO 必须使用相同取值。
- **Retire 批量化**：`BATCH_PUBLISH_SIZE = 64`，本地累积以减少全局锁竞争。
- **回调在 writer lock 外执行**：收集器在锁内把可回收节点摘下、清除 advancement，然后无锁执行 reclaim 回调。回调内可以 `retire()`/`enter()`/`exit()`，但同一线程嵌套调用 `synchronize()`/`try_collect()` 会立即返回，不会启动第二次收集。`reclaimed_through()` 在该批回调全部返回后才推进。
- **两类回收延迟**：批量类（默认 8 次同步）让换出的 image 保持 mapped，使 a/b 交替热重载仍走 loader 的"已驻留"快路径；即时类（下一次同步）让换出的索引缓冲立刻可被下一次 `build` 复用。两者各自维护"已回收至"水位，互不吞并对方的安全 epoch。
- **推进权归属**：取得推进权的线程拥有 `sync`，且**所有退出路径都必须清理它**；发现 `sync` 被占的线程只能等待、重试或超时返回，**绝不清除不属于自己的 `sync`**。
- **Cache-line 隔离**：`_epoch` 结构体与 `_writer_lock` 位于不同 cache line，避免 false sharing。
- **零 `<atomic>` 依赖**：全部使用编译器内建原子操作（`SKL/ABIX/Util/Atomic.h`）。

### 给宽限期设上限

`rcu::Deadline`（`SKL/ABIX/RCU/Deadline.h`）只说明**等待多久**，从不说明"等到超时要做什么"：

```cpp
namespace skl::abix::rcu {
class Deadline {
public:
    static constexpr Deadline never() noexcept;      // 无界（此前的行为）
    static Deadline after_ms(uint64_t ms) noexcept;  // after_ms(0) 已过期
    constexpr bool bounded() const noexcept;
    bool expired() const noexcept;                   // 读时钟
};
}
```

`never()` 无界且永不过期；`after_ms(0)` 是**非阻塞探测**（不等待即回答"宽限期能否被证明"）。时钟是内部的单调时钟（Windows QPC，其它平台 `CLOCK_MONOTONIC`），因此 ABIX 不接受任何来自宿主的帧/墙钟输入——有帧预算的调用者应自行换算成毫秒。时钟只在有界等待中读取（每 256 轮一次），所以无界等待零开销。

**有界等待的代价**：`synchronize_until()` 总是要求一次真实宽限期，即 epoch 每次调用都推进，而不是每 `SKL_ABIX_RCU_EPOCH_BATCH` 次才推进。这就是启用上限的取舍：放弃批量延迟（它让最近退休的模块保持 mapped，从而让 a/b 交替热重载命中 loader 的"已驻留"快路径）。实测 `BM_Reload_AlternatingPaths` **4.97×**（不设上限 17.3 µs / 设上限 85.9 µs，每轮）。默认路径（不配置上限）保持批量行为与其成本。

**deadline 不覆盖什么**：它只约束**等待**。调度延迟与回收回调本身（unmap 模块、释放内存）都可能超过截止时间，因此**不要**把 `after_ms(n)` 读成"这个操作一定在 n 毫秒内完成"。

**超时后谁处置**：没有谁会自动处置：`false` 之后退休对象原样留下（仍 mapped），由后续一次成功宽限期回收。这里**刻意没有**自动强制卸载，也还没有"永不 unmap"策略；对象自己的那次回收结果见 `dll::ReclaimOutcome`。

### 推进权诊断

推进权（谁有权跑一次宽限期）是**抢占式、无公平性保证**的：抢不到的写者只能重试，没有任何队列阻止后来的写者插队。在为此设计机制之前，应先证明它确有需要，因此域可以报告实际发生了什么。诊断是**可选开启**的——定义 `SKL_ABIX_RCU_ENABLE_STATS`（CMake：`-DSKL_ABIX_RCU_ENABLE_STATS=ON`）——否则完全编译掉，读者路径与默认推进路径不受影响。

```cpp
auto s = skl::abix::rcu::DomainProxy::process().stats();
// s.advance_attempts, s.advance_contentions, s.advance_retries,
// s.advance_timeouts, s.advance_max_wait_ns, s.grace_period_timeouts,
// s.retired_backlog, s.retired_oldest_age_ns, s.registered_threads
```

这些计数器把"一个 RCU 超时数"会混为一谈的情况分开：

| 字段                    | 含义                                                                                                             |
| ----------------------- | ---------------------------------------------------------------------------------------------------------------- |
| `advance_attempts`      | 线程尝试取得推进权的次数                                                                                         |
| `advance_contentions`   | 尝试时发现已有其他写者持有（`sync` 非零）的次数                                                                  |
| `advance_retries`       | `synchronize_until()` 中失败后重试的次数                                                                         |
| `advance_timeouts`      | 在截止时间放弃等待推进权的次数——**根本没轮到跑宽限期**                                                           |
| `advance_max_wait_ns`   | 等待推进权的最长观测时间（从未争用则为 0）                                                                       |
| `grace_period_timeouts` | 取得了推进权但未能证明宽限期——**读者卡住了它**                                                                   |
| `retired_backlog`       | 快照时刻：已发布但尚未回收的退休节点数                                                                           |
| `retired_oldest_age_ns` | 快照时刻：最老那个节点的等待时长                                                                                 |
| `registered_threads`    | 快照时刻：当前被存活线程认领的 reader 槽位数量；槽位在线程退出时释放并可复用，因此它反映并发度而不是历史线程总数 |

`advance_timeouts` 与 `grace_period_timeouts` 是两种不同的失败；`deferred_batched`（正常的批量节奏）两者都不是，它由 `dll::Object` 层以 `ReclaimOutcome` 报告，不在这里。后两个字段是在写锁下从退休链表采样的**仪表值**，所以 `stats()` 是诊断端点，而非热路径调用。推进权刻意保持抢占式、无公平保证；应先测量实际饥饿率，再决定是否需要可取消的 FIFO 仲裁。

**使用示例：**

```cpp
rcu::DomainProxy &domain = rcu::DomainProxy::process();

// 读者
domain.enter();
// ... 安全访问共享数据 ...
domain.exit();

// 写者
domain.retire(old_object, [](void *p) { delete static_cast<MyType *>(p); });
domain.synchronize();
```

### 日志系统（`SKL/ABIX/Util/Log.h`）

**命名空间：** `skl::abix::util`

日志是可选的诊断副作用。程序可判断的失败由错误码 / `CallError` 返回；日志不能替代错误处理。

| 类型 / 函数                                 | 说明                                                                         |
| ------------------------------------------- | ---------------------------------------------------------------------------- |
| `LogLevel`                                  | `Debug`、`Info`、`Warning`、`Error`、`Off`（8-bit 枚举）                     |
| `LogRecord`                                 | `{level, message, length, truncated}`，供需要长度/截断信息的消费者使用       |
| `log_record_sink_t`                         | `void (*)(const LogRecord *)`；消息只在回调期间有效                          |
| `ThreadSafeLogState`                        | `LogStateT<true>`；使用 ABIX 原子配置存储                                    |
| `SingleThreadedLogState`                    | `LogStateT<false>`；普通存储，由宿主保证配置访问安全                         |
| `LogState`                                  | 始终是 `ThreadSafeLogState`；固定 sink 场景显式使用 `SingleThreadedLogState` |
| `default_log_state()`                       | 便利状态；**每个 DSO/镜像一份**，不是进程级单例                              |
| `set_log_record_sink(sink)` / 重载          | 设置/清除带长度信息的 sink                                                   |
| `set_log_level(level)` / 重载               | 设置运行时阈值                                                               |
| `get_log_record_sink()` / `get_log_level()` | 读取当前回调 / 阈值                                                          |
| `log(level, fmt, ...)` / `log(state, ...)`  | 格式化到固定 1 KiB 缓冲区并同步分发                                          |

配置存储使用 `SKL/ABIX/Util/Atomic.h` 的 plain-storage 原语，而不是 `std::atomic`，避免标准库实现在 DLL/CRT 边界上影响状态布局。便利 `LogState` 始终线程安全；固定 sink / 单线程宿主显式选择 `SingleThreadedLogState`。

sink 只观察诊断事件：它在调用线程执行，ABIX 不持有锁；回调不能抛异常，若需要异步入队必须在返回前复制 `message`。允许回调重入日志 API，但必须避免无界递归。`length` 不包含 NUL 终止符；`truncated` 表示消息是否超过 1 KiB 缓冲区。Quill/fmtlog 等外部后端自行负责队列/锁；ABIX 不增加第二层分派锁。

便利状态是 inline 的，因此每个编译 ABIX 的 DSO 各有一份。跨 DLL 共享状态时，应由宿主/运行时持有一个显式 `LogState`；不要把 `set_log_record_sink()` 当作进程级全局设置。

**宏：**

| 宏                               | 生效条件                                                            |
| -------------------------------- | ------------------------------------------------------------------- |
| `ABIX_LOG_DEBUG(fmt, ...)`       | 除非定义 `ABIX_DISABLE_LOGGING` 或 `ABIX_DISABLE_LOG_LEVEL_DEBUG`   |
| `ABIX_LOG_INFO(fmt, ...)`        | 除非定义 `ABIX_DISABLE_LOGGING` 或 `ABIX_DISABLE_LOG_LEVEL_INFO`    |
| `ABIX_LOG_WARNING(fmt, ...)`     | 除非定义 `ABIX_DISABLE_LOGGING` 或 `ABIX_DISABLE_LOG_LEVEL_WARNING` |
| `ABIX_LOG_ERROR(fmt, ...)`       | 除非定义 `ABIX_DISABLE_LOGGING` 或 `ABIX_DISABLE_LOG_LEVEL_ERROR`   |
| `ABIX_LOG_*_TO(state, fmt, ...)` | 同上，但通过显式 `LogState` 分发                                    |

运行时过滤在 `vsnprintf` 之前执行；编译期级别关闭会完全移除调用。

### Domain 注入与 MultiDomain

`abix_runtime_create()` 返回一个独立 runtime，拥有自己的 RCU 域与 module-id 计数器；`abix_runtime_process()` 仍是进程默认 runtime。`DomainProxy` 是 runtime 上的 handle：`DomainProxy::process()` 是默认环境，`DomainProxy{runtime}` 绑定显式环境。

`dll::LoadOptions::runtime` 把一个 `Object` 以及它解析出的所有 `Function` 绑定到指定 runtime。第一版 MultiDomain 隔离生命周期状态（epoch、reader slot、模块表、module id），但刻意共享 allocator、metadata 缓存与诊断。一个线程最多同时进入八个 runtime，第九个 fail-closed。`abix_runtime_destroy()` 要求该 runtime 没有存活 lease 或 reader。

### Loader C ABI（0.7.0）

`SKL/ABIX/CABI/Loader.h` 把内置 OS loader 暴露为纯 C ABI，不要求导入任何 C++ 模块。它是 C 消费者和插件图的稳定边界：

```c
#include <SKL/ABIX/CABI/Loader.h>

abix_module *module = NULL;
if (abix_module_open("libplugin.so", NULL, &module) == ABIX_SUCCESS) {
    int (*add)(int, int) = (int (*)(int, int))abix_module_symbol(module, "add");
    if (add != NULL) add(2, 3);
    abix_module_close(module);
}
```

- `abix_module_open/symbol/close` 对应 `loader::Module`；`abix_module` 是 opaque handle，符号指针只在 `close` 前有效。
- `abix_loader_backend` 注入“字节 → 镜像”（open/map/run_initializers/unmap/ metadata/symbol/image_digest）。
- `abix_symbol_resolver` 注入“镜像 → 符号”；`abix_integrity_provider` 注入 “artifact 摘要 → 验签”。
- `abix_loader_registry_*` 把 `loader_id` 映射到 backend/resolver/integrity。`loader_id == 0` 是内置 OS loader，不可注册；缺失 id 返回 `ABIX_ERROR_LOADER_MISSING`，不回退 `dlopen`。
- 每个注入记录都带自己的 `abi_version`/`struct_size`；不匹配返回 `ABIX_ERROR_LOADER_ABI_MISMATCH`。
- `ABIX_ERROR_METADATA_UNAVAILABLE`、`ABIX_ERROR_IMAGE_INVALID`、`ABIX_ERROR_RESOLVER_MISSING`、`ABIX_ERROR_INTEGRITY_FAILED` 是后续管线的 fail-closed 诊断。

`libloader-capi.so` 只链接 `abix.loader` 与 `abix.utils-core`，不链接 `libstate`/`libruntime-capi`。loader-only 消费者因此不会继承进程 allocator、 RCU 域或 hash-index pool。

## 5. `SKL/ABIX/DLL/Function.h` — 类型化函数句柄

**命名空间：** `skl::abix`

### `dll::FunctionCC<C, Sig>`

类型化函数句柄的主模板。模板参数：

- `C` — 调用约定标签（`cc::tag::Cdecl` 或 `cc::tag::Stdcall`）
- `Sig` — 函数签名（例如 `int(int, double)`）

| 方法                            | 返回值              | 说明                                                                                                                    |
| ------------------------------- | ------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| `resolve(lib, name, ver)`       | `Status`            | 按名称和可选版本解析函数                                                                                                |
| `try_resolve(lib, name, ver)`   | `Status`            | 显式解析                                                                                                                |
| `valid()`                       | `bool`              | 句柄是否有效且库已加载                                                                                                  |
| `operator bool()`               | `bool`              | 同 `valid()`                                                                                                            |
| `index()`                       | `index_t`           | 表中的条目索引                                                                                                          |
| `handle_id()`                   | `uint64_t`          | 不透明句柄 ID（在重载中保持稳定）                                                                                       |
| `raw()`                         | `RawPointer<Fn>`    | 原始指针 + 来源 image；reload 后 `valid()` 为 false；确认有效后再取 `.fn`                                               |
| `bind()`                        | `BoundFunction<Fn>` | 一次性校验名称/哈希/签名，返回 bound 句柄；bound 调用跳过 `strcmp`，但仍检查 image 身份并进入 RCU 临界区                |
| `call(Args...)`                 | `StatusOr<R>`       | 带检查的调用：返回 payload 或失败状态；`void` 签名返回 `Status`                                                         |
| `call(guard, Args...)`          | `StatusOr<R>`       | Guarded 调用：跳过内部 enter/exit，但保留每次调用的 image/entry 校验；`guard` 必须保护本线程的 `DomainProxy::process()` |
| `try_call(out, Args...)`        | `Status`            | 显式调用：仅在成功时写入 `out` 并返回失败原因                                                                           |
| `try_call(guard, out, Args...)` | `Status`            | Guarded 显式调用                                                                                                        |
| `try_call(Args...)`             | `Status`            | 返回 `void` 的显式调用                                                                                                  |
| `try_call(guard, Args...)`      | `Status`            | Guarded 的 `void` 显式调用                                                                                              |

**`call()` 的行为：**

- **快路径**：先进入读侧临界区（`rcu::Domain::enter()`），再用一次 relaxed 读确认缓存的快照——当前 image 必须是 `_index` 当初被校验的那个，且该条目仍带着解析时的名字哈希、签名与名字；`strcmp` 仍属于这条 checked 路径。
- **慢路径**（首次调用、重载之后、或快照失效时）：复核 state，再按索引、名字哈希、签名与 `strcmp` 重新校验条目，并记录快照。
- 临界区由 `rcu::LockGuard` 持有，所有返回路径（包括错误路径）都会释放。
- 若未加载 → 设置 `dll::CallError::not_loaded`，返回默认 `R{}`。
- 若索引对当前表越界 → 设置 `dll::CallError::table_changed`，返回默认 `R{}`。
- 若条目的签名/名字哈希/名字已变更 → 设置 `dll::CallError::table_changed`，返回默认 `R{}`。
- 若函数指针为空 → 设置 `dll::CallError::invalid`，返回默认 `R{}`。

**Guarded batch：**

一个读侧临界区可以覆盖多次调用：

```cpp
rcu::LockGuard guard(rcu::DomainProxy::process());
for (const auto &item : items) {
    const auto result = fn.call(guard, item);
    // ...
}
```

Guarded 重载只跳过内部的 `enter()`/`exit()`；image、entry、名字哈希与签名校验仍对每次调用执行。Guard 必须在本线程上为 `DomainProxy::process()` 构造，并在所有使用它的调用期间保持存活。只持有有界 batch，不要在 Guard 内阻塞：Guard 退出前 writer 无法证明宽限期，长持有或阻塞会拖慢进程内所有回收。

Debug 构建还会拒绝由其他线程构造的 Guard；Release 只检查 Domain，因此线程绑定在那里是文档化的前置条件，而不是运行时检查。每次 Guard 四到八次调用即可到达平台期；继续增加调用数不会降低单次成本，因为剩余成本是每次调用的校验而不是括号。单次 guarded 调用不会比普通 `call()` 更快。实测曲线见 [guarded-call 探针](../benchmark/benchmark_zh.md#59-guarded-call-探针)。

**Bound 调用：**

`Function::bind()` 一次性完成名称/哈希/签名校验，返回 `BoundFunction<Sig>`。bound 调用会进入 RCU 临界区并检查绑定时的 image 是否仍是当前 image，但不再比较条目名字：

```cpp
auto add = dll::Function<int(int, int)>(lib, "add");
auto bound = add.bind();
if (bound) {
    auto result = bound.call(2, 3);   // 每次调用不再 strcmp
}

lib.reload("math_dll_v2.so");
if (!bound.valid()) {
    bound = add.bind();               // reload 后重新绑定
}
```

Bound 句柄是一个快照：reload 后返回 `table_changed`，unload 后返回 `not_loaded`。它持有运行时 `Control` 的强引用，因此可以比原始 `Function` 句柄活得更久。实测差距记录在 benchmark 文档中：Linux x86-64 参考主机（Intel i7-14700K，GCC 16.2.1，commit `a3bccfd`，2026-12-04）上 checked `call()` 为 5.10 ns，bound `bind().call()` 为 3.97 ns，raw `.fn` 为 1.14 ns/次。采集口径见 `docs/benchmark/benchmark.md` §5.11；不要把 checked 的数字当作 bound 或 raw 调用的成本。

### `dll::Function<Sig, C>`

`dll::FunctionCC` 的便捷别名，默认调用约定为 `Cdecl`：

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
class dll::Function : public dll::FunctionCC<C, Sig> { ... };
```

**使用示例：**

```cpp
dll::Object lib;
lib.load("math_dll.dll");

// 以默认 Cdecl 解析
auto add = dll::Function<int(int, int)>(lib, "add");

// 以显式版本解析
auto log = dll::Function<void(const char*)>(lib, "log", SKL_ABIX_VERSION("1.0"));

// 以 stdcall 调用约定解析
auto proc = dll::Function<void(int), SKL_ABIX_CCPICK(Stdcall)>(lib, "process");

// 调用（checked；可恢复错误用 try_call()）
if (!add.valid()) return;
int result = *add.call(2, 3);
```

## 6. `SKL/ABIX/DLL/FnSig.h` — 编译期签名哈希

**命名空间：** `skl::abix`

### `FnSig<Sig, C>`

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
struct FnSig;
```

编译期函数签名哈希生成器。`value` 成员为 `sig_t` 常量。

| 成员    | 类型              | 说明                     |
| ------- | ----------------- | ------------------------ |
| `value` | `constexpr sig_t` | 函数签名唯一 FNV-1a 哈希 |

### `FnSigV<Sig, C>`

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
inline constexpr auto FnSigV = FnSig<Sig, C>::value;
```

`FnSig::value` 的便捷变量模板。

### `type_sig<T>()`

```cpp
template<typename T>
constexpr sig_t type_sig();
```

返回类型 `T` 的编译期类型签名哈希。去除 cv 限定符并解析引用。

**使用示例：**

```cpp
constexpr sig_t add_sig = FnSig<int(int, int)>::value;
constexpr sig_t mul_sig = FnSigV<double(double, double)>;
constexpr sig_t int_sig = type_sig<int>();
```

## 7. `SKL/ABIX/Runtime/TypeSig.h` — 类型签名哈希

**命名空间：** `skl::abix`

### `TypeSigImpl<T>`

为 ABIX 智能指针类型和 `runtime::Closure` 特化：

| 类型                           | 哈希公式                                            |
| ------------------------------ | --------------------------------------------------- |
| `dll::UniquePtr<T>`            | `mix(cstr64("abix::dll::UniquePtr"), type_hash<T>)` |
| `dll::RefPtr<T>`               | `mix(cstr64("abix::dll::RefPtr"), type_hash<T>)`    |
| `dll::SharedPtr<T>`            | `mix(cstr64("abix::dll::SharedPtr"), type_hash<T>)` |
| `runtime::Closure<R(Args...)>` | 返回类型与所有参数类型的复合哈希                    |
| 所有其他类型                   | 委托给 `Utils::type_hash<T>()`                      |

### `SKL_ABIX_TYPE_TAG(T, tag)`

```cpp
#define SKL_ABIX_TYPE_TAG(T, tag) STATIC_TYPE_TAG(T, tag)
```

为用户类型 `T` 注册自定义类型标签，实现稳定的跨编译器类型哈希。

## 8. `SKL/ABIX/Runtime/Search.h` — 表查找函数

**命名空间：** `skl::abix`

> hash-index build 与 lookup 算法已编译进 `libruntime-capi`，通过 `CABI/Search.h` 导出（`abix_hash_index_build`、`abix_lookup_find_index`、`abix_lookup_find_entry`）。本头文件只保留共享布局、`constexpr` 辅助和 inline 包装。索引是 bind/reload 期结构；`dll::Function::call` 不经过该 ABI。C 消费者可以只 include `SearchABI.h`，不需要任何 C++ 头文件。

> `LookupResult` 现在定义在 `SKL/ABIX/Contract/Result.h`（`skl::abix::contract::LookupResult`），contract 层无需 include 本头文件即可检查表。`runtime::LookupResult` 是兼容别名。

### `runtime::LookupResult` 枚举

| 值                 | 说明                 |
| ------------------ | -------------------- |
| `ok`               | 找到条目且签名匹配   |
| `not_found`        | 未找到该名称的条目   |
| `sig_mismatch`     | 找到名称但签名不匹配 |
| `version_mismatch` | 找到名称但版本不匹配 |
| `bad_table`        | 无效或损坏的表       |

### `find_index()`

```cpp
inline runtime::LookupResult find_index(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

根据 `idx` 是否有效自动选择最优查找策略：

- 若 `idx.valid()` → 使用 HashIndex 查找（`find_hash`）
- 否则 → 使用线性扫描（`find_linear`）

### `find_linear()`

```cpp
inline runtime::LookupResult find_linear(const runtime::Table &t, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

全表线性扫描。用于小表（< 64 条目）。

**搜索逻辑：**

1. 校验表魔数
2. 计算 32 位名称哈希（FNV-1a）
3. 线性扫描：匹配名称哈希 → strcmp → 版本检查 → 签名检查
4. 返回 `ok`、`sig_mismatch`、`version_mismatch` 或 `not_found`

### `find_hash()`

```cpp
inline runtime::LookupResult find_hash(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

开放寻址哈希索引查找。用于大表（≥ 64 条目）。平均 O(1) 时间。

### `lookup_linear()`

```cpp
inline const runtime::Entry *lookup_linear(const runtime::Table &t, const char *name, name_hash_t nh, runtime::sig_t sig) noexcept;
```

直接线性查找，返回条目指针（或 `nullptr`）。

### `lookup_hash()`

```cpp
inline const runtime::Entry *lookup_hash(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, name_hash_t nh, runtime::sig_t sig) noexcept;
```

直接哈希索引查找，返回条目指针（或 `nullptr`）。

### `runtime::HashSlot`

```cpp
struct HashSlot {
    name_hash_t hash;
    index_t index;
};
```

哈希索引中的单个槽位。仅存储名称哈希和条目索引——从不复制 `entry` 数据。

### `runtime::HashIndex`

```cpp
struct runtime::HashIndex {
    runtime::HashSlot *slots;
    uint32_t capacity;
    uint32_t mask;

    bool valid() const noexcept;
    void build(const runtime::Table &t) noexcept;
    void destroy() noexcept;
};
```

大表的运行时哈希索引。在 DLL 加载时一次性构建。

| 成员       | 类型                 | 说明                                      |
| ---------- | -------------------- | ----------------------------------------- |
| `slots`    | `runtime::HashSlot*` | 开放寻址槽位数组（容量为 2 的幂次方）     |
| `capacity` | `uint32_t`           | 槽位总数（始终为 `next_pow2(count * 2)`） |
| `mask`     | `uint32_t`           | `capacity - 1`，用于快速取模              |

| 方法        | 说明                                       |
| ----------- | ------------------------------------------ |
| `valid()`   | 哈希索引是否已构建（slots != nullptr）     |
| `build(t)`  | 从表构建哈希索引。使用线性探测插入所有条目 |
| `destroy()` | 释放槽位数组                               |

**设计要点：**

- **负载率 ~50%**：`capacity = next_pow2(count * 2)`
- **开放寻址**：冲突时线性探测 `pos = (pos + 1) & mask`
- **零 ABI 影响**：`runtime::HashIndex` 为纯运行时元数据；`table` 和 `entry` 结构体保持不变
- **加载时构建**：无运行时初始化竞争，无惰性初始化复杂性

### 常量

| 常量                      | 值            | 说明                                                      |
| ------------------------- | ------------- | --------------------------------------------------------- |
| `SKL_ABIX_HASH_THRESHOLD` | `64`          | 少于 64 条目的表使用线性扫描；≥ 64 条目的表使用 HashIndex |
| `SKL_ABIX_HASHSLOT_EMPTY` | `~index_t{0}` | 空哈希槽位的哨兵值                                        |

## 9. `SKL/ABIX/Runtime/Closure.h` — 跨边界闭包

**命名空间：** `skl::abix`

### `runtime::Closure<R(Args...)>`

一个 8 字节（64 位）的闭包类型，用于跨 DLL 边界传递回调。类似于 `std::function`，但使用稳定的 ABI 并通过 `mem::alloc`/`mem::dealloc` 进行手动内存管理。

**设计：**

- `sizeof(runtime::Closure<R(Args...)>)` == 8 字节（在 64 位平台上始终成立）
- 将堆分配的 `closure_base` 指针存储为 `uint64_t` 句柄
- 闭包包含调用/销毁/克隆函数指针
- `SKL_ABIX_CLOSURE_MAGIC` 在调用时校验闭包

**API：**

| 方法                       | 返回值              | 说明                                   |
| -------------------------- | ------------------- | -------------------------------------- |
| `runtime::Closure()`       | —                   | 默认构造函数，空闭包                   |
| `runtime::Closure(F f)`    | —                   | 从可调用对象构造（lambda、函数指针等） |
| `runtime::Closure(const&)` | —                   | 拷贝构造函数（通过克隆处理器深拷贝）   |
| `runtime::Closure(&&)`     | —                   | 移动构造函数                           |
| `operator=(rhs)`           | `runtime::Closure&` | 拷贝并交换赋值                         |
| `operator()(Args...)`      | `R`                 | 调用存储的可调用对象                   |
| `operator bool()`          | `bool`              | 闭包中是否包含可调用对象               |
| `empty()`                  | `bool`              | 闭包是否为空                           |
| `handle()`                 | `uint64_t`          | 原始句柄值                             |
| `swap(other)`              | `void`              | 交换两个闭包                           |

**使用示例：**

```cpp
int captured = 100;
runtime::Closure<void(int)> cb = [captured](int x) {
    printf("捕获值=%d, 参数x=%d, 和=%d\n", captured, x, captured + x);
};

// 传递给 DLL
auto reg = dll::Function<void(runtime::Closure<void(int)>)>(lib, "register_callback");
reg.call(std::move(cb));
```

## 10. 智能指针（`SKL/ABIX/DLL/DLLPtr.h`）

**命名空间：** `skl::abix`

### `dll::UniqueHandle<T>`

```cpp
template<typename T>
struct dll::UniqueHandle {
    T *ptr;
    void (*destroy)(T *);
};
```

原始句柄对（指针 + 删除器）。用作智能指针 `release()` 的返回类型。

### `dll::UniquePtr<T>`

独占所有权智能指针。析构时调用 DLL 端删除器。

| 方法                   | 返回值                  | 说明                   |
| ---------------------- | ----------------------- | ---------------------- |
| `dll::UniquePtr(p, d)` | —                       | 以指针和删除器函数构造 |
| `reset(p, d)`          | `void`                  | 释放当前并接管新所有权 |
| `release()`            | `dll::UniqueHandle<T>*` | 释放所有权但不销毁     |
| `get()`                | `T*`                    | 原始指针               |
| `operator->()`         | `T*`                    | 指针访问               |
| `operator*()`          | `T&`                    | 解引用                 |
| `operator bool()`      | `bool`                  | 是否非空               |

### `dll::FnDeleter<T>`

```cpp
template<typename T>
struct dll::FnDeleter {
    void (*d)(T *) = nullptr;
    void operator()(T *p) const noexcept;
};
```

自定义删除器，用于 `std::unique_ptr<T, dll::FnDeleter<T>>`，包装 DLL 释放函数。

### `dll::RefPtr<T>`

非原子引用计数共享指针。单线程安全。

| 方法                | 返回值           | 说明                            |
| ------------------- | ---------------- | ------------------------------- |
| `dll::RefPtr(p, d)` | —                | 以指针和删除器构造              |
| `get()`             | `T*`             | 原始指针                        |
| `operator->()`      | `T*`             | 指针访问                        |
| `operator*()`       | `T&`             | 解引用                          |
| `use_count()`       | `uint32_t`       | 当前引用计数                    |
| `view_count()`      | `uint32_t`       | 当前视图计数                    |
| `try_unique()`      | `bool`           | `use_count() == 1` 是否成立     |
| `from_unique(uhd)`  | `dll::RefPtr<D>` | 从 `dll::UniqueHandle` 静态创建 |

### `dll::SharedPtr<T>`

原子引用计数共享指针。线程安全。

| 方法                   | 返回值              | 说明                            |
| ---------------------- | ------------------- | ------------------------------- |
| `dll::SharedPtr(p, d)` | —                   | 以指针和删除器构造              |
| `get()`                | `T*`                | 原始指针                        |
| `use_count()`          | `uint32_t`          | 当前强引用计数                  |
| `try_unique()`         | `bool`              | `use_count() == 1` 是否成立     |
| `from_unique(uhd)`     | `dll::SharedPtr<D>` | 从 `dll::UniqueHandle` 静态创建 |

## 11. `SKL/ABIX/Bridge/Refl.h` — 动态反射集成

**命名空间：** `skl::abix::refl`（反射辅助工具），`skl::abix`（便捷类型）

### 类型别名

| 别名                   | 完整类型               | 说明                          |
| ---------------------- | ---------------------- | ----------------------------- |
| `DynamicAny`           | `DRefl::Any`           | 类型擦除的值容器              |
| `DynamicRegistry`      | `DRefl::Registry`      | 全局类型注册表单例            |
| `DynamicTypeInfo`      | `DRefl::TypeInfo`      | 运行时类型描述符              |
| `DynamicFieldAccessor` | `DRefl::FieldAccessor` | 带 getter/setter 的字段访问器 |
| `DynamicFieldInfo`     | `DRefl::FieldInfo`     | 字段元数据                    |

### `make_pod_type_info<T>()`

```cpp
template<typename T>
inline DynamicTypeInfo make_pod_type_info(const char *name);
```

为平凡/POD 类型 `T` 创建 `TypeInfo` 描述符。要求 `std::is_trivial_v<T>`。

### `make_offset_field<T, MemberT, Offset>()`

```cpp
template<typename T, typename MemberT, size_t Offset>
inline DynamicFieldAccessor make_offset_field(const char *name);
```

为 POD 类型中已知字节偏移量的字段创建 `FieldAccessor`。getter 返回 `static_cast<char*>(obj) + Offset`，setter 通过 `reinterpret_cast<MemberT*>` 写入。

### `dll_func_call_any()`

```cpp
template<typename R, typename... Args>
inline DynamicAny dll_func_call_any(dll::Function<R(Args...)> &fn, Args... args);
```

包装 `dll::Function` 调用并将结果作为 `DynamicAny` 返回。对于 `void` 返回类型，返回空的 `DynamicAny`。

### `any_cast_val<T>()`

```cpp
template<typename T>
inline T any_cast_val(const DynamicAny &a);
```

按值将 `DynamicAny` 转换为 `T`。若转换失败返回 `T{}`。

### `register_dll_table()`

```cpp
inline void register_dll_table(const runtime::Table *t, const char *dll_name);
```

将 ABIX 导出表中的所有条目注册到动态反射注册表中。

### 编译期反射辅助工具（`refl` 命名空间）

| 符号                                  | 说明                                                   |
| ------------------------------------- | ------------------------------------------------------ |
| `FnEntryTag<SigValue, NameHashValue>` | 将签名哈希和名称哈希配对的标签类型                     |
| `HasUniqueSigs<TypeList>`             | 编译期检查：列表中所有 `FnEntryTag` 条目的签名是否唯一 |
| `FindBySig<TypeList, TargetSig>`      | 编译期搜索：查找具有匹配 `sig` 的 `FnEntryTag` 的索引  |

## 12. `SKL/ABIX/Error/` — 错误身份

**命名空间：** `skl::abix`

`Error/` 头文件定义错误在跨 DSO 或跨语言边界保存、比较、传输时使用的固定布局身份。公开 API 返回 `Status` / `StatusOr<T>`；子系统枚举 (`dll::CallError`、`poly::InterfaceStatus`、`poly::ModuleStatus`、`poly::ManifestStatus`) 位于 `Error/Diagnostics.h`，是诊断词汇。`ErrorCode` 是边界值，不是运行时分发器。

### `ErrorCode`

```cpp
struct ErrorCode final {
    std::uint64_t domain;
    std::int32_t value;
    std::uint32_t reserved;   // v1: must be 0
};
```

| 属性        | 值                                           |
| ----------- | -------------------------------------------- |
| 大小 / 对齐 | 16 / 8                                       |
| 字段偏移    | `domain` 0、`value` 8、`reserved` 12         |
| 类别        | standard-layout、trivial、trivially copyable |

该记录不拥有文本、指针、分配器或模块句柄，因此生产模块卸载后，已保存的值仍然有效。`value` 是错误编号；`domain` 标识分配它的子系统。

### 成功与规范形式

| 函数                 | 说明                                                          |
| -------------------- | ------------------------------------------------------------- |
| `success()`          | 返回规范成功 `{0, 0, 0}`                                      |
| `is_success(code)`   | `code.value == 0`                                             |
| `is_canonical(code)` | `reserved == 0`，且要么是全零成功，要么是带非零 domain 的失败 |

零值配非零 domain 仍是成功，但不是规范形式。跨序列化或 ABI 边界前应规范化非规范值。

### `Status` / `StatusOr<T>`

`Error/Status.h` 与 `Error/StatusOr.h` 是 `ErrorCode` 之上的 C++ 进程内 facade：

```cpp
struct Status { ErrorCode code; bool ok() const; ErrorCode error() const; };
template<class T> struct Result { ErrorCode code; T value; bool ok() const; };
```

`Status` 不给 `ErrorCode` 增加状态；`StatusOr<T>` 携带 payload 与同一固定布局身份。子系统的枚举仍是各自边界上的精确词汇，跨边界时用 `to_error_code()` 转换。checked API（例如 `Function::try_call`）显式返回状态；不存在 TLS fallback。

### Domain

```cpp
inline constexpr std::uint16_t abix_module_id = 0x002;

inline constexpr DomainId call_domain      = make_skl_domain(abix_module_id, 1);
inline constexpr DomainId interface_domain = make_skl_domain(abix_module_id, 2);
inline constexpr DomainId module_domain    = make_skl_domain(abix_module_id, 3);
inline constexpr DomainId manifest_domain  = make_skl_domain(abix_module_id, 4);
inline constexpr DomainId lifecycle_domain = make_skl_domain(abix_module_id, 5);
inline constexpr DomainId loader_domain    = make_skl_domain(abix_module_id, 6);
```

| 常量               | 值                   | 使用方                      |
| ------------------ | -------------------- | --------------------------- |
| `call_domain`      | `0x1002000000000001` | `dll::CallError`            |
| `interface_domain` | `0x1002000000000002` | `poly::InterfaceStatus`     |
| `module_domain`    | `0x1002000000000003` | `poly::ModuleStatus`        |
| `manifest_domain`  | `0x1002000000000004` | `poly::ManifestStatus`      |
| `lifecycle_domain` | `0x1002000000000005` | 预留给生命周期专用失败      |
| `loader_domain`    | `0x1002000000000006` | C `abix_status` loader 诊断 |

Domain id 使用与 EPCD 兼容的 owner/module/local 布局 (`owner` 位 63..60、`module` 位 59..48、`local` 位 47..0)。ABIX 使用 SKL owner 和 module `0x002`。已发布的 id 永久有效。

### `to_error_code()`

```cpp
[[nodiscard]] constexpr ErrorCode to_error_code(dll::CallError error) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::InterfaceStatus status) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::ModuleStatus status) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::ManifestStatus status) noexcept;
```

子系统成功映射为规范 `success()`。已知或未知失败保留数值，并带上子系统 domain。转换是 `constexpr`、无分配的，不查询注册表，也不要求模块已加载。

```cpp
#include "SKL/ABIX/ABIX.h"

skl::abix::ErrorCode code = skl::abix::to_error_code(skl::abix::dll::CallError::not_found);
// code.domain == skl::abix::call_domain
// code.value  == 2
// skl::abix::is_success(code) == false
```

未知值按数值保留，不折叠成哨兵：

```cpp
auto unknown = static_cast<skl::abix::poly::InterfaceStatus>(0xFFFFFFFFu);
skl::abix::ErrorCode code = skl::abix::to_error_code(unknown);
// code.value == -1；低 32 位完整往返
```

## 13. 完整使用示例

```cpp
#include "SKL/ABIX/ABIX.h"

using namespace skl::abix;

// ============================================================
// DLL 端：math_dll.cpp
// ============================================================
extern "C" int add(int a, int b) { return a + b; }
extern "C" double multiply(double a, double b) { return a * b; }
extern "C" const char *get_version() { return "1.0.0"; }

SKL_ABIX_DEFINE_TABLE(
    SKL_ABIX_ENTRY("add", add),
    SKL_ABIX_ENTRY("multiply", multiply),
    SKL_ABIX_ENTRY("get_version", get_version),
)

// ============================================================
// 宿主端
// ============================================================
void host_example() {
    // --- 加载 DLL ---
    dll::Object lib;
    const Status loaded = lib.load("math_dll.dll");
    if (!loaded) {
        printf("加载失败：error=%d\n", (int)loaded.error().value);
        return;
    }

    // --- 解析类型化函数句柄 ---
    auto add = dll::Function<int(int, int)>(lib, "add");
    auto mul = dll::Function<double(double, double)>(lib, "multiply");
    auto ver = dll::Function<const char *()>(lib, "get_version");

    // --- 以类型安全方式调用 ---
    if (add.valid()) {
        int result = *add.call(10, 20);     // 30
        printf("add(10, 20) = %d\n", result);
    }

    if (mul.valid()) {
        double result = *mul.call(2.5, 4.0);    // 10.0
        printf("multiply(2.5, 4.0) = %.1f\n", result);
    }

    if (ver.valid()) {
        printf("DLL 版本：%s\n", *ver.call());
    }

    // --- 签名不匹配检测 ---
    auto bad = dll::Function<void(double)>(lib, "add");  // 签名错误！
    if (!bad.valid()) {
        printf("检测到签名不匹配（error=%d）\n", (int)bad.try_resolve(lib, "add"));
    }

    // --- 版本化函数 ---
    // 在 version_dll.cpp 中：
    //   SKL_ABIX_ENTRY_FULL("log", log_v1, Cdecl, SKL_ABIX_VERSION("1.0"), 0),
    //   SKL_ABIX_ENTRY_FULL("log", log_v2, Cdecl, SKL_ABIX_VERSION("2.0"), 0),
    dll::Object vlib;
    vlib.load("version_dll.dll");
    auto log_v1 = dll::Function<void(const char *)>(vlib, "log", SKL_ABIX_VERSION("1.0"));
    auto log_v2 = dll::Function<void(const char *, int)>(vlib, "log", SKL_ABIX_VERSION("2.0"));
    log_v1.call("来自 v1 客户端的问候");
    log_v2.call("来自 v2 客户端的问候", 7);

    // --- 使用智能指针管理资源 ---
    dll::Object rlib;
    rlib.load("resource_dll.dll");
    auto create = dll::Function<Resource *(int)>(rlib, "create_resource");
    auto destroy = dll::Function<void(Resource *)>(rlib, "destroy_resource");

    {
        dll::UniquePtr<Resource> res(*create.call(42), destroy.raw().fn);
        // res 超出作用域时资源自动销毁
    }

    // --- 跨边界回调 ---
    dll::Object clib;
    clib.load("callback_dll.dll");
    auto reg = dll::Function<void(runtime::Closure<void(int)>)>(clib, "register_callback");

    int captured = 100;
    runtime::Closure<void(int)> cb = [captured](int x) {
        printf("回调：捕获值=%d, 参数x=%d\n", captured, x);
    };
    reg(std::move(cb));

    // --- 热重载 ---
    lib.reload("math_dll_v2.dll");  // 句柄 ID 保持稳定
}
```
