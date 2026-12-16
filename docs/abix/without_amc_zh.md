# 无需 AMC 即可使用 ABIX

<p align="center">
  <a href="without_amc.md">English</a> · 中文
</p>

ABIX 与 AMC 的职责各不相同：

- **ABIX** (`packages/`) 是一个 C++23 模块 workspace，从不包含 `AMC/...`。在当前工作区中，进程状态由 `abix.state`（`libstate.so`：分配器 + RCU 域）负责管理，而无状态 C ABI 则分布在 `abix.runtime-capi`（`libruntime-capi.so`）、`abix.interface-capi`（`libinterface-capi.so`）以及 `abix.binary-capi`（`libbinary-capi.so`）中；`abix.loader-capi`（`libloader-capi.so`）提供模块加载器与第三方 loader 后端 ABI。负责管理状态的 C ABI 位于 `CABI/Runtime.h`，而无状态层则使用 `CABI/Search.h` 和 `CABI/Binary.h`。若使用模块级静态变量，每个隐藏的 DSO 都会拥有独立的副本。消费者需要链接其使用的 C ABI 包以及 `abix.state`，而这些模块依然会提供所有的类型及 inline 热路径。
- **AMC** 是一个构建时工具链（Clang/LLVM + `toml++`），用于提取 C++ 语义、计算标准的 ABI 标识、生成 `.abix` 类型的 artifact，并创建 thunk、适配器以及 C++ 投影代码。

因此，仅使用 C++ 的项目完全可以仅依赖 ABIX。AMC 并非运行时依赖项——即便使用了它，生成的二进制文件也不会链接该组件——而且手写的 C++ contract 在构建阶段同样不需要它。

相应的代价是该 contract 需要手动实现：开发者必须自行编写适配表和 `Traits`，并手动提供 TypeIDs，而无法让 Clang 自动提取。

## 仅使用 ABIX 时的功能支持

| Capability                         | Header                                                                                       | 是否需要 AMC？                                                                      |
| ---------------------------------- | -------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| 接口标识与方法签名                 | `SKL/ABIX/Interface/Contract.h`                                                              | 不需要 — `interface_id`、`method_signature` 和 `canonical_type_id` 均为 `constexpr` |
| 手动编写的 `Traits` 及代理对象     | `SKL/ABIX/Interface/Proxy.h`                                                                 | 不需要 — `UniqueInterfaceProxy<Traits>` 仅为头文件形式                              |
| 进程内寄存器操作 / 解析 / 调用     | `Catalog.h`、`Ref.h`、`Proxy.h`                                                              | 不需要                                                                              |
| 动态库发现与 lease 管理            | `Module.h`、`ModuleCatalog.h`、`Discovery.h`、`Lease.h`                                      | 不需要 — 需手动编写 `ModuleManifest` 并使用 `SKL_ABIX_DEFINE_MODULE_QUERY`          |
| 所有者 ABI                         | `Owner.h`                                                                                    | 不需要                                                                              |
| 运行时表 / 描述符                  | `SKL/ABIX/Runtime/TypeRegistry.h`、`SKL/ABIX/Metadata/Descriptor.h`、`SKL_ABIX_DEFINE_TABLE` | 不需要 — 这些结构是公开可见的，可手动编写                                           |
| ABIX 自身的类型/布局摘要信息       | `SKL/ABIX/Model/ABI.h`、`SKL/ABIX/Model/Compat.h`                                            | 不需要 — 由 `canonical_type_id`、`canonical_layout_hash`、`abi_signature_hash` 负责 |
| 无对应表的纯 C 语言 `.so` / `.dll` | `SKL/ABIX/DLL/Object.h`                                                                      | 不需要 — 需结合 `LoadMode::raw` 与 `resolve_raw<Sig>`，属于显式实现且类型不安全     |

原始模式适用于完全不包含 ABIX 表的模块。使用 `load(path, options)` 结合 `options.mode = LoadMode::raw` 可跳过表获取逻辑，`resolve_raw<Sig>(name)` 用于在 RCU 读取段内解析 C 链接符号，其返回的句柄遵循与 `Function` 相同的重新加载/卸载生命周期规则。该模式不会对签名、版本或布局进行任何验证：调用方需自行负责相关 contract 的合规性，这与直接调用 `dlsym` 的情况完全相同。如需经过验证的实现路径，请使用 `SKL_ABIX_ENTRY` / `SKL_ABIX_DEFINE_TABLE`。

Contract 的头文件（`Contract.h` 至 `Owner.h`）仅包含头文件内容，不包含 `Runtime/*`、`DLL/*` 或 `RCU/*`。仅有面向加载器的 `Discovery.h` 和 `Runtime/ModuleId.h` 会用于控制平台模块句柄及进程级的实例计数器。

一个最简的纯 C++ 声明示例：

```cpp
#include "SKL/ABIX/Interface/Interface.h"

using namespace skl::abix;
using namespace skl::abix::poly;

constexpr model::TypeId i32 = model::canonical_type_id("prim:i32");

struct ShapeTraits {
    static constexpr mics::util::array signatures = {method_signature("area", i32, nullptr, 0)};
    static constexpr InterfaceId id = interface_id("Shape", 1, signatures);
    static constexpr uint32_t version = 1;
    struct alignas(8) Slots {
        uint32_t area;
    };
    alignas(8) static constexpr Slots slots = mics::util::make_iota<Slots, signatures.size(), 0>();
};
class Shape : public UniqueInterfaceProxy<ShapeTraits> {
    using Base = UniqueInterfaceProxy<ShapeTraits>;

public:
    using Base::Base;
    int area() const noexcept { return this->template call<int (*)(const void *)>(ShapeTraits::slots.area); }
};

// Provider side: adapters receive the object handle first.
constexpr model::TypeId square_id{0x51, 0x52};   // the concrete type's TypeID
int square_area(const void *self);
const InterfaceMethod square_methods[] = {
    {ShapeTraits::signatures[0], interface_entry(&square_area), 0, 0},
};
InterfaceCatalog<4> registry;
registry.add({ShapeTraits::id, square_id, square_methods, 1, 1, 0});
```

该实现不涉及任何 AMC 生成的文件。对于共享库，可通过手动编写的 `ModuleManifest` 和 `SKL_ABIX_DEFINE_MODULE_QUERY` 来暴露相同信息；消费者则可像平常一样使用 `discover_module` 和 `ModuleCatalog`。

## STL 类型：在同一 C++ 工具链内允许使用，但在外部边界则被禁止

接口层从不检查参数的类型：`interface_entry` 用于存储函数指针，而 `call<Fn>` 则负责调用该指针。因此，当整个合约都位于同一个 C++ 工具链内时，适配器可以直接使用 C++ STL 类型——此时接口层仅起到 vtable 的替代作用。

只有满足以下**所有**条件时，这种用法才是安全的：

- 提供方与调用方均为 C++ 语言，并且使用相同的编译器及标准库 ABI（包括 `_GLIBCXX_USE_CXX11_ABI`、MSVC 运行时、调试/发布版本的 CRT、迭代器调试级别以及异常/RTTI 设置）；
- 使用相同的 C++ 标准及内存分配器；
- 该合约既不是可能由其他工具链构建的插件边界，也不是跨语言边界；
- 双方都遵守 STL 类型的生命周期规则（通过值传递的 `std::string` 或 `const&` 对象在调用时有效；而返回的对象所有权归调用方所有）。

```cpp
struct Square {
    std::string name;
    // ...
};
using NameFn = const std::string &(*)(const void *);
const std::string &square_name(const void *self) {
    return static_cast<const Square *>(self)->name;
}
// registration and `proxy.call<NameFn>(slot)` work as usual.
```

该签名仅属于合约标签，并不涉及布局检查：双方对 `std::string` 使用相同的 TypeID 即可（例如 `canonical_type_id("std::string")`，或自定义的固定值）。由于 ABIX 不会验证 STL 的内部布局，因此只有基于同一工具链的假设才能确保调用行为的明确性。需手动编写 `Traits` 及代理对象（或让 AMC 生成），并将 STL 参数的 TypeID 传递给 `method_signature`。

**严禁在插件边界、跨语言边界或跨工具链边界使用 STL 类型。** 不同的 `std::string` / `std::vector` ABI、内存分配器、异常模型或 RTTI 设置都会导致调用行为无法定义，且在一个模块中创建的对象绝不能在另一个使用不同内存分配器的模块中被销毁。应使用 ABIX-STD 边界类型（`StringView`、`SequenceView<T>`、`Opaque<T>`）或显式序列化方式——其规则与 `[[adapt]]` 一致：原生 STL 参数必须配有已声明的边界合约。

## AMC 的功能优势

若没有 AMC，您将失去以下自动化的功能：

- 由 `[[interface]]` / `[[implements]]` / `[[expose]]` / `[[adapt]]` 驱动的代码生成；
- 通过 Clang AST 提取类型、字段、布局信息以及函数签名；
- `.abix` 生成的各类产物，包括 Metadata Region、`TypeTraits`、布局验证结果、兼容性报告以及生成的适配器；
- Rust / Zig / Lua 语言的代码转换功能；
- C++ 语法到规范名称的映射功能（`prim:i32`、指针写法、模板别名），否则您需要借助 `if constexpr`、trait 或手动编写的常量来自行实现这些功能。

## 单一引擎，多重身份

所有的身份与摘要生成函数均共享 `util::canonical_hash`（即 AMC 调用的 `hash_text` 所对应的同一引擎）。它们之间的差异仅在于规范输入与作用域，而非算法本身：

| API                            | 含义                                      | 是否与 AMC 生成的 artifact 匹配？            |
| ------------------------------ | ----------------------------------------- | -------------------------------------------- |
| `model::canonical_type_id`     | 类型身份                                  | 是 — `TypeID`                                |
| `poly::method_signature`       | 方法身份                                  | 是 — `Function.signature`                    |
| `poly::interface_id`           | 接口身份                                  | 是 — `InterfaceRecord.id`                    |
| `model::canonical_layout_hash` | 规范布局编码 v2（跨工具的布局契约）       | 是 — `LayoutHash`                            |
| `model::abi_signature_hash`    | 调用 ABI（返回值/参数 + 调用约定/限定符） | 不是 `method_signature`；方法身份 ≠ 调用 ABI |

切勿将这些不同的身份值合并为单一值。即便目标平台不同，同一类型仍可保留其 `TypeID`，但其布局结构可能会发生变化；此外，方法的逻辑身份并不能证明两种调用约定是可以相互替换的。

`canonical_layout_hash` 实现了源自 `ABI-SPEC.md` §11.2 的带版本号的规范布局编码 v2：该编码与名称无关、考虑了目标平台的 ABI 特性，并且在 AMC 与 ABIX 之间是完全一致的。每个 artifact 都会包含 `layout_encoding` 部分，读取器会重新计算每一个 `LayoutHash` 值；系统中不存在任何旧版的布局规则。

`model::type_hash` 与 `model::signature_hash` 已被移除：类型身份应使用 `canonical_type_id`，而调用 ABI 应使用 `abi_signature_hash`。旧版的 `util::fnv1a` / `Value` / `Descriptor` / `ValueSet` 系列也被移除了，因为那属于另一个引擎，从未被用于身份识别。

## 三种构建方式

1. **纯手工编写**。依赖 ABIX 头文件，需手动编写 `Traits` 以及适配器表。依赖最少，但样板代码最多。
2. **生成一次后直接交付结果**。在持续集成环境中（或本地）运行 AMC，将生成的 `Traits`、thunks 以及 `.abix` 提交到版本控制中，后续的构建仅需依赖 ABIX 即可。开发者无需使用 Clang/LLVM，但 ABI 快照可能会发生变动，一旦源代码合约发生变化就必须重新生成。
3. **将 AMC 作为构建时的依赖项**（默认方案）。自动化程度最高；AMC 在构建机器或持续集成环境中运行，不会被包含在运行时版本中。

若目标是“创建一个无需安装 AMC 的 C++ 项目”，请使用方式 (1) 或 (2)；若还需要实现跨语言互操作、布局验证以及生成适配器，则应使用方式 (3)。

## 相关内容

- [`interface.md`](interface.md) — Interface contract、代理对象以及 `signatures`。
- [`abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md) — `[[interface]]` / `[[implements]]` 的构建声明。
- [`std.md`](std.md) — 如 `StringView` 这样的 ABIX-STD 边界类型。
