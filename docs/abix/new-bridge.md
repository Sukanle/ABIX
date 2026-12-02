# Opt-in `operator new` / `delete` bridge

<p align="center">
  <a href="new-bridge_zh.md">中文</a> · English
</p>

ABIX's runtime never calls `operator new` / `operator delete`; internal objects use `skl::abix::mem::create` / `destroy`, `create_array` / `destroy_array`, and the process-wide `abix_allocator` table. The optional `abix-new-bridge` target exists only for applications that want standard C++ allocation to use the same table.

## Build

```bash
cmake -S . -B build/freestanding \
  -DABIX_RUNTIME_PROFILE=c \
  -DABIX_BUILD_NEW_BRIDGE=ON \
  -DBUILD_TESTING=ON

cmake --build build/freestanding --target abix_new_bridge_smoke
ctest --test-dir build/freestanding -R abix-new-bridge-smoke --output-on-failure
```

The target is a **STATIC** library (`ABIX::new_bridge`). Link it explicitly:

```cmake
target_link_libraries(my_freestanding_app PRIVATE ABIX::new_bridge)
```

It provides the full replaceable allocation family: scalar/array, nothrow, sized delete, and C++17 aligned new/delete.

## Mandatory deployment requirements

`abix-new-bridge` is not a general-purpose library feature. It is valid only for a static, single-CRT, freestanding application that fully owns the process:

1. **Exactly one allocator interposer in the process.** Do not link another `operator new` replacement, another custom allocator shim, or a C++ runtime that provides its own interposition. ELF interposition is process-wide; Windows interposition is CRT-local unless the CRT is static.
2. **Install the allocator before any static object allocation.** Call `abix_allocator_set()` before any global/static constructor that can allocate. The first allocation seals the default allocator; a later `abix_allocator_set()` returns `ABIX_ALLOCATOR_TOO_LATE`.
3. **Keep the runtime loaded for the whole process lifetime.** Every pointer allocated through the bridge is released through the installed allocator. If the module that owns `abix_allocator_free` is unloaded first, process exit or a later `delete` calls unloaded code.
4. **The host allocator must not call `operator new` / `delete`.** The bridge calls the installed table from `operator new`; an allocator that allocates through `new` recursively re-enters the bridge.

Additional consequences:

- The bridge uses the **persistent** allocator pair. It has no way to select the temporary/arena pair from an ordinary `new` expression.
- Throwing `new` cannot throw `std::bad_alloc` when the runtime is built without exceptions; it calls `std::abort()` instead. The nothrow overloads return `nullptr`, but `std::nothrow` itself is a libstdc++ object: a pure `-nostdlib++` executable must avoid `new (std::nothrow)` (the freestanding smoke does).
- The bridge does not make `std::vector`, `std::string` or other hosted STL containers freestanding. They still need their own runtime support. Use MICS containers or the ABIX fixed-capacity tables for no-STL code.
- Do **not** put this target in `abix-runtime-rcu`, `abix-runtime-pool`, or any other shared library. A DSO-level replacement is process-wide on ELF and can cross module heaps on Windows.
