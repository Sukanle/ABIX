# 可选的 `operator new` / `delete` 桥接目标

<p align="center">
  English · <a href="new-bridge.md">中文</a>
</p>

ABIX 运行时自身不调用 `operator new` / `operator delete`；内部对象统一使用 `skl::abix::mem::create` / `destroy`、`create_array` / `destroy_array` 以及进程级 `abix_allocator` 表。可选的 `abix-new-bridge` 目标只服务于希望让标准 C++ 分配也走同一张表的应用。

## 构建

```bash
cmake -S . -B build/freestanding \
  -DABIX_RUNTIME_PROFILE=c \
  -DABIX_BUILD_NEW_BRIDGE=ON \
  -DBUILD_TESTING=ON

cmake --build build/freestanding --target abix_new_bridge_smoke
ctest --test-dir build/freestanding -R abix-new-bridge-smoke --output-on-failure
```

该目标是 **STATIC** 库（`ABIX::new_bridge`），必须显式链接：

```cmake
target_link_libraries(my_freestanding_app PRIVATE ABIX::new_bridge)
```

它提供完整的可替换分配函数族：标量/数组、nothrow、sized delete，以及 C++17 对齐 new/delete。

## 强制部署要求

`abix-new-bridge` 不是通用库能力，只适用于完全掌控进程的静态、单 CRT、freestanding 应用：

1. **进程内只能有这一个分配器拦截器。** 不得再链接其它 `operator new` 替换、其它自定义分配器 shim，或自带拦截的 C++ 运行时。ELF 的符号拦截是进程级的；Windows 在非静态 CRT 下是模块级的。
2. **必须在任何静态对象分配之前完成 allocator 安装。** 在任何可能分配内存的全局/静态构造函数之前调用 `abix_allocator_set()`。第一次分配会封印默认分配器，之后再调用 `abix_allocator_set()` 会返回 `ABIX_ALLOCATOR_TOO_LATE`。
3. **运行时库生命周期必须覆盖整个进程。** 通过桥接分配的每个指针都会交还给已安装的 allocator 释放。如果拥有 `abix_allocator_free` 的模块先被卸载，进程退出或后续 `delete` 会调用已卸载代码。
4. **宿主 allocator 不得回调 `operator new` / `delete`。** 桥接在 `operator new` 中调用分配的分配表；如果 allocator 内部又用 `new` 分配，会递归重入。

其它后果：

- 桥接只使用 **persistent** 分配对；普通 `new` 表达式无法选择 temporary/arena 分配对。
- 运行时以 `-fno-exceptions` 构建时，throwing `new` 失败不能抛 `std::bad_alloc`，会调用 `std::abort()`；nothrow 重载返回 `nullptr`，但 `std::nothrow` 本身是 libstdc++ 对象，纯 `-nostdlib++` 可执行文件应避免 `new (std::nothrow)`（freestanding smoke 就是这么做的）。
- 该桥接不会让 `std::vector`、`std::string` 等 hosted STL 容器变成 freestanding；它们仍需要各自的运行时支持。no-STL 代码请使用 MICS 容器或 ABIX 的固定容量表。
- **不要**把该目标放进 `abix-runtime-rcu`、`abix-runtime-pool` 或任何共享库。DSO 级替换在 ELF 上是进程级的，在 Windows 上可能跨模块堆。
