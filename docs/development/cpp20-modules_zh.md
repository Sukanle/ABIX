# mcpp 分支的 C++23 模块

`mcpp` 分支使用 [mcpp](https://github.com/mcpp-community/mcpp) 构建 C++23 模块。`main` 分支保留 C++17/CMake 构建；两条线相互独立。

## 目录

```text
packages/<package>/
  modules/       # 模块接口与分区
  src/           # C ABI 与非模块实现单元
  tests/         # mtest 测试
  tests/bench/   # mtest Bench
```

`packages/cabi` 是 C23 C ABI 头包；`packages/macros` 只保留宏头。其余 C++ 包均为模块包。

## 命令

```bash
mcpp build
mcpp test
```

只处理单个包：

```bash
mcpp build -p abix.runtime
mcpp test -p abix.dll
```

## 约定

- 不再新增普通 C++ 头文件，除非是宏头或 C ABI 头。
- C/系统头放在 global module fragment（`module;`）中。
- 模块单元优先使用 `import std.compat;`，不要直接包含标准库头。
- `detail` 命名空间保持内部使用，不导出。
- 模板约束优先使用 C++20 `concept` / `requires`。
- 测试放在被测包下，不再建立共享测试树。
