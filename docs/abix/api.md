# ABIX API Reference

<p align="center">
  <a href="api_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [Architecture Overview](#architecture-overview)
- [Composable loader and contract (v0.6.0)](#composable-loader-and-contract-v060)
- [ABI Metadata Runtime and AMC](#abi-metadata-runtime-and-amc)
- [1. `SKL/ABIX/Util/Config.h` — Platform Detection & Core Enums](#1-abixutilconfigh--platform-detection--core-enums)
- [2. `SKL/ABIX/Runtime/Type.h` — Core Types](#2-abixruntimetypeh--core-types)
- [3. `SKL/ABIX/DLL/Export.h` — Registration Macros](#3-abixdllexporth--registration-macros)
- [4. `SKL/ABIX/DLL/Object.h` — DLL Module Wrapper](#4-abixdllobjecth--dll-module-wrapper)
- [5. `SKL/ABIX/DLL/Function.h` — Typed Function Handles](#5-abixdllfunctionh--typed-function-handles)
- [6. `SKL/ABIX/DLL/FnSig.h` — Compile-time Signature Hashing](#6-abixdllfnsigh--compile-time-signature-hashing)
- [7. `SKL/ABIX/Runtime/TypeSig.h` — Type Signature Hashing](#7-abixruntimetypesigh--type-signature-hashing)
- [8. `SKL/ABIX/Runtime/Search.h` — Table Search Functions](#8-abixruntimesearchh--table-search-functions)
- [9. `SKL/ABIX/Runtime/Closure.h` — Cross-Boundary Closure](#9-abixruntimeclosureh--cross-boundary-closure)
- [10. Smart Pointers (`SKL/ABIX/DLL/DLLPtr.h`)](#10-smart-pointers-abixdlldllptrh)
- [11. `SKL/ABIX/Bridge/Refl.h` — Dynamic mics Integration](#11-abixbridgereflh--dynamic-mics-integration)
- [12. `SKL/ABIX/Error/` — Error Identity](#12-abixerror--error-identity)
- [13. Complete Usage Example](#13-complete-usage-example)

</details>

This document covers the ABIX cross-DLL function calling library (`SKL/ABIX/`).

## Architecture Overview

```mermaid
flowchart TB

    A["Registration Layer<br/>Compile Time"]

    B["ABI Description Layer<br/>ABI Metadata"]

    C["Dynamic Loading Layer<br/>Runtime"]

    D["Invocation Layer<br/>C++ Wrapper"]

    A --> B --> C --> D

    A --- A1["Registration Macros<br/>SKL_ABIX_DEFINE_TABLE<br/>SKL_ABIX_ENTRY"]

    A --- A2["Template Generation<br/>constexpr Hash<br/>Function Signature"]

    B --- B1["table<br/>(POD Export Table)"]

    B --- B2["entry[]<br/>Name / Signature / Version<br/>Function Pointer / Hash"]

    B --- B3["magic<br/>format_version"]

    C --- C1["dll::Object<br/>(Module Wrapper)"]

    C --- C2["load / unload<br/>reload / ref_count"]

    C --- C3["abi_get_table()<br/>ABI Table Export & Symbol Resolution"]

    D --- D1["dll::Function&lt;Sig, CC&gt;<br/>Typed Function Handle"]

    D --- D2["runtime::Closure&lt;R(Args...)&gt;<br/>8-byte Closure"]

    D --- D3["*_dll_ptr<br/>Smart Pointer System"]
```

## Composable loader and contract (v0.6.0)

v0.6.0 splits the loader stack so a host no longer has to link ABIX's private runtime just to call `dlopen + dlsym`:

| Package               | Provides                                                                                   | Does not depend on                                      |
| --------------------- | ------------------------------------------------------------------------------------------ | ------------------------------------------------------- |
| `abix.loader`         | `loader::Module`, `loader::Options`, `loader::AllocatorOps`                                | RCU state, ABIX table, MICS                             |
| `abix.proxy`          | `contract::View`, `NullContract`, `find_expected`, `InterfaceRef` / `Proxy`, `DomainProxy` | OS loader, RCU state                                    |
| `abix.lifetime`       | `RcuSlot`, `RwLockSlot`, `RefCountSlot`, `UnsafeSlot`                                      | RCU state/table/OS loader; `RcuSlot` links `abix.state` |
| `abix.wasm`           | `CABI/WASM/ABI.h`, `CABI/WASM/Codec.h`, `CABI/WASM/Contract.h`                             | runtime, MICS, OS loader, ABIX table                    |
| `abix.dll`            | `dll::Object`, `dll::Function`, RCU lifetime                                               | —                                                       |
| `abix.state`          | allocator and RCU domain (`libstate.so`)                                                   | OS loader, ABIX table                                   |
| `abix.runtime-capi`   | hash-index build/lookup and slot pool (`libruntime-capi.so`)                               | C++ forwarding layer                                    |
| `abix.interface-capi` | interface catalog, module lease and discovery (`libinterface-capi.so`)                     | C++ forwarding layer                                    |
| `abix.binary-capi`    | ELF / Mach-O / PE parser (`libbinary-capi.so`)                                             | C++ binary model                                        |
| `abix.abix`           | umbrella over the dll, runtime, interface and proxy layers                                 | —                                                       |

`loader::Module` owns one OS module reference, copies its path for diagnostics and uses malloc/free unless the caller injects `AllocatorOps`. It is the boost::dll-equivalent layer: it does not promise reload safety, and a symbol is invalid after `close()`.

`contract::View` borrows a `runtime::Table` and performs the same linear name/hash/signature/version lookup as `runtime::find_linear`. It deliberately does not include `Runtime/Search.h` (and therefore not `Util/Mem.h` or the runtime support library). The runtime still exposes `HashIndex` / `find_index`; the build/lookup algorithm is compiled into `libruntime-capi` and called through `CABI/Search.h` for large tables.

`ABIX::lifetime` publishes one object per slot with an explicit policy. `RcuSlot` (`Lifetime/Rcu.h`) waits for a real grace period and needs the RCU domain at link time; use `ABIX::lifetime_rcu` for it. `RwLockSlot` (`Lifetime/RwLock.h`) uses a shared/exclusive lock, so readers do not serialize and a writer waits. `RefCountSlot` (`Lifetime/RefCount.h`) returns `busy` instead of waiting while a call is active. `UnsafeSlot` (`Lifetime/None.h`) has no protection and is named to make that visible. Only `RcuSlot` is the default `ABIX::dll` path.

`ABIX::wasm` is the header-only WASM profile surface. `CABI/WASM/ABI.h` carries the C value shapes and `abix_wasm_check_contract`; `CABI/WASM/Codec.h` encodes/decodes canonical scalars, strings, spans, POD, handles, errors, interfaces and events; `CABI/WASM/Contract.h` computes `abix_wasm_contract_id` over the canonical `.wasmcontract` body. It links no runtime and no MICS. See [`wasm-profile.md`](wasm-profile.md) and [`wasm-contract.md`](wasm-contract.md).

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

The existing `dll::Object` API is unchanged; internally it now loads through `loader::Module` and resolves raw symbols through the same OS layer.

## ABI Metadata Runtime and AMC

The POD DLL export table documented below remains ABIX's public call ABI. AMC metadata is separate from that table: it describes selected native C++ ABI surfaces in a `.abix` artifact and can project those records as C++17 `constexpr` descriptors. The artifact contains type/layout, field, function, symbol, hash, compatibility, and map data. Its wire format is documented in [`.abix` format notes](abix.md).

### Build, inspect, and compare artifacts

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

`amc diff` records identical, layout-compatible, map-compatible, or incompatible types. The generated `MapPrivate<A, B>` plan performs copy/default operations; integer and floating conversions require an explicit native converter and therefore do not silently reinterpret values.

`amc-dump diff` is the human/JSON inspection counterpart: it computes the same core compatibility report without writing an artifact, and prints both artifact identities plus compatibility records and Map operations. Plain `amc-dump` reflects every currently defined `.abix` section, including the optional compatibility, map, and map-operation sections.

### `runtime::TypeRegistry`

Headers: `SKL/ABIX/Metadata/Descriptor.h`, `SKL/ABIX/Runtime/TypeRegistry.h`.

`ModuleDescriptor` is the generated, static view of one metadata module. `runtime::TypeRegistry<Capacity>::register_module()` first validates the entire module, including type references and duplicate IDs, then registers it atomically from the caller's perspective. The registry retains canonical `model::TypeDesc`/`TypeLayout` views alongside generated descriptors. Registration is keyed by `(TypeID, version)`: a repeated `TypeID` within the same version must carry an identical `LayoutHash` (Boundary #1), while a later version may carry a different layout and coexists as its own entry.

| API                                                                      | Result                                                                                       |
| ------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------- |
| `register_module(const ModuleDescriptor&)`                               | `runtime::RegisterStatus`; rejects malformed, duplicate, oversized, or unresolved modules    |
| `register_module(const ModuleDescriptor&, uint32_t version)`             | Versioned registration; the same `TypeID` may coexist across versions with different layouts |
| `find_by_id(TypeId)`                                                     | Generated `runtime::RegistryEntry`, or `nullptr`; returns the newest version                 |
| `find_type(TypeId, uint32_t version)`                                    | Entry for that exact `(TypeID, version)` pair, or `nullptr`                                  |
| `module_version(const ModuleDescriptor&)` / `parse_version(const char*)` | Leading decimal integer of a module version string (`"2.1"` → `2`)                           |
| `type_of<T>()`                                                           | Entry selected by generated `TypeTraits<T>::type_id`                                         |
| `canonical()`                                                            | Underlying bounded `metadata::TypeRegistry` view                                             |

`type_of<T>()` is intentionally available only for types whose generated header defines `TypeTraits<T>`. Enable those specializations explicitly:

```cpp
#include "my_native_types.hpp"
#define AMC_GENERATED_DECLARE_NATIVE_TYPE_TRAITS
#include "package_metadata.hpp"

skl::abix::runtime::TypeRegistry<128> registry;
if (registry.register_module(amc_generated::amc_module) ==
    skl::abix::runtime::RegisterStatus::ok) {
    const auto *metadata = registry.type_of<my::NativeType>();
    // metadata is non-null after successful registration.
}
```

ABIX Runtime and AMC core metadata are covered by reproducible self-description tests. This is metadata self-hosting, not C++ compiler-source self-hosting: AMC's C++ provider continues to depend on Clang/LLVM semantic analysis.

## 1. `SKL/ABIX/Util/Config.h` — Platform Detection & Core Enums

**Namespace:** `skl::abix`

### Platform Macros

| Macro                   | Value                                           | Description                                                                                                                                          |
| ----------------------- | ----------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| `SKL_ABIX_WINDOWS`      | `1` or `0`                                      | Windows platform detection                                                                                                                           |
| `SKL_ABIX_CALL_CDECL`   | `__cdecl` or empty                              | `__cdecl` calling convention attribute                                                                                                               |
| `SKL_ABIX_CALL_STDCALL` | `__stdcall` or empty                            | `__stdcall` calling convention attribute                                                                                                             |
| `SKL_ABIX_DLL_EXPORT`   | `__declspec(dllexport)` or visibility attribute | Provider-side export for fixed C module entries (`abi_get_table`, `abix_module_query`, provider handles). ABIX has no shared core library to import. |
| `SKL_ABIX_MAGIC64`      | `0xFDFDFDFDFDFDFDFDULL`                         | Magic number for control blocks                                                                                                                      |

## 2. `SKL/ABIX/Runtime/Type.h` — Core Types

**Namespace:** `skl::abix::runtime`

### Type Aliases

| Symbol        | Type       | Description                                   |
| ------------- | ---------- | --------------------------------------------- |
| `sig_t`       | `uint64_t` | Function signature hash (FNV-1a 64-bit)       |
| `name_hash_t` | `uint32_t` | Function name hash (FNV-1a 32-bit)            |
| `version_t`   | `uint64_t` | Version token (FNV-1a hash of version string) |
| `index_t`     | `uint32_t` | Entry index within the table                  |

### Constants

| Constant                        | Value          | Description                       |
| ------------------------------- | -------------- | --------------------------------- |
| `SKL_ABIX_TABLE_MAGIC`          | `0xAB1E7A81U`  | Table magic number for validation |
| `SKL_ABIX_TABLE_FORMAT_VERSION` | `0.1.0` packed | Table format version              |
| `SKL_ABIX_ENTRY_HOT`            | `0x1ULL`       | Hot entry flag                    |

### `runtime::Entry` — Function Table Entry

```cpp
struct Entry {
    const char *name;       // Function name (null-terminated C string)
    sig_t sig;              // Compile-time signature hash
    version_t version;      // Version token (0 = unversioned)
    uintptr_t fnptr;        // Function pointer (uintptr_t for portability)
    name_hash_t name_hash;  // 32-bit FNV-1a hash of name
    uint32_t flags;         // Bit flags (SKL_ABIX_ENTRY_HOT = 0x1)
};
```

### `runtime::Table` — Export Table

```cpp
struct Table {
    uint32_t count;          // Number of entries
    uint32_t magic;          // Must equal SKL_ABIX_TABLE_MAGIC
    uint32_t format_version; // Must equal SKL_ABIX_TABLE_FORMAT_VERSION
    uint32_t reserved;       // Reserved for future use
    const Entry *entries;    // Pointer to entry array (count elements)
};
```

### `runtime::make_table()`

```cpp
template<size_t N>
inline const Table *make_table(const Entry (&arr)[N]) noexcept;
```

Creates a static `Table` from a compile-time entry array. Used internally by `SKL_ABIX_DEFINE_TABLE`.

## 3. `SKL/ABIX/DLL/Export.h` — Registration Macros

**Namespace:** `skl::abix`

### Export Table Macros

| Macro                                               | Description                                                                                                  |
| --------------------------------------------------- | ------------------------------------------------------------------------------------------------------------ |
| `SKL_ABIX_DEFINE_TABLE(...)`                        | Define the export table with a comma-separated list of `SKL_ABIX_ENTRY*` macros. Generates `abi_get_table()` |
| `SKL_ABIX_ENTRY(name, func)`                        | Register a function with `Cdecl` calling convention and version `0`                                          |
| `SKL_ABIX_ENTRY_CC(name, func, cctype)`             | Register a function with a specific calling convention (`Cdecl` or `Stdcall`)                                |
| `SKL_ABIX_ENTRY_FULL(name, func, cctype, ver, flg)` | Register a function with all parameters: calling convention, version, and flags                              |
| `SKL_ABIX_VERSION("1.0")`                           | Create a version token from a version string (FNV-1a hash)                                                   |

### Calling Convention Pickers

| Macro                      | Expands To                      |
| -------------------------- | ------------------------------- |
| `SKL_ABIX_CCPICK(Cdecl)`   | `::skl::abix::cc::tag::Cdecl`   |
| `SKL_ABIX_CCPICK(Stdcall)` | `::skl::abix::cc::tag::Stdcall` |

### Memory Allocation

All ABIX-internal allocation goes through the process-wide `abix_allocator` table in `SKL/ABIX/CABI/Allocator.h`. The default path delegates to MICS's aligned `malloc`/`free` policy; the installed-table path keeps ABIX's own set-once and temporary-pair semantics. A host installs its own table with `abix_allocator_set()` before the first ABIX allocation; after that the path is frozen so a free never crosses allocators.

| ABI function                                  | Description                                                                                 |
| --------------------------------------------- | ------------------------------------------------------------------------------------------- |
| `abix_allocator_set(table)`                   | Set once: `OK`, `INVALID`, `ALREADY_SET`, or `TOO_LATE` after the first allocation          |
| `abix_allocator_get()`                        | Installed table, or `nullptr` while the default is active                                   |
| `abix_allocator_alloc(size, align)`           | Persistent allocation used by `mem::alloc` / `mem::create`                                  |
| `abix_allocator_free(ptr)`                    | Persistent release                                                                          |
| `abix_allocator_alloc_temporary(size, align)` | Temporary allocation; falls back to the persistent pair when no temporary pair is installed |
| `abix_allocator_free_temporary(ptr)`          | Temporary release with the same fallback                                                    |

`abix_allocator` carries `abi_version`, `struct_size`, `context`, `allocate`, `deallocate`, optional `temporary_context`, `allocate_temporary`, `deallocate_temporary`. The temporary pair is optional; when it is null the temporary path calls the persistent one. `temporary_context == nullptr` means "use `context`". The adapter owns alignment, thread safety and the lifetime of both contexts.

ABIX and MICS do not maintain two competing memory domains. ABIX owns the process-wide allocator ABI; MICS consumes it through `alloc_policy`. `SKL/ABIX/Bridge/MICSAllocator.h` provides:

| Function                                    | Description                                                     |
| ------------------------------------------- | --------------------------------------------------------------- |
| `bridge::mics_allocator_policy()`           | MICS `alloc_policy` backed by `abix_allocator_alloc/free`       |
| `bridge::mics_temporary_allocator_policy()` | Same, backed by the temporary pair (or its persistent fallback) |

Use it for MICS containers and `TypeStorage`:

```cpp
URefl::vector_builder<T> builder(skl::abix::bridge::mics_allocator_policy());
DRefl::TypeStorage storage =
    DRefl::TypeStorage::from_policy(skl::abix::bridge::mics_allocator_policy());
```

Do not alias `abix_allocator` to `mics::util::alloc_policy`: the former has set-once, C ABI and temporary-allocation semantics; the latter is a per-container injection point.

C++ helpers in `SKL/ABIX/Util/Mem.h` (`skl::abix::mem`):

| Function                                                             | Description                                   |
| -------------------------------------------------------------------- | --------------------------------------------- |
| `mem::alloc(n)` / `mem::alloc_aligned(n, align)`                     | Persistent allocation                         |
| `mem::alloc_temporary(n)` / `mem::alloc_temporary_aligned(n, align)` | Temporary allocation                          |
| `mem::alloc_array(count, elem, align)`                               | Overflow-checked persistent array allocation  |
| `mem::alloc_array_temporary(count, elem, align)`                     | Overflow-checked temporary array allocation   |
| `mem::create<T>(args...)` / `mem::destroy<T>(p)`                     | Placement construction on the persistent path |
| `mem::create_array<T>(n)` / `mem::destroy_array<T>(p, n)`            | `new T[n]` / `delete[]` replacement           |
| `mem::create_temporary<T>(args...)` / `mem::destroy_temporary<T>(p)` | Placement construction on the temporary path  |
| `mem::zalloc(n)`                                                     | Zero-initialised persistent allocation        |
| `mem::dealloc(p)` / `mem::dealloc_aligned(p)`                        | Persistent release                            |
| `mem::dealloc_temporary(p)`                                          | Temporary release                             |

The current classification is:

- Persistent: `Closure`, `Object::Control`/`Image`, `ModuleControl`'s wait state, `SharedPtr`/`RefPtr` control blocks, hash-index slot buffers, the immortal RCU domain, and `OwnedText` (Function name / Object path).
- Temporary: RCU `RetiredNode` (retire queue until the grace period reclaims it).

### Runtime profile (`ABIX_RUNTIME_PROFILE=c`)

The default runtime profile uses the C++ standard synchronization types. The C profile removes them from the public runtime headers:

```bash
cmake -S . -B build/freestanding -G Ninja \
  -DABIX_RUNTIME_PROFILE=c \
  -DBUILD_TESTING=ON \
  -DBUILD_BENCHMARKS=OFF
```

| Default profile             | C profile                                                                |
| --------------------------- | ------------------------------------------------------------------------ |
| `std::mutex`                | `pthread_mutex_t` / `SRWLOCK`                                            |
| `std::condition_variable`   | `pthread_cond_t` / `CONDITION_VARIABLE`                                  |
| `std::unordered_map`        | fixed `ModuleTable` array (`SKL_ABIX_MODULE_TABLE_CAPACITY`, default 64) |
| `std::chrono::milliseconds` | `wait_for_idle_ms(control, ms)`                                          |
| `std::this_thread::yield()` | `sched_yield()` / `SwitchToThread()`                                     |

`SKL/ABIX/Util/Sync.h` is the only place that selects the implementation. `ModuleControl` still stores just a pointer to its runtime wait state, so the profile does not change the caller-visible struct layout. The build also compiles `test/freestanding/profile_compile.cpp` as an object-only probe with `-ffreestanding -fno-exceptions -fno-rtti -nostdlib++`; it does not link, but it fails if a removed STL dependency returns to the runtime headers.

The runnable smoke covers lease acquire/release, idle waiting, module-table reservation and manifest validation:

```bash
cmake --build build/freestanding --target abix_freestanding_smoke
ctest --test-dir build/freestanding -R abix-freestanding-smoke --output-on-failure
```

The executable itself is linked with `-nostdlib++`; the runtime DSO still needs C++ TLS destructor support because the RCU reader slot is `thread_local`. The C profile removes STL from the public headers, not the TLS ABI requirement.

Public runtime headers use `SKL/ABIX/Util/Atomic.h` (compiler `__atomic` / MSVC interlocked intrinsics) rather than `std::atomic`, and the optional `BinaryImage` headers use MICS `vector` / `string_view` plus an owned `Text` type rather than `std::vector` / `std::string`. For applications that need ordinary `new`/`delete` to use the ABIX allocator, the separate static-only `abix-new-bridge` target is opt-in; its mandatory deployment requirements are in [`new-bridge.md`](new-bridge.md).

Size report (Release, x86-64, current host):

| Artifact             | default text | C text | default total | C total |
| -------------------- | -----------: | -----: | ------------: | ------: |
| `libstate.so`        |            — |      — |             — |       — |
| `libruntime-capi.so` |            — |      — |             — |       — |

The current mcpp workspace tracks freestanding size and ABI closure in CI; the legacy CMake size probe belongs to the v0.6.0 line.

## 4. `SKL/ABIX/DLL/Object.h` — DLL Module Wrapper

**Namespace:** `skl::abix::dll`

### `dll::CallError` Diagnostics

`CallError` is the detail vocabulary behind a `Status`. Public API returns `Status`; a `Status` converts from and compares with `CallError` when a caller needs the exact reason.

| Value                  | Description                                                                                                                                  |
| ---------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| `none`                 | No error                                                                                                                                     |
| `not_loaded`           | DLL is not loaded                                                                                                                            |
| `not_found`            | Function name not found in the export table, or the raw symbol is absent                                                                     |
| `sig_mismatch`         | Signature hash does not match                                                                                                                |
| `version_mismatch`     | Version token does not match                                                                                                                 |
| `stale_handle`         | Cannot unload while live handles reference the module                                                                                        |
| `table_changed`        | Table content changed after handle was resolved                                                                                              |
| `invalid`              | Invalid handle or corrupted closure                                                                                                          |
| `load_failed`          | DLL load failed (missing file, bad table, etc.)                                                                                              |
| `unloading`            | DLL is currently unloading (RCU grace period)                                                                                                |
| `lock_timeout`         | The Control writer lock was not acquired within the configured reclaim timeout (only possible when `set_reclaim_timeout_ms()` is non-zero)   |
| `runtime_unavailable`  | No reader slot could be taken: the process reader table is full, or this image's RCU layout does not match `libstate`. The call was not made |
| `loader_missing`       | `LoadOptions::loader_id` is non-zero but no backend is registered for it; there is no `dlopen` fallback                                      |
| `loader_abi_mismatch`  | An injected backend/resolver/integrity record has the wrong `abi_version` or a too-small `struct_size`                                       |
| `metadata_unavailable` | The backend has no readable ABIX metadata region                                                                                             |
| `image_invalid`        | A custom backend returned an unusable image, or its map/initializer step failed                                                              |
| `resolver_missing`     | A custom image has no resolver and the backend has no `symbol` callback                                                                      |
| `integrity_failed`     | Artifact digest or signature verification failed                                                                                             |

### Explicit error reporting

There is no TLS error slot. Failures are returned by value as `Status`; the detailed `CallError` values remain available for branching:

```cpp
const Status loaded = lib.load(path);
if (!loaded) {
    // loaded names the reason; lib is unchanged
}

const Status reloaded = lib.reload(path);
if (!reloaded) {
    // reloaded == load_failed; the previous image is still loaded
}

const Status unloaded = lib.unload();
if (!unloaded) {
    // unloaded == stale_handle while a Function or RawFunction handle is alive
}
```

`dll::Function::try_resolve()` is the matching explicit form for symbol resolution. `call(args...)` is the checked call: the non-void form returns `StatusOr<R>` and the void form returns `Status`, so a failure is never confused with a valid `0`/`nullptr` result. Use `try_call(out, args...)` when an output reference is more convenient, or the checked interface path at an interface boundary.

### `dll::Object`

| Method                       | Returns                      | Description                                                                                                                                                                                                                                                           |
| ---------------------------- | ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `load(path, options = {})`   | `Status`                     | Load a DLL/SO, resolve `abi_get_table()` according to `LoadOptions::mode`, validate magic/version and build the hash index **with no lock held**, then publish the image under the writer lock. A failed load leaves the previous image in place (same as `reload()`) |
| `unload()`                   | `Status`                     | Refuses with `stale_handle` while any `Function` or `RawFunction` handle is alive; otherwise swaps the image out and retires it for the domain to reclaim after a grace period. `nodelete` releases the reference but keeps the image mapped                          |
| `force_unload()`             | `void`                       | Detach and free the image immediately, bypassing the grace period (the caller must already have excluded readers)                                                                                                                                                     |
| `reload(path)`               | `Status`                     | Load the new module with the current options and build its index with no lock held, swap it in atomically, then retire the previous image (EBR-protected, not a `force_unload` + `load`). A raw object stays raw                                                      |
| `reload(path, options)`      | `Status`                     | Reload with explicit options; those become the inherited options on success                                                                                                                                                                                           |
| `is_loaded()`                | `bool`                       | `state == rcu::State::active` and an image is published                                                                                                                                                                                                               |
| `load_mode()`                | `LoadMode`                   | Actual mode of the current image (`automatic` resolves to `contract` or `raw`)                                                                                                                                                                                        |
| `is_degraded()`              | `bool`                       | True only when `automatic` found no table and fell back to raw                                                                                                                                                                                                        |
| `get_table()`                | `const runtime::Table*`      | The validated export table of the current image; `nullptr` in raw mode                                                                                                                                                                                                |
| `module()`                   | `module_handle`              | Raw OS module handle (`HMODULE` on Windows, `void*` on POSIX)                                                                                                                                                                                                         |
| `module_path()`              | `const char*`                | Path this object was loaded from (POSIX takes a second OS reference with it)                                                                                                                                                                                          |
| `find_symbol(name)`          | `void*`                      | Untyped, unprotected OS symbol lookup (fixed entry points such as `abi_get_table`); not the name+sig table, and no protection is held: valid only while the module stays loaded, so re-resolve after a reload instead of caching it                                   |
| `resolve_raw<Sig>(name)`     | `StatusOr<RawFunction<Sig>>` | Typed raw lookup inside an RCU read-side section. Performs no signature/version/layout validation; the handle pins the Control and fails with `table_changed` after a reload                                                                                          |
| `metadata()`                 | `MetadataRegion`             | Borrowed raw metadata region from a custom backend; empty for the OS loader. Valid until the next load/reload/unload; ABIX does not parse it                                                                                                                          |
| `metadata_region(out)`       | `Status`                     | Fail-closed form: writes the view and returns `metadata_unavailable` when the image has no region                                                                                                                                                                     |
| `image_acquire()`            | `Image*`                     | Current image pointer (used by the unload path)                                                                                                                                                                                                                       |
| `ref_count()`                | `uint32_t`                   | Number of live `dll::Function` / `dll::RawFunction` handles (strong references to the shared `Control`)                                                                                                                                                               |
| `enter_read()`               | `const runtime::Table*`      | Enter a read-side critical section and return the current table, or `nullptr` (setting `CallError::unloading`) when nothing is loaded                                                                                                                                 |
| `exit_read()`                | `void`                       | Leave the read-side critical section                                                                                                                                                                                                                                  |
| `set_reclaim_timeout_ms(ms)` | `void`                       | Bound how long an operation waits for a retired image's grace period; a _duration_, derived fresh per operation, 0 = unbounded. See "Bounding a Reclaim Wait"                                                                                                         |
| `reclaim_timeout_ms()`       | `uint64_t`                   | The configured duration                                                                                                                                                                                                                                               |
| `reclaim_outcome()`          | `ReclaimOutcome`             | What happened to the image retired by the most recent operation                                                                                                                                                                                                       |

**Writer-lock scope.** `load`/`reload`/`unload` hold the per-`Object` Control writer lock **only for the image swap**: loading the module, building the index and waiting for a retired image's grace period all happen outside it (the image is retired after the lock is released). This keeps the wait for that lock O(one swap) instead of O(module load + index build + grace period). When `set_reclaim_timeout_ms()` is non-zero that duration also bounds the lock acquisition, which then reports `CallError::lock_timeout` and changes nothing; the default (0) waits indefinitely, as before.

**Loader modes.** `LoadMode` selects the contract boundary; `LoadOptions` also carries the platform flags. The default is the historical contract-only, `NOW | LOCAL` load, so raw mode is always explicit.

```cpp
enum class LoadMode : uint8_t { contract = 0, raw = 1, automatic = 2 };

struct LoadOptions {
    // Extensible layout: the header leads, the 0.7.0 loader fields follow.
    uint32_t abi_version = ABIX_LOAD_OPTIONS_VERSION;   // 0.1.0
    uint32_t struct_size = 0;                           // filled with sizeof(LoadOptions)
    LoadMode mode = LoadMode::contract;
    bool lazy = false;       // POSIX RTLD_LAZY; Windows no-op (/DELAYLOAD is link-time)
    bool global = false;     // POSIX RTLD_GLOBAL; Windows no-op
    bool nodelete = false;   // POSIX RTLD_NODELETE; Windows pins the module
    uint32_t loader_id = 0;  // 0 = built-in OS loader; otherwise a registry id
    uint32_t reserved0 = 0;
    uintptr_t resolver = 0;  // optional abix_symbol_resolver* for a custom backend
    uintptr_t integrity = 0; // optional abix_integrity_provider*
    uint64_t reserved1 = 0;
    const uint8_t *signature = nullptr; // detached signature envelope
    size_t signature_size = 0;
};
```

- `contract` requires a valid ABIX table. A missing getter, a null table or a bad magic/version fails with `load_failed`.
- `raw` never calls the table getter, even when the module exports one. `get_table()` is `nullptr`.
- `automatic` uses contract mode when a valid table is present; when the getter is absent it falls back to raw and reports `is_degraded() == true`. A present but malformed table is still a hard `load_failed`; a broken contract is never treated as "no contract".
- `reload(path)` inherits the canonical options snapshot stored on `Control`; `reload(path, options)` replaces it. `load_options()` returns that snapshot.
- An unknown `abi_version`, a `struct_size` smaller than this library's layout, or an out-of-range `mode` fails closed with `CallError::invalid`; nothing is published.
- `loader_id == 0` selects the built-in OS loader. A non-zero id is looked up in the process loader registry; an unknown id fails with `loader_missing` and never falls back to `dlopen`.
- For a custom backend, `resolver` / `integrity` are optional direct pointers to `abix_symbol_resolver` / `abix_integrity_provider`. The resolver wins over the backend's optional `symbol`; both records must match their `abi_version`/`struct_size` or the load fails with `loader_abi_mismatch`.
- `integrity` may also be used with the built-in OS loader. When set, `load`/`reload` call `artifact_digest(path, digest)` and then `verify(digest, signature, signature_size)` **before** any backend `open` or OS load. A failed digest or signature returns `integrity_failed` and the loader never sees the path.
- Setting `resolver` with `loader_id == 0` is a configuration error (`invalid`): the built-in OS loader already uses `DlResolver`.
- `nodelete` means "release the reference, keep the image mapped". It is not a leak: `unload()` succeeds, but the OS image is pinned for process lifetime.

**Raw mode.** `resolve_raw<Sig>(name)` is the typed, lifetime-checked counterpart of `dll::Function` for modules without an ABIX table. `dlsym`/`GetProcAddress` only guarantee the name; the caller owns the signature, version and layout. The handle holds `SharedPtr<Control>` like a `Function`, so `unload()` is refused while it is alive, and an old handle fails with `table_changed` after a reload. `Function::raw()` returns `RawPointer<Fn>`, a non-callable pointer-plus-image snapshot; `RawFunction` is the callable handle.

```cpp
dll::Object lib;
dll::LoadOptions options;
options.mode = dll::LoadMode::raw;
if (!lib.load("plain_plugin.so", options)) return;

auto add = lib.resolve_raw<int(int, int)>("raw_add");
if (!add) return;                    // not_loaded / not_found / runtime_unavailable
auto result = add->call(2, 3);       // StatusOr<int>; no signature validation
```

**Usage Example:**

```cpp
dll::Object lib;
if (lib.load("my_plugin.dll")) {
    const runtime::Table *t = lib.get_table();
    // Use the table...
    lib.unload();  // Only succeeds if no live handles and no active readers
}
```

### RCU Non-Blocking Unload

ABIX implements RCU (Read-Copy-Update) with epoch-based reclamation (EBR) for thread-safe DLL unloading. The design uses compiler-builtin atomic operations (`_Interlocked*` on Windows, `__atomic_*` on POSIX) to avoid `<atomic>` ABI compatibility issues.

**Architecture:**

| Role   | Operation                                  | Notes                                                                                |
| ------ | ------------------------------------------ | ------------------------------------------------------------------------------------ |
| Reader | `enter_read()` -> `rcu::Domain::enter()`   | Records the current global epoch; lock-free, uncontended                             |
| Reader | `exit_read()` -> `rcu::Domain::exit()`     | Marks this thread quiescent (epoch = 0)                                              |
| Writer | `unload()` -> `retire()` + `synchronize()` | Pushes the old image onto the retired list, waits for readers to pass, then reclaims |
| Writer | `reload()` -> `retire()` + `synchronize()` | Atomically swaps in the new image, retires the old one asynchronously                |

**Design:**

- **Global EBR domain**: every `dll::Object` shares the same `rcu::Domain` singleton, so epoch advancement applies to all modules at once. There is no per-module reader counter.
- **Thread-local state**: each thread registers itself in TLS on its first `enter()`; `exit()` only writes its own cache line, so readers never contend.
- **Retire batching**: `retire()` accumulates up to 64 objects in a thread-local batch before publishing them to the global list, which keeps the writer lock out of the per-retire path.
- **Two reclaim classes**: `retire()` puts an object in the _batched_ class, which `synchronize()` reclaims only when it advances the epoch (once every `SKL_ABIX_RCU_EPOCH_BATCH` calls). `retire_eager()` puts an object in the _eager_ class, which `synchronize_eager()` reclaims on its next call without touching the batched schedule. Both share the same grace period but keep separate "reclaimed up to" watermarks. `Object::reload` uses the split so that a swapped-out index slot array is reusable by the very next `build`, while the module image keeps the batched delay (which is what keeps an alternating hot reload on the loader's already-resident path).
- **Zero `<atomic>` dependency**: atomics operate on plain integers and pointers via compiler builtins, so the layout does not vary across STL implementations.
- **`force_unload` bypasses the grace period**: it detaches and frees the image immediately, so the caller must already have excluded readers. `unload()` and `reload()` do _not_ bypass EBR; they retire the old image and let the domain reclaim it.

**Usage Example:**

```cpp
// Thread 1: Reader
auto add = dll::Function<int(int, int)>(lib, "add");
auto result = add.call(2, 3);  // call() auto-calls enter_read/exit_read

// Thread 2: Unloader
lib.unload();  // retires the old image -> synchronize -> reclaim
```

### `rcu::Domain` (`SKL/ABIX/RCU/Domain.h`)

**Namespace:** `skl::abix::rcu`

| Member                          | Returns                 | Description                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| ------------------------------- | ----------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `process()`                     | `DomainProxy&`          | Process-wide domain owned by `libstate` (not a module-local static), so every DSO shares it. The address is resolved through the C ABI once per image and then cached; the cache is a pointer, not a second owner                                                                                                                                                                                                                                                       |
| `shared_layout_ok()`            | `bool`                  | Whether `SKL_ABIX_RCU_MAX_READERS`, the cache-line size and the reader/epoch layouts match `libstate`. A mismatch makes `enter()` return false and `dll::Function::call()` report `runtime_unavailable`                                                                                                                                                                                                                                                                 |
| `enter()`                       | `bool`                  | Enter a read-side critical section: publishes the current global epoch and rechecks that a writer did not advance in between; lock-free. Returns false when this image cannot take a reader slot (process table full, or the runtime layout does not match), in which case no section was entered. Do not load the protected pointer before a true result — use `LockGuard::load()`                                                                                     |
| `exit()`                        | `void`                  | Leave the critical section: publishes quiescence (epoch = 0) with a release store; the writer's acquire scan makes the reader's last access happen-before any reclaim. A no-op when the matching `enter()` returned false                                                                                                                                                                                                                                               |
| `retire(obj, reclaim)`          | `void`                  | Adds the object to the thread-local retired batch (**batched class**), published after 64 entries; reclaimed when `synchronize()` advances the epoch (every `SKL_ABIX_RCU_EPOCH_BATCH` calls, default 8)                                                                                                                                                                                                                                                                |
| `retire_eager(obj, reclaim)`    | `void`                  | Same, but the **eager class**: reclaimed by the next `synchronize_eager()`. For objects whose only value is becoming reusable soon (a swapped-out index buffer), without shortening the batched delay                                                                                                                                                                                                                                                                   |
| `retire_token(obj, reclaim)`    | `uint64_t`              | As `retire()`, but returns the epoch the object was queued at (0 when nothing was queued). Pair it with `reclaimed_through()` to ask "has the domain released it yet?" without observing the callback                                                                                                                                                                                                                                                                   |
| `reclaimed_through(token, cls)` | `bool`                  | Whether that class has been collected through `token`, i.e. every object retired at or before it has had its reclaim callback run. Monotonic per class, and only ever advanced after a proven grace period                                                                                                                                                                                                                                                              |
| `synchronize()`                 | `void`                  | Advances the global epoch (once every `SKL_ABIX_RCU_EPOCH_BATCH` calls), waits for every thread to pass, reclaims the safe **batched** objects                                                                                                                                                                                                                                                                                                                          |
| `synchronize_eager()`           | `void`                  | Advances the global epoch **immediately** and reclaims only the safe **eager** objects; the batched delay is unaffected. Cheap when there is nothing to collect                                                                                                                                                                                                                                                                                                         |
| `synchronize_until(deadline)`   | `bool`                  | Requests one grace period and waits at most until `Deadline`. `true` means the grace period **was proven** — nothing more: no promise that a collection scan ran or that any callback executed. `false` means it was **not proven** (the deadline expired, or another writer held the advancement): no reader is known to have left, no watermark moved, no callback ran. It always asks for a real grace period, so enabling it gives up the batched delay (see below) |
| `try_collect()`                 | `void`                  | Opportunistic reclaim: if the writer lock is free, scans and reclaims passed objects of both classes                                                                                                                                                                                                                                                                                                                                                                    |
| `global_epoch()`                | `uint64_t`              | Diagnostics: current global epoch                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| `stats()`                       | `Stats`                 | Snapshot of the optional advancement diagnostics (see below). All-zero, and lock-free, when the build does not enable them                                                                                                                                                                                                                                                                                                                                              |
| `reset_stats()`                 | `void`                  | Zeroes the diagnostic counters; a no-op when diagnostics are compiled out                                                                                                                                                                                                                                                                                                                                                                                               |
| `stats_enabled()`               | `static constexpr bool` | Whether this build collects the diagnostics                                                                                                                                                                                                                                                                                                                                                                                                                             |

**Design notes**

- **Thread-local state**: the first `enter()` on a thread registers it in TLS; `exit()` writes only that cache line.
- **`LockGuard` is a C++ scope object, not an ABI type**: it holds one `Domain*`, is non-copyable and non-movable, and is never passed through the C ABI. `domain()` returns the protected domain. The destructor clears the member, so a stale `valid()` check fails rather than passing; in Debug, `valid()` also requires this exact object to be on the calling thread's TLS construction ledger. Using a destroyed guard is still undefined behavior — the check is defense in depth, not a supported lifetime. The ledger makes the thread check independent of reusable OS thread ids. The guarded `dll::Function` overloads check validity and domain in every build, and thread ownership only in Debug.
- **Reader memory order**: `enter()` publishes the epoch with a seq_cst store and then re-reads the global epoch, so the publish cannot be reordered after that re-check; `exit()` publishes 0 with a release store. Release is enough on the exit side because `readers_passed()` loads the slot with acquire semantics: a scan that observes 0 has a happens-before edge from the reader's last access to the reclaim, and a scan that observes an older epoch simply waits. Relaxing the `enter()` publish to release reopens the reader-registration window this handshake closes. `test/rcu/rcu_tso_check.py` is an exhaustive TSO model of both cases and fails if these orders change.
- **The reader table is fixed and reusable**: `SKL_ABIX_RCU_MAX_READERS` (default 4096) slots are claimed on first `enter()` and released by the process-wide TLS owner at thread exit; a later thread reuses the slot. `readers_passed()` scans only the claimed high-water range, so thread churn does not grow memory or poll cost. `stats().registered_threads` reports the currently claimed slots, not the number of threads the host has ever created. A host that needs more concurrent readers configures the macro at build time; the value must match in every DSO.
- **Retire batching**: `SKL_ABIX_RCU_BATCH_PUBLISH` (default 64) objects accumulate locally to reduce global lock contention.
- **Callbacks run outside the writer lock**: collection detaches the eligible nodes under the lock, clears the advancement, then runs the reclaim callbacks lock-free. A callback may `retire()`/`enter()`/`exit()`, but a nested `synchronize()`/`try_collect()` on the same thread returns immediately instead of starting a second collection. `reclaimed_through()` advances only after the batch's callbacks return.
- **Two reclaim delays**: the batched class (default 8 synchronizations) keeps a swapped-out image mapped so that alternating hot reloads still hit the loader's already-resident path; the eager class (next synchronization) makes a swapped-out index buffer reusable by the next `build`. Each class has its own watermark, so one cannot swallow the other's safe epoch.
- **Advancement ownership**: a thread that takes the advancement owns `sync` and clears it on every path out; a thread that finds `sync` taken waits, retries, or times out, and never clears a `sync` it does not own.
- **Cache-line isolation**: the epoch block is `alignas(SKL_ABIX_RCU_CACHE_LINE_SIZE)` and sits apart from the writer lock.
- **Zero `<atomic>` dependency**: all atomics come from `SKL/ABIX/Util/Atomic.h`.

### Bounding a Grace-Period Wait

`rcu::Deadline` (`SKL/ABIX/RCU/Deadline.h`) says _how long_ to wait, never what to do when the wait runs out:

```cpp
namespace skl::abix::rcu {
class Deadline {
public:
    static constexpr Deadline never() noexcept;      // unbounded (the previous behaviour)
    static Deadline after_ms(uint64_t ms) noexcept;  // after_ms(0) is already expired
    constexpr bool bounded() const noexcept;
    bool expired() const noexcept;                   // reads the clock
};
}
```

`never()` is unbounded and never expired; `after_ms(0)` is a non-blocking probe that reports whether a grace period can be proven without waiting. The clock is monotonic and internal (QPC on Windows, `CLOCK_MONOTONIC` elsewhere), so ABIX takes no frame or wall-clock input from the host — a caller with a frame budget converts it to milliseconds itself. It is read only by a bounded wait, every 256 polls, so an unbounded wait costs nothing.

**What a bounded wait costs.** `synchronize_until()` always asks for a real grace period, so the epoch advances on every call instead of every `SKL_ABIX_RCU_EPOCH_BATCH` calls. That is the trade of enabling a bound: the batched deferral — which keeps recently retired modules mapped so an alternating hot reload hits the loader's already-resident path — is given up. Measured at 4.97x on `BM_Reload_AlternatingPaths` (17.3 us per iteration without a bound, 85.9 us with one). The default path, no bound configured, keeps the batched behaviour and its cost.

**What a deadline does not cover.** It bounds the wait only. Scheduling delay and the reclaim callbacks themselves (unmapping a module, freeing memory) can still take longer, so never read `after_ms(n)` as "this operation finishes within n ms".

**Who acts on a timeout.** Nobody automatically: a `false` result leaves the retired object in place — still mapped — and a later successful grace period reclaims it. There is deliberately no automatic forced unload, and no "never unmap" policy yet; see `dll::ReclaimOutcome` for what a `dll::Object` reports about its own retired image.

### Advancement Diagnostics

Advancement (who gets to run a grace period) is **preemptive and has no fairness guarantee**: a writer that cannot take the right retries, and there is no queue that would stop a later writer from overtaking it. Before designing such a mechanism it should be shown to be needed, so the domain can report what actually happens. The diagnostics are opt-in — define `SKL_ABIX_RCU_ENABLE_STATS` (CMake: `-DSKL_ABIX_RCU_ENABLE_STATS=ON`) — and compiled out entirely otherwise, leaving the reader path and the default advancement path untouched.

```cpp
auto s = skl::abix::rcu::DomainProxy::process().stats();
// s.advance_attempts, s.advance_contentions, s.advance_retries,
// s.advance_timeouts, s.advance_max_wait_ns, s.grace_period_timeouts,
// s.retired_backlog, s.retired_oldest_age_ns, s.registered_threads
```

The counters keep apart what a single "RCU timeout" number would conflate:

| Field                   | Meaning                                                                                                                                                        |
| ----------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `advance_attempts`      | Times a thread tried to take the advancement right                                                                                                             |
| `advance_contentions`   | Attempts that found another writer already owned it (`sync` set)                                                                                               |
| `advance_retries`       | Failed attempts retried by `synchronize_until()`                                                                                                               |
| `advance_timeouts`      | Gave up waiting for the advancement right at the deadline — **never got to run a grace period**                                                                |
| `advance_max_wait_ns`   | Longest observed wait for the advancement right (0 if never contended)                                                                                         |
| `grace_period_timeouts` | Owned the advancement but did not prove the grace period — **a reader held it open**                                                                           |
| `retired_backlog`       | Retired nodes published but not yet reclaimed, at the snapshot                                                                                                 |
| `retired_oldest_age_ns` | Age of the oldest such node, at the snapshot                                                                                                                   |
| `registered_threads`    | Currently claimed reader slots. Slots are released at thread exit and reused, so this reflects concurrency, not the number of threads the process ever created |

`advance_timeouts` and `grace_period_timeouts` are the two distinct failures; `deferred_batched` (the normal batched schedule) is neither and is reported by the `dll::Object` layer as a `ReclaimOutcome`, not here. The last two fields are gauges sampled from the retired list under the writer lock, which is why `stats()` is a diagnostics endpoint, not a hot-loop call. Advancement ownership is deliberately preemptive and unfair; measure the actual starvation rate before deciding whether a cancellable FIFO arbitration is warranted.

### Who Owns Validity

| The grace period protects _calls_: `dll::Function::call()` holds a read-side section for the whole call and revalidates the cached entry against the current image, so a reload can never make it call into a retired module. It does **not** protect a bare pointer that was copied out of the module, because nothing ties that pointer to a live image: | Way to reach module code                                 | Protection across the call                                                       | What keeps it valid across a reload |
| ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------- | -------------------------------------------------------------------------------- | ----------------------------------- |
| `dll::Function::call()`                                                                                                                                                                                                                                                                                                                                    | read-side section, entry revalidated per call            | the `dll::Function` handle (and `unload()` refuses while any handle is alive)    |
| `dll::Function::raw()`                                                                                                                                                                                                                                                                                                                                     | none                                                     | nothing: re-resolve after a reload                                               |
| `Object::find_symbol(name)`                                                                                                                                                                                                                                                                                                                                | none                                                     | nothing: re-resolve after a reload                                               |
| `Object::resolve_raw<Sig>(name)`                                                                                                                                                                                                                                                                                                                           | read-side section + bound image identity                 | the `RawFunction` handle (and `unload()` refuses while it is alive)              |
| `runtime::Closure` (closure)                                                                                                                                                                                                                                                                                                                               | none                                                     | nothing: keep the module loaded yourself                                         |
| `UniqueInterfaceProxy::call`                                                                                                                                                                                                                                                                                                                               | its own **lease** model (`ModuleControl`, `pin`/`unpin`) | the lease: "the binding stays valid exactly as long as the caller holds a lease" |

So if a call target has to survive a reload, hold a handle or a lease — not a pointer.

### Grace Period and Reclamation Latency

A grace period waits in `while (!readers_passed(old_epoch)) {}` until every reader has left its critical section. By default it is **unbounded**, so a reader that stays inside (a stuck call, a leaked `enter_read()` without `exit_read()`, a thread blocked on something it holds the section across) **blocks `unload()` and `reload()` for as long as it stays there**; `force_unload()` is the escape hatch and requires the caller to have already excluded readers. A `dll::Object` can bound that wait — see "Bounding a Reclaim Wait" below — which converts the block into a reported deferral without unloading anything early.

There is no automatic policy on top of that: no forced unload on timeout (a timeout is not proof that no reader is inside), and no frame/clock input from the host. The earlier `TimeoutConfig` / `TimeoutPolicy` / starvation-guard surface was removed in 0.x rather than kept as an interface that promised behaviour it did not have.

**Read-side contract.** A read-side section must be balanced on every path:

- `dll::Function::call()` holds the section in a `rcu::LockGuard`, so every return path releases it. A callee must still not let an exception cross the C ABI boundary: throwing through the callee is not supported.
- Manual `enter_read()` / `exit_read()` pairs carry the same obligation; use `rcu::LockGuard` where the section spans anything that can throw or return early.
- A thread that leaves releases its slot for reuse; it is not kept in the scan. A host that needs more concurrent readers raises `SKL_ABIX_RCU_MAX_READERS` in every DSO, and the runtime layout check rejects a mismatch instead of indexing the wrong table.

**State machine** (`SKL/ABIX/RCU/Config.h`, `rcu::State`):

```
control created            -> zombie   (is_loaded() == false, calls refused)
load() / reload() succeed  -> active   (image published, is_loaded() == true)
unload() / force_unload()  -> zombie   (image detached, later reclaimed)
```

`is_loaded()` is `state == active && image != nullptr`; `Function::valid()` and `Object::enter_read()` re-check both, so a handle from a previous image is refused rather than called.

### Bounding a Reclaim Wait (`dll::Object`)

| Method                       | Returns          | Description                                                                                                                                                                                                                                                 |
| ---------------------------- | ---------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `set_reclaim_timeout_ms(ms)` | `void`           | Bounds how long a load/reload/unload waits for a retired image's grace period. The value is a **duration**: every operation derives a fresh deadline from it, so a configured timeout is never reused as an absolute instant. `0` (default) means unbounded |
| `reclaim_timeout_ms()`       | `uint64_t`       | The configured duration                                                                                                                                                                                                                                     |
| `reclaim_outcome()`          | `ReclaimOutcome` | What happened to the image retired by the most recent operation                                                                                                                                                                                             |

`ReclaimOutcome` describes the _retired image_, never the operation itself — a reload that swapped the module in is still successful when the previous image is deferred:

| Value              | Meaning                                                                                                 |
| ------------------ | ------------------------------------------------------------------------------------------------------- |
| `not_attempted`    | The operation retired nothing (nothing was loaded yet)                                                  |
| `reclaimed`        | The retired image was released                                                                          |
| `deferred_batched` | No timeout is configured and the batched schedule had not advanced yet; a later operation releases it   |
| `deferred_timeout` | A timeout is configured and the grace period was not proven in time; the image stays retired and mapped |

Enabling a bound is an explicit trade, as described under "Bounding a Grace-Period Wait": the wait then asks for a real grace period on every operation instead of sharing the batched one, so the alternating-reload cost of ~4.97x applies to the Objects that opt in. A deferral is not a leak: once a grace period can be proven, the next operation reclaims every pending image — the same pull-based mechanism that already expresses "reclaim later".

### Logging (`SKL/ABIX/Util/Log.h`)

**Namespace:** `skl::abix::util`

Logging is an optional diagnostic side channel. Program-visible failures use error return values / `CallError`; logging never replaces error handling.

| Type / Function                                        | Description                                                                           |
| ------------------------------------------------------ | ------------------------------------------------------------------------------------- |
| `LogLevel`                                             | `Debug`, `Info`, `Warning`, `Error`, `Off` (fixed 8-bit enum)                         |
| `LogRecord`                                            | `{level, message, length, truncated}` for length-aware consumers                      |
| `log_record_sink_t`                                    | `void (*)(const LogRecord *)`; message is valid only during the call                  |
| `ThreadSafeLogState`                                   | `LogStateT<true>`; ABIX atomic configuration storage                                  |
| `SingleThreadedLogState`                               | `LogStateT<false>`; plain storage, host guarantees configuration safety               |
| `LogState`                                             | Always `ThreadSafeLogState`; use `SingleThreadedLogState` explicitly for a fixed sink |
| `default_log_state()`                                  | Convenience state; it is **per DSO/image**, not a process-global singleton            |
| `set_log_record_sink(sink)` / overload                 | Install/clear a length-aware sink                                                     |
| `set_log_level(level)` / overload                      | Set the runtime threshold                                                             |
| `get_log_record_sink()` / `get_log_level()`            | Read current callback / threshold                                                     |
| `log(level, fmt, ...)` / `log(state, level, fmt, ...)` | Format into a fixed 1 KiB buffer and dispatch synchronously                           |

Configuration storage uses the plain-storage primitives in `SKL/ABIX/Util/Atomic.h`, not `std::atomic`, so the state layout does not depend on the standard-library implementation across DLL/CRT boundaries. The convenience `LogState` is always thread-safe; a fixed-sink/single-threaded host chooses `SingleThreadedLogState` explicitly.

A sink is observer-only. It runs on the calling thread, without an ABIX lock; it must not throw, and it must copy `message` before returning if it enqueues it for asynchronous processing. Re-entrant logging calls are allowed but must be bounded. `length` excludes the NUL terminator; `truncated` reports whether the message exceeded the 1 KiB buffer. External backends such as Quill/fmtlog own their own queue/locking; ABIX does not add a second dispatch lock.

The convenience state is inline and therefore has one copy per DSO that compiles ABIX. Use an explicit `LogState` owned by the host/runtime when state must cross a DLL boundary; do not treat `set_log_record_sink()` as process-global.

**Macros:**

| Macro                            | When Active                                                       |
| -------------------------------- | ----------------------------------------------------------------- |
| `ABIX_LOG_DEBUG(fmt, ...)`       | Unless `ABIX_DISABLE_LOGGING` or `ABIX_DISABLE_LOG_LEVEL_DEBUG`   |
| `ABIX_LOG_INFO(fmt, ...)`        | Unless `ABIX_DISABLE_LOGGING` or `ABIX_DISABLE_LOG_LEVEL_INFO`    |
| `ABIX_LOG_WARNING(fmt, ...)`     | Unless `ABIX_DISABLE_LOGGING` or `ABIX_DISABLE_LOG_LEVEL_WARNING` |
| `ABIX_LOG_ERROR(fmt, ...)`       | Unless `ABIX_DISABLE_LOGGING` or `ABIX_DISABLE_LOG_LEVEL_ERROR`   |
| `ABIX_LOG_*_TO(state, fmt, ...)` | Same, but dispatch through an explicit `LogState`                 |

Runtime filtering happens before `vsnprintf`; compile-time level disabling removes the call entirely.

### Domain injection and MultiDomain

`abix_runtime_create()` returns an independent runtime with its own RCU domain and module-id counter; `abix_runtime_process()` remains the process-default runtime. `DomainProxy` is a handle over a runtime: `DomainProxy::process()` is the default, and `DomainProxy{runtime}` binds an explicit environment.

`dll::LoadOptions::runtime` binds an `Object` and every `Function` resolved from it to that runtime. The first MultiDomain version isolates lifecycle state (epochs, reader slots, module table and module ids) but deliberately shares the allocator, the metadata cache and diagnostics. A thread may enter up to eight runtimes; a ninth fails closed. `abix_runtime_destroy()` requires no active lease or reader in that runtime.

### Loader C ABI (0.7.0)

`SKL/ABIX/CABI/Loader.h` exposes the built-in OS loader without importing any C++ module. It is the stable boundary for C consumers and for the plugin graph:

```c
#include <SKL/ABIX/CABI/Loader.h>

abix_module *module = NULL;
if (abix_module_open("libplugin.so", NULL, &module) == ABIX_SUCCESS) {
    int (*add)(int, int) = (int (*)(int, int))abix_module_symbol(module, "add");
    if (add != NULL) add(2, 3);
    abix_module_close(module);
}
```

- `abix_module_open/symbol/close` mirror `loader::Module`; `abix_module` is an opaque handle and a symbol pointer is valid only until `close`.
- `abix_loader_backend` injects `bytes -> image` (open/map/run_initializers/unmap/metadata/symbol/image_digest/image_view). `image_view` supplies the mapped base and size to the built-in `ImageResolver` when the backend has neither `symbol` nor a registered resolver.
- `abix_symbol_resolver` injects `image -> symbol`; `abix_integrity_provider` injects `artifact digest -> signature verify`.
- `abix_loader_registry_*` maps `loader_id` to a backend/resolver/integrity. `loader_id == 0` is the built-in OS loader and is not registerable. A missing id fails with `ABIX_ERROR_LOADER_MISSING`; there is no `dlopen` fallback.
- Every injected record carries its own `abi_version`/`struct_size`; a mismatch fails with `ABIX_ERROR_LOADER_ABI_MISMATCH`.
- `ABIX_ERROR_METADATA_UNAVAILABLE`, `ABIX_ERROR_IMAGE_INVALID`, `ABIX_ERROR_RESOLVER_MISSING` and `ABIX_ERROR_INTEGRITY_FAILED` are the fail-closed diagnostics for the rest of the pipeline.

`libloader-capi.so` links `abix.loader` and `abix.utils-core`, not `libstate` or `libruntime-capi`. That is deliberate: a loader-only consumer does not inherit the process allocator, RCU domain or hash-index pool.

## 5. `SKL/ABIX/DLL/Function.h` — Typed Function Handles

**Namespace:** `skl::abix::dll`

### `dll::FunctionCC<C, Sig>`

The primary template for typed function handles. Template parameters:

- `C` — Calling convention tag (`cc::tag::Cdecl` or `cc::tag::Stdcall`)
- `Sig` — Function signature (e.g., `int(int, double)`)

| Method                          | Returns             | Description                                                                                                                                             |
| ------------------------------- | ------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `resolve(lib, name, ver)`       | `Status`            | Resolve a function by name and optional version                                                                                                         |
| `try_resolve(lib, name, ver)`   | `Status`            | Resolve explicitly                                                                                                                                      |
| `valid()`                       | `bool`              | Whether the handle is valid and the library is loaded                                                                                                   |
| `operator bool()`               | `bool`              | Same as `valid()`                                                                                                                                       |
| `index()`                       | `index_t`           | Entry index in the table                                                                                                                                |
| `handle_id()`                   | `uint64_t`          | Opaque handle ID (stable across reload)                                                                                                                 |
| `raw()`                         | `RawPointer<Fn>`    | Raw pointer plus the image it came from. `valid()` is false after a reload; take `.fn` only after checking `valid()`                                    |
| `bind()`                        | `BoundFunction<Fn>` | Validate name/hash/signature once and return a bound handle. The bound call skips `strcmp`; it still checks image identity and enters the RCU section   |
| `call(Args...)`                 | `StatusOr<R>`       | Checked call: returns the payload or a failure status. The `void` signature returns `Status`                                                            |
| `call(guard, Args...)`          | `StatusOr<R>`       | Guarded call: skips the internal enter/exit but keeps the per-call image/entry validation. `guard` must protect `DomainProxy::process()` on this thread |
| `try_call(out, Args...)`        | `Status`            | Explicit call: writes the payload to `out` only on success and returns the failure                                                                      |
| `try_call(guard, out, Args...)` | `Status`            | Guarded explicit call                                                                                                                                   |
| `try_call(Args...)`             | `Status`            | Void-returning explicit call                                                                                                                            |
| `try_call(guard, Args...)`      | `Status`            | Guarded void-returning explicit call                                                                                                                    |

**`call()` behavior:**

- Fast path: enters the read-side critical section (`rcu::Domain::enter()`), then confirms the cached snapshot in one relaxed load — the current image must be the one `_index` was validated against, and that entry must still carry the resolved name hash, signature and name. `strcmp` is still part of this checked path.
- Slow path (first call, after a reload, or on a stale snapshot): re-checks the state, revalidates the entry by index, name hash, signature and `strcmp`, and records the snapshot.
- Holds the critical section in a `rcu::LockGuard`, so every return path (including errors) releases it.
- If nothing is loaded → returns a `not_loaded` failure status.
- If the index is out of bounds for the current table → returns a `table_changed` failure status.
- If the entry's signature/name hash/name changed → returns a `table_changed` failure status.
- If the function pointer is null → returns an `invalid` failure status.

**Guarded batches:**

One read-side section can cover several calls:

```cpp
rcu::LockGuard guard(rcu::DomainProxy::process());
for (const auto &item : items) {
    const auto result = fn.call(guard, item);
    // ...
}
```

The guarded overload skips only the internal `enter()`/`exit()`; the image, entry, name-hash and signature validation still runs on every call. The guard must be constructed for `DomainProxy::process()` on the same thread and must stay alive for every call that uses it. Hold it for a bounded batch and do not block inside it: the writer's grace period cannot be proven until the guard exits, so a long or blocked guard delays every reclamation in the process.

Debug builds also reject a guard constructed by another thread; Release checks the domain only, so thread affinity is a documented precondition there rather than a runtime check. Four to eight calls per guard reach the plateau; more calls do not reduce the per-call cost further, because the remaining cost is the per-call validation rather than the bracket. A single guarded call is not faster than the ordinary `call()`. See the [guarded-call probe](../benchmark/benchmark.md#59-guarded-call-probe) for the measured curve.

**Bound calls:**

`Function::bind()` performs the full name/hash/signature validation once and returns a `BoundFunction<Sig>`. The bound call enters the RCU section and checks that the bound image is still current, but it does not compare the entry name again:

```cpp
auto add = dll::Function<int(int, int)>(lib, "add");
auto bound = add.bind();
if (bound) {
    auto result = bound.call(2, 3);   // no per-call strcmp
}

lib.reload("math_dll_v2.so");
if (!bound.valid()) {
    bound = add.bind();               // rebind after a reload
}
```

A bound handle is a snapshot: it fails with `table_changed` after a reload and `not_loaded` after an unload. It holds a strong reference to the runtime `Control`, so it can outlive the original `Function` handle. The measured gap is recorded in the benchmark docs: on the Linux x86-64 reference host (Intel i7-14700K, GCC 16.2.1, commit `a3bccfd`, 2026-12-04) checked `call()` is 5.10 ns, bound `bind().call()` is 3.97 ns, and raw `.fn` is 1.14 ns per call. See `docs/benchmark/benchmark.md` §5.11 for the collection methodology; do not quote the checked number as the cost of a bound or raw call.

### `dll::Function<Sig, C>`

Convenience alias for `dll::FunctionCC` with default calling convention `Cdecl`:

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
class dll::Function : public dll::FunctionCC<C, Sig> { ... };
```

**Usage Example:**

```cpp
dll::Object lib;
lib.load("math_dll.dll");

// Resolve with default Cdecl
auto add = dll::Function<int(int, int)>(lib, "add");

// Resolve with explicit version
auto log = dll::Function<void(const char*)>(lib, "log", SKL_ABIX_VERSION("1.0"));

// Resolve with stdcall calling convention
auto proc = dll::Function<void(int), SKL_ABIX_CCPICK(Stdcall)>(lib, "process");

// Call (checked; use try_call() for a recoverable error)
if (!add.valid()) return;
int result = *add.call(2, 3);
```

## 6. `SKL/ABIX/DLL/FnSig.h` — Compile-time Signature Hashing

**Namespace:** `skl::abix::dll`

### `FnSig<Sig, C>`

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
struct FnSig;
```

Compile-time function signature hash generator. The `value` member is a `sig_t` constant.

| Member  | Type              | Description                                  |
| ------- | ----------------- | -------------------------------------------- |
| `value` | `constexpr sig_t` | Unique FNV-1a hash of the function signature |

### `FnSigV<Sig, C>`

```cpp
template<typename Sig, cc::tag C = SKL_ABIX_CCPICK(Cdecl)>
inline constexpr auto FnSigV = FnSig<Sig, C>::value;
```

Convenience variable template for `FnSig::value`.

### `type_sig<T>()`

```cpp
template<typename T>
constexpr sig_t type_sig();
```

Returns the compile-time type signature hash for type `T`. Strips cv-qualifiers and resolves references.

**Usage Example:**

```cpp
constexpr sig_t add_sig = FnSig<int(int, int)>::value;
constexpr sig_t mul_sig = FnSigV<double(double, double)>;
constexpr sig_t int_sig = type_sig<int>();
```

## 7. `SKL/ABIX/Runtime/TypeSig.h` — Type Signature Hashing

**Namespace:** `skl::abix` (+ `skl::abix::runtime::detail`)

### `TypeSigImpl<T>`

Specialized for ABIX smart pointer types and `runtime::Closure`:

| Type                           | Hash Formula                                        |
| ------------------------------ | --------------------------------------------------- |
| `dll::UniquePtr<T>`            | `mix(cstr64("abix::dll::UniquePtr"), type_hash<T>)` |
| `dll::RefPtr<T>`               | `mix(cstr64("abix::dll::RefPtr"), type_hash<T>)`    |
| `dll::SharedPtr<T>`            | `mix(cstr64("abix::dll::SharedPtr"), type_hash<T>)` |
| `runtime::Closure<R(Args...)>` | Compound hash of return type and all argument types |
| All other types                | Delegates to `Utils::type_hash<T>()`                |

### `SKL_ABIX_TYPE_TAG(T, tag)`

```cpp
#define SKL_ABIX_TYPE_TAG(T, tag) STATIC_TYPE_TAG(T, tag)
```

Register a custom type tag for user type `T`, enabling stable cross-compiler type hashing.

## 8. `SKL/ABIX/Runtime/Search.h` — Table Search Functions

**Namespace:** `skl::abix::runtime`

> The hash-index build and lookup algorithms are compiled into `libruntime-capi` and exported through `CABI/Search.h` (`abix_hash_index_build`, `abix_lookup_find_index`, `abix_lookup_find_entry`). This header keeps the shared layout, `constexpr` helpers and inline wrappers. The index is bind/reload-time work; `dll::Function::call` does not cross this ABI. A C consumer can include `SearchABI.h` without any C++ header.

> `LookupResult` now lives in `SKL/ABIX/Contract/Result.h` (`skl::abix::contract::LookupResult`), so the contract layer can inspect a table without including this header. `runtime::LookupResult` is a compatibility alias.

### `runtime::LookupResult` Enum

| Value              | Description                         |
| ------------------ | ----------------------------------- |
| `ok`               | Entry found with matching signature |
| `not_found`        | No entry with the given name        |
| `sig_mismatch`     | Name found but signature differs    |
| `version_mismatch` | Name found but version differs      |
| `bad_table`        | Invalid or corrupted table          |

### `find_index()`

```cpp
inline runtime::LookupResult find_index(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

Automatically selects the optimal lookup strategy based on whether `idx` is valid:

- If `idx.valid()` → uses HashIndex lookup (`find_hash`)
- Otherwise → uses linear scan (`find_linear`)

### `find_linear()`

```cpp
inline runtime::LookupResult find_linear(const runtime::Table &t, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

Full table linear scan. Used for small tables (< 64 entries).

**Search logic:**

1. Validate table magic
2. Compute 32-bit name hash (FNV-1a)
3. Linear scan: match name hash → strcmp → version check → sig check
4. Return `ok`, `sig_mismatch`, `version_mismatch`, or `not_found`

### `find_hash()`

```cpp
inline runtime::LookupResult find_hash(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, runtime::sig_t sig, version_t ver, index_t &out) noexcept;
```

Open-addressing hash index lookup. Used for large tables (≥ 64 entries). O(1) average time.

### `lookup_linear()`

```cpp
inline const runtime::Entry *lookup_linear(const runtime::Table &t, const char *name, name_hash_t nh, runtime::sig_t sig) noexcept;
```

Direct linear lookup returning the entry pointer (or `nullptr`).

### `lookup_hash()`

```cpp
inline const runtime::Entry *lookup_hash(const runtime::Table &t, const runtime::HashIndex &idx, const char *name, name_hash_t nh, runtime::sig_t sig) noexcept;
```

Direct hash index lookup returning the entry pointer (or `nullptr`).

### `runtime::HashSlot`

```cpp
struct HashSlot {
    name_hash_t hash;
    index_t index;
};
```

A single slot in the hash index. Stores only the name hash and entry index — never copies `entry` data.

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

Runtime hash index for large tables. Built once at DLL load time.

| Member     | Type                 | Description                                           |
| ---------- | -------------------- | ----------------------------------------------------- |
| `slots`    | `runtime::HashSlot*` | Open-addressing slot array (power-of-two capacity)    |
| `capacity` | `uint32_t`           | Total number of slots (always `next_pow2(count * 2)`) |
| `mask`     | `uint32_t`           | `capacity - 1` for fast modulo                        |

| Method      | Description                                                                |
| ----------- | -------------------------------------------------------------------------- |
| `valid()`   | Whether the hash index has been built (slots != nullptr)                   |
| `build(t)`  | Build the hash index from a table. Inserts all entries with linear probing |
| `destroy()` | Free the slot array                                                        |

**Design notes:**

- **Load factor ~50%**: `capacity = next_pow2(count * 2)`
- **Open addressing**: Linear probing `pos = (pos + 1) & mask` on collision
- **Zero ABI impact**: `runtime::HashIndex` is runtime-only metadata; `table` and `entry` structs remain unchanged
- **Built at load time**: No runtime initialization races, no lazy initialization complexity

### Constants

| Constant                  | Value         | Description                                                                       |
| ------------------------- | ------------- | --------------------------------------------------------------------------------- |
| `SKL_ABIX_HASH_THRESHOLD` | `64`          | Tables with fewer entries use linear scan; tables with ≥ 64 entries use HashIndex |
| `SKL_ABIX_HASHSLOT_EMPTY` | `~index_t{0}` | Sentinel value for empty hash slots                                               |

## 9. `SKL/ABIX/Runtime/Closure.h` — Cross-Boundary Closure

**Namespace:** `skl::abix::runtime`

### `runtime::Closure<R(Args...)>`

An 8-byte (64-bit) closure type for passing callbacks across DLL boundaries. Similar to `std::function` but uses a stable ABI with manual memory management via `mem::alloc`/`mem::dealloc`.

**Design:**

- `sizeof(runtime::Closure<R(Args...)>)` == 8 bytes (always, on 64-bit platforms)
- Stores a heap-allocated `closure_base` pointer as a `uint64_t` handle
- Closure contains invoke/destroy/clone function pointers
- `SKL_ABIX_CLOSURE_MAGIC` validates the closure at call time

**Lifetime:** invoking a closure takes no read-side protection and holds no reference to any module. A closure that captures a module's raw function pointer is therefore only valid while that module stays loaded — pair it with a `dll::Function` handle or an Interface lease if it has to outlive a reload.

**API:**

| Method                     | Returns             | Description                                                |
| -------------------------- | ------------------- | ---------------------------------------------------------- |
| `runtime::Closure()`       | —                   | Default constructor, empty                                 |
| `runtime::Closure(F f)`    | —                   | Construct from a callable (lambda, function pointer, etc.) |
| `runtime::Closure(const&)` | —                   | Copy constructor (deep copy via clone handler)             |
| `runtime::Closure(&&)`     | —                   | Move constructor                                           |
| `operator=(rhs)`           | `runtime::Closure&` | Copy-and-swap assignment                                   |
| `operator()(Args...)`      | `R`                 | Invoke the stored callable                                 |
| `operator bool()`          | `bool`              | Whether the closure contains a callable                    |
| `empty()`                  | `bool`              | Whether the closure is empty                               |
| `handle()`                 | `uint64_t`          | Raw handle value                                           |
| `swap(other)`              | `void`              | Swap two closures                                          |

**Usage Example:**

```cpp
int captured = 100;
runtime::Closure<void(int)> cb = [captured](int x) {
    printf("captured=%d, x=%d, sum=%d\n", captured, x, captured + x);
};

// Pass to DLL
auto reg = dll::Function<void(runtime::Closure<void(int)>)>(lib, "register_callback");
reg.call(std::move(cb));
```

## 10. Smart Pointers (`SKL/ABIX/DLL/DLLPtr.h`)

**Namespace:** `skl::abix::dll`

### `dll::UniqueHandle<T>`

```cpp
template<typename T>
struct dll::UniqueHandle {
    T *ptr;
    void (*destroy)(T *);
};
```

Raw handle pair (pointer + deleter). Used as the return type of `release()` on smart pointers.

### `dll::UniquePtr<T>`

Exclusive-ownership smart pointer. Calls the DLL-side deleter on destruction.

| Method                 | Returns                 | Description                                 |
| ---------------------- | ----------------------- | ------------------------------------------- |
| `dll::UniquePtr(p, d)` | —                       | Construct with pointer and deleter function |
| `reset(p, d)`          | `void`                  | Release current and take new ownership      |
| `release()`            | `dll::UniqueHandle<T>*` | Release ownership without destroying        |
| `get()`                | `T*`                    | Raw pointer                                 |
| `operator->()`         | `T*`                    | Pointer access                              |
| `operator*()`          | `T&`                    | Dereference                                 |
| `operator bool()`      | `bool`                  | Whether non-null                            |

### `dll::FnDeleter<T>`

```cpp
template<typename T>
struct dll::FnDeleter {
    void (*d)(T *) = nullptr;
    void operator()(T *p) const noexcept;
};
```

Custom deleter for use with `std::unique_ptr<T, dll::FnDeleter<T>>`, wrapping a DLL destroy function.

### `dll::RefPtr<T>`

Non-atomic reference-counted shared pointer. Single-thread safe.

| Method              | Returns          | Description                             |
| ------------------- | ---------------- | --------------------------------------- |
| `dll::RefPtr(p, d)` | —                | Construct with pointer and deleter      |
| `get()`             | `T*`             | Raw pointer                             |
| `operator->()`      | `T*`             | Pointer access                          |
| `operator*()`       | `T&`             | Dereference                             |
| `use_count()`       | `uint32_t`       | Current reference count                 |
| `view_count()`      | `uint32_t`       | Current view count                      |
| `try_unique()`      | `bool`           | Whether `use_count() == 1`              |
| `from_unique(uhd)`  | `dll::RefPtr<D>` | Static factory from `dll::UniqueHandle` |

### `dll::SharedPtr<T>`

Atomic reference-counted shared pointer. Thread-safe.

| Method                 | Returns             | Description                             |
| ---------------------- | ------------------- | --------------------------------------- |
| `dll::SharedPtr(p, d)` | —                   | Construct with pointer and deleter      |
| `get()`                | `T*`                | Raw pointer                             |
| `use_count()`          | `uint32_t`          | Current strong reference count          |
| `try_unique()`         | `bool`              | Whether `use_count() == 1`              |
| `from_unique(uhd)`     | `dll::SharedPtr<D>` | Static factory from `dll::UniqueHandle` |

## 11. `SKL/ABIX/Bridge/Refl.h` — Dynamic mics Integration

**Namespace:** `skl::abix::bridge`

### Type Aliases

| Alias                  | Full Type              | Description                       |
| ---------------------- | ---------------------- | --------------------------------- |
| `DynamicAny`           | `DRefl::Any`           | Type-erased value container       |
| `DynamicRegistry`      | `DRefl::Registry`      | Global type registry singleton    |
| `DynamicTypeInfo`      | `DRefl::TypeInfo`      | Runtime type descriptor           |
| `DynamicFieldAccessor` | `DRefl::FieldAccessor` | Field accessor with getter/setter |
| `DynamicFieldInfo`     | `DRefl::FieldInfo`     | Field metadata                    |

### `make_pod_type_info<T>()`

```cpp
template<typename T>
inline DynamicTypeInfo make_pod_type_info(const char *name);
```

Creates a `TypeInfo` descriptor for a trivial/POD type `T`. Requires `std::is_trivial_v<T>`.

### `make_offset_field<T, MemberT, Offset>()`

```cpp
template<typename T, typename MemberT, size_t Offset>
inline DynamicFieldAccessor make_offset_field(const char *name);
```

Creates a `FieldAccessor` for a field at a known byte offset within a POD type. The getter returns `static_cast<char*>(obj) + Offset`, and the setter writes through `reinterpret_cast<MemberT*>`.

### `dll_func_call_any()`

```cpp
template<typename R, typename... Args>
inline DynamicAny dll_func_call_any(dll::Function<R(Args...)> &fn, Args... args);
```

Wraps a `dll::Function` call and returns the result as a `DynamicAny`. For `void` return types, returns an empty `DynamicAny`.

### `any_cast_val<T>()`

```cpp
template<typename T>
inline T any_cast_val(const DynamicAny &a);
```

Casts a `DynamicAny` to `T` by value. Returns `T{}` if the cast fails.

### `register_dll_table()`

```cpp
inline void register_dll_table(const runtime::Table *t, const char *dll_name);
```

Registers all entries from an ABIX export table into the dynamic mics registry.

### Compile-time mics Helpers (`bridge` namespace)

| Symbol                                | Description                                                                     |
| ------------------------------------- | ------------------------------------------------------------------------------- |
| `FnEntryTag<SigValue, NameHashValue>` | Tag type pairing a signature hash and name hash                                 |
| `HasUniqueSigs<TypeList>`             | Compile-time check: all `FnEntryTag` entries in the list have unique signatures |
| `FindBySig<TypeList, TargetSig>`      | Compile-time search: find the index of a `FnEntryTag` with matching `sig`       |

## 12. `SKL/ABIX/Error/` — Error Identity

**Namespace:** `skl::abix`

The `Error/` headers define the fixed-layout identity used when a failure is stored, compared or transported across a DSO or language boundary. Public API returns `Status` / `StatusOr<T>`; the subsystem enums (`dll::CallError`, `poly::InterfaceStatus`, `poly::ModuleStatus`, `poly::ManifestStatus`) live in `Error/Diagnostics.h` as detail vocabulary. `ErrorCode` is a boundary value, not a runtime dispatcher.

### `ErrorCode`

```cpp
struct ErrorCode final {
    std::uint64_t domain;
    std::int32_t value;
    std::uint32_t reserved;   // v1: must be 0
};
```

| Property         | Value                                        |
| ---------------- | -------------------------------------------- |
| Size / alignment | 16 / 8                                       |
| Field offsets    | `domain` 0, `value` 8, `reserved` 12         |
| Category         | standard-layout, trivial, trivially copyable |

The record owns no text, pointer, allocator or module handle, so a saved value stays valid after the producing module unloads. `value` is the error number; `domain` identifies the subsystem that assigned it.

### Success and canonical form

| Function             | Description                                                                        |
| -------------------- | ---------------------------------------------------------------------------------- |
| `success()`          | Returns the canonical success `{0, 0, 0}`                                          |
| `is_success(code)`   | `code.value == 0`                                                                  |
| `is_canonical(code)` | `reserved == 0` and either an all-zero success or a failure with a non-zero domain |

A zero value with a non-zero domain is still a success, but it is not canonical. Normalize non-canonical values before crossing a serialization or ABI boundary.

### `Status` / `StatusOr<T>`

`Error/Status.h` and `Error/StatusOr.h` are the in-process C++ facade over `ErrorCode`:

```cpp
struct Status { ErrorCode code; bool ok() const; ErrorCode error() const; };
template<class T> struct Result { ErrorCode code; T value; bool ok() const; };
```

`Status` adds no state to `ErrorCode`; `StatusOr<T>` carries a payload plus the same fixed-layout identity. The subsystem enums stay the precise vocabulary at their own boundary and are converted with `to_error_code()` when a failure crosses that boundary. A checked API (such as `Function::try_call`) returns the status explicitly; there is no TLS fallback.

### Domains

```cpp
inline constexpr std::uint16_t abix_module_id = 0x002;

inline constexpr DomainId call_domain      = make_skl_domain(abix_module_id, 1);
inline constexpr DomainId interface_domain = make_skl_domain(abix_module_id, 2);
inline constexpr DomainId module_domain    = make_skl_domain(abix_module_id, 3);
inline constexpr DomainId manifest_domain  = make_skl_domain(abix_module_id, 4);
inline constexpr DomainId lifecycle_domain = make_skl_domain(abix_module_id, 5);
inline constexpr DomainId loader_domain    = make_skl_domain(abix_module_id, 6);
```

| Constant           | Value                | Used by                                  |
| ------------------ | -------------------- | ---------------------------------------- |
| `call_domain`      | `0x1002000000000001` | `dll::CallError`                         |
| `interface_domain` | `0x1002000000000002` | `poly::InterfaceStatus`                  |
| `module_domain`    | `0x1002000000000003` | `poly::ModuleStatus`                     |
| `manifest_domain`  | `0x1002000000000004` | `poly::ManifestStatus`                   |
| `lifecycle_domain` | `0x1002000000000005` | Reserved for lifecycle-specific failures |
| `loader_domain`    | `0x1002000000000006` | C `abix_status` loader diagnostics       |

Domain ids use the EPCD-compatible owner/module/local layout (`owner` bits 63..60, `module` bits 59..48, `local` bits 47..0). ABIX uses the SKL owner and module `0x002`. Released ids are permanent.

### `to_error_code()`

```cpp
[[nodiscard]] constexpr ErrorCode to_error_code(dll::CallError error) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::InterfaceStatus status) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::ModuleStatus status) noexcept;
[[nodiscard]] constexpr ErrorCode to_error_code(poly::ManifestStatus status) noexcept;
```

A subsystem success maps to canonical `success()`. A known or unknown failure keeps its numeric value and receives the subsystem domain. The conversion is `constexpr`, allocation-free and does not consult a registry or require a loaded module.

```cpp
#include "SKL/ABIX/ABIX.h"

skl::abix::ErrorCode code = skl::abix::to_error_code(skl::abix::dll::CallError::not_found);
// code.domain == skl::abix::call_domain
// code.value  == 2
// skl::abix::is_success(code) == false
```

Unknown values are preserved rather than folded into a sentinel:

```cpp
auto unknown = static_cast<skl::abix::poly::InterfaceStatus>(0xFFFFFFFFu);
skl::abix::ErrorCode code = skl::abix::to_error_code(unknown);
// code.value == -1; the low 32 bits round-trip
```

## 13. Complete Usage Example

```cpp
#include "SKL/ABIX/ABIX.h"

using namespace skl::abix;

// ============================================================
// DLL Side: math_dll.cpp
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
// Host Side
// ============================================================
void host_example() {
    // --- Load the DLL ---
    dll::Object lib;
    const Status loaded = lib.load("math_dll.dll");
    if (!loaded) {
        printf("Failed to load: error=%d\n", (int)loaded.error().value);
        return;
    }

    // --- Resolve typed function handles ---
    auto add = dll::Function<int(int, int)>(lib, "add");
    auto mul = dll::Function<double(double, double)>(lib, "multiply");
    auto ver = dll::Function<const char *()>(lib, "get_version");

    // --- Call with type safety ---
    if (add.valid()) {
        int result = *add.call(10, 20);     // 30
        printf("add(10, 20) = %d\n", result);
    }

    if (mul.valid()) {
        double result = *mul.call(2.5, 4.0);    // 10.0
        printf("multiply(2.5, 4.0) = %.1f\n", result);
    }

    if (ver.valid()) {
        printf("DLL version: %s\n", *ver.call());
    }

    // --- Signature mismatch detection ---
    auto bad = dll::Function<void(double)>(lib, "add");  // Wrong signature!
    if (!bad.valid()) {
        printf("Signature mismatch detected (error=%d)\n", (int)bad.try_resolve(lib, "add"));
    }

    // --- Versioned functions ---
    // In version_dll.cpp:
    //   SKL_ABIX_ENTRY_FULL("log", log_v1, Cdecl, SKL_ABIX_VERSION("1.0"), 0),
    //   SKL_ABIX_ENTRY_FULL("log", log_v2, Cdecl, SKL_ABIX_VERSION("2.0"), 0),
    dll::Object vlib;
    vlib.load("version_dll.dll");
    auto log_v1 = dll::Function<void(const char *)>(vlib, "log", SKL_ABIX_VERSION("1.0"));
    auto log_v2 = dll::Function<void(const char *, int)>(vlib, "log", SKL_ABIX_VERSION("2.0"));
    log_v1.call("hello from v1 client");
    log_v2.call("hello from v2 client", 7);

    // --- Resource management with smart pointers ---
    dll::Object rlib;
    rlib.load("resource_dll.dll");
    auto create = dll::Function<Resource *(int)>(rlib, "create_resource");
    auto destroy = dll::Function<void(Resource *)>(rlib, "destroy_resource");

    {
        dll::UniquePtr<Resource> res(*create.call(42), destroy.raw().fn);
        // Resource automatically destroyed when res goes out of scope
    }

    // --- Cross-boundary callback ---
    dll::Object clib;
    clib.load("callback_dll.dll");
    auto reg = dll::Function<void(runtime::Closure<void(int)>)>(clib, "register_callback");

    int captured = 100;
    runtime::Closure<void(int)> cb = [captured](int x) {
        printf("Callback: captured=%d, x=%d\n", captured, x);
    };
    reg.call(std::move(cb));

    // --- Hot-reload ---
    lib.reload("math_dll_v2.dll");  // Handle IDs remain stable
}
```
