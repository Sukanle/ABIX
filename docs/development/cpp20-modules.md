# C++23 modules on the mcpp branch

The `mcpp` branch builds ABIX as C++23 modules with [mcpp](https://github.com/mcpp-community/mcpp). The `main` branch keeps the C++17/CMake build; the two branches are independent.

## Layout

```text
packages/<package>/
  modules/       module interfaces and partitions
  src/           C ABI and non-module implementation units
  tests/         mtest tests
  tests/bench/   mtest Bench cases
```

`packages/cabi` is the C23 C ABI header package. `packages/macros` holds the remaining macro-only header. Every C++ package is a module.

## Commands

```bash
mcpp build
mcpp test
```

Use a member when working on one package:

```bash
mcpp build -p abix.runtime
mcpp test -p abix.dll
```

## Rules

- Do not add a C++ header unless it is macro-only or a C ABI header.
- Put C and system includes in the global module fragment (`module;`).
- Prefer `import std.compat;` over standard-library includes in module units.
- Keep `detail` namespaces internal; do not export them.
- Use concepts and `requires` for template constraints.
- Tests live under the package they test; do not add a shared test tree.
