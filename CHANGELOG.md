## v0.7.1 — Packaging patch: version dependencies for archive members (2026-12-16)

### Changed

- Published package manifests now declare cross-package ABIX dependencies by version (`0.7.1`) instead of archive-relative `path` dependencies. Each Form A package is extracted under its own mcpp store directory, so archive-relative sibling paths used to point at different copies and triggered `dependency/source-override` warnings (and mixed path/version requests) in consumers that also requested ABIX packages by version.
- The header-only `skl.abix.cabi` and `skl.abix.macros` members remain path dependencies of `skl.abix.error`, the single public package that owns their headers.
- Local development manifests keep path dependencies to sibling members; the workspace root no longer declares an unused `[build]` table or a path override for `skl.abix.error`.
- No public API or ABI changes. The `.abix` format, runtime/table/manifest layouts, soname and `SKL_ABIX_PROJECT_VERSION` remain on the 0.7.0 line.

## v0.7.0 — Third-party loader backend, custom images and plugin graph (2026-12-16)

> 0.7.0 is additive on 0.6.0. The compiled slow paths / packed internal ABIs previously listed here were moved to 0.6.0; see `memory/break-v0.6.0.md`.

### Added

- C ABI loader: `abix_module_open` / `abix_module_symbol` / `abix_module_close`, the `abix.loader-capi` package and the `ABIX_ERROR_LOADER_*` diagnostics. A C11 consumer can load, resolve and close a module without C++ templates or the runtime state library.
- Third-party `abix_loader_backend` (`open` / `map` / `run_initializers` / `unmap` / `metadata` / `image_digest` / optional `symbol`), `abix_symbol_resolver` and `abix_integrity_provider`; every record is versioned by `abi_version` / `struct_size` and fails closed on mismatch.
- Loader registry (`abix_loader_registry_*`) mapping a stable `loader_id` to backend, resolver and integrity provider, plus the built-in `DlResolver` and `abix_loader_resolver_dl`.
- `LoadOptions` loader wiring: the 0.6.0-reserved `loader_id` / `resolver` / `integrity` fields are active; `dll::Object` selects the registered backend/resolver/integrity and inherits the snapshot on reload. An explicit custom `loader_id` never falls back to `dlopen`.
- Custom and encrypted images: the built-in `ImageResolver` reads ELF dynsym, PE export and Mach-O symbol tables from a backend-provided `image_view`; `run_initializers` runs before publish and rolls back on failure; `unmap` runs only after the RCU grace period; `dll::Object::metadata()` / `metadata_region()` expose plaintext, encrypted and sidecar metadata with lazy ranges and fail closed with `METADATA_UNAVAILABLE`.
- Detached signature verification: `LoadOptions::signature` carries the envelope; `dll::Object::load` calls `artifact_digest` and `verify` before the backend or OS loader sees the path, and a failed digest or signature returns `INTEGRITY_FAILED` without entering `open`.
- AMC lockstep for the optional `loader_id` / `metadata_transport` / `image_layout` artifact fields, and `PLUGIN_POLICY` / `.abix.meta` `[plugin]` parsing with loader-name mapping (`abix_loader_id_from_name`). Unknown required sections/encodings fail closed.
- `abix_status` loader-specific error values (append-only), sharing `LOADER_DOMAIN` identity with the C++ `CallError` loader diagnostics.
- Plugin graph: `PluginManifest` / `abix_plugin_query`, dependency resolution (selection, ordering, cycle/missing/duplicate rejection), static registry, transactional reload over `GraphSnapshot` snapshots and graph diff / incremental node reuse. The former 0.7.x and 0.8 scopes are merged into this 0.7.0 release.
- The repository now builds as a C++23 module workspace with `mcpp`, with Linux, macOS and Windows in the manual CI matrix. macOS support was verified on real Apple Silicon hardware (arm64 + macOS).
- Windows support: inline exported module constants and anchors, MSVC atomic pointer casts, `LoadLibraryExW` with `LOAD_WITH_ALTERED_SEARCH_PATH`, and test DLL discovery including statically linked feature DLLs.

### Changed

- `LoadOptions` still uses the extensible 0.6.0 layout, but the reserved loader fields are now interpreted; `load_options()` returns the canonical snapshot used by `reload()`.
- MICS is consumed as the `skl.mics` 0.1.2 package from the mcpp index instead of a git submodule; local MICS development requires an explicit path override in `[workspace.dependencies]`.
- The package version is `0.7.0` across the workspace, and the `abix.plugin` package ships with this release. `SKL_ABIX_PROJECT_VERSION` is `700000`.
- Documentation now records the loader threat model, the `hash != encryption != signature` boundary, the plugin graph lifecycle and the macOS/Windows support state.

### Fixed

- macOS build and test failures under mcpp: platform guards in discovery/test support, linker flags for plugin fixtures, and RCU TLS linkage in `abix.rcu`.
- Windows build, DLL export and test failures: module declarations, exported symbols/anchors for inline-only module libraries, `ws2_32`/runtime C ABI fixture links, and DLL staging on the test `PATH`.
- Loader error identities are shared between `CallError` and `abix_status` through `LOADER_DOMAIN` instead of diverging per layer.

### Compatibility

- 0.7.0 adds C ABI surface; it does not change the 0.6.0 runtime/table/manifest layout, soname, or the `Function::call` / `LockGuard` fast paths.
- `.abix` container remains `0.4.0` / `400000`. The new `loader_id` / `metadata_transport` / `image_layout` fields and `PLUGIN_POLICY` section are optional, so older readers skip them.
- The package version compatibility rule remains `SameMinorVersion`: a 0.7.0 package accepts `0.7.x` requests and rejects `0.6.x` / other minor lines; rebuild consumers against the 0.7.0 workspace.
- The release tree is the `mcpp` C++23 module workspace; the earlier CMake build remains available at the `v0.6.0` tag / 0.6 line.

## v0.6.0 — Super refactor: packed internal ABIs, compiled slow paths, C ABI reset (2026-12-06)

### Breaking

- Internal ABI versions are now packed `MAJOR.MINOR.PATCH` values from `SKL_ABIX_VERSION_NUMBER`, with a matching `*_VERSION_STRING`. `ABIX_RUNTIME_ABI_VERSION` moves from the bare `2` to `0.3.0`; `ABIX_DOMAIN_API_VERSION` to `0.2.0`; allocator, owner, lease, manifest, C API, WASM profile/contract, bootstrap format and table format to `0.1.0`; owner+lease stays on the `0.2.0` line. Consumers comparing against the old bare numbers must be rebuilt.
- The runtime soname now uses the breaking axis (`ABIX_RUNTIME_ABI_VERSION_MINOR`), so 0.6.0 installs `libabix-runtime-rcu.so.3`, `libabix-runtime-pool.so.3`, `libabix-runtime-search.so.3`, `libabix-binary.so.3` and `libabix-interface-abi.so.3`. The binary ABI version macro still records the parser contract separately. A 0.5 consumer fails closed at load time instead of reading a new layout.
- Installed support libraries carry an `$ORIGIN` (Linux) / `@loader_path` (macOS) rpath, so a consumer linked with `--as-needed` still resolves transitive dependencies such as `libabix-runtime-pool`.
- `abix_domain_api` grows from two entries to the full writer-side slow path: `retire` / `retire_eager` / `retire_token`, `synchronize` / `synchronize_eager` / `synchronize_until`, `try_collect`, `stats` and `reset_stats`. `enter` / `exit` remain the only hot-path entries. A consumer that cached the v0.1 table must re-check `abi_version` and `struct_size`.
- The installed lease/owner metadata uses the packed ABI values: `cmake/lease_api.json` records `abi_version` `100000`, and `cmake/owner_handle.json` records the owner (`100000`) and owner+lease (`200000`) versions. `abix-metadata-lockstep` compiles those JSON values against `CABI/OwnerLease.h` so the metadata cannot drift from the header.
- `rcu::Domain::retire*`, `synchronize*`, `try_collect` and reader-batch publication now execute in `libabix-runtime-rcu`; their inline wrappers call the domain table. The process-wide retired batch is therefore shared by every DSO. `rcu::Domain::stats()` stays inline because `SKL_ABIX_RCU_ENABLE_STATS` is a consumer build-time policy; the support library always records the counters so a stats-enabled consumer sees real data.
- `SKL_ABIX_TABLE_FORMAT_VERSION` and `ABIX_MANIFEST_VERSION` changed value from `1` to `0.1.0` packed (`100000`). Providers, manifests and generated tables must use the macros, not a literal `1`. The `.abix` container stays `SKL_ABIX_FORMAT_VERSION` `0.4.0` (`400000`).
- WASM contract ids are recomputed from the packed profile/contract versions; the `test/wasm/vectors/*.json` goldens were regenerated.
- `binary::OperatingSystem::linux` is renamed `gnu_linux` because the GNU preprocessor defines the `linux` macro in extension modes.
- The C ABI headers move under `include/SKL/ABIX/CABI/` (`CAPI.h`, `Runtime.h`, `Allocator.h`, `Module.h`, `OwnerLease.h`, `Binary.h`, `Search.h`, `WASM.h`, `STD/*`, `WASM/*`). The old `*ABI.h` paths are removed; `SKL/ABIX/CAPI.h` remains a forwarding umbrella. The C++ owner/lease mapping moves to `Interface/OwnerLease.h`. `abix_str8/16/32` are now the canonical C structs from `CABI/STD/String.h`; `abix_std::abix_str<T>` is a separate layout template with the same layout.
- `dll::LoadOptions` is an extensible record instead of a four-byte packed word: `abi_version` / `struct_size` lead it, the 0.7.0 `loader_id` / `resolver` / `integrity` fields are reserved now, and `Object` stores the canonical snapshot on `Control` so `reload()` inherits it. An unknown `abi_version`, a smaller `struct_size` or an invalid mode fails closed with `CallError::invalid`; `load_options()` returns the snapshot.
- All published `_v1` C ABI names are removed without aliases. Fixed discovery symbols become `abix_module_query` / `abix_plugin_query` / `abix_cross_probe`; old names fail at compile/link time or return a fail-closed runtime lookup error. No `_v2` symbols are introduced.
- A provider that still exports only `abix_module_query_v1` fails discovery: the removed identifier is poisoned at compile time, the new entry is the only lookup, and `DiscoveryResult::legacy_symbol` plus a log line explain the rebuild instead of silently reporting a missing manifest.
- The WASM profile and contract stay `0.1.0` (`ABIX_WASM_PROFILE_VERSION` / `ABIX_WASM_CONTRACT_VERSION`) and the sidecar stays `abix.wasmcontract/1`. The sidecar carries a sorted `features` list (`copy-in-out`, `shared-memory`, `async-events`, `nested-records`, `wasm64`) and `wasm_contract_id` now covers the feature mask and `guest_pointer_bits`. A host must support every guest feature; feature negotiation is fail-closed.

### Added

- `libabix-runtime-search` and `CABI/Search.h`: the hash-index build and lookup algorithms are compiled, with a versioned C ABI (`abix_hash_index_build`, `abix_lookup_find_index`, `abix_lookup_find_entry`). `Runtime/Search.h` keeps the shared layout and inline wrappers; the index is a bind/reload-time structure, not a per-call path.
- `libabix-binary` and `CABI/Binary.h`: ELF / Mach-O / PE parsing now lives in the library and can be consumed through plain C records (`abix_binary_parse`, `abix_binary_info`, `abix_binary_read_region`). `BinaryImage.h` keeps the MICS-backed C++ model and copies the C records once at parse time; `abix-binary` links no runtime.
- The C ABI allowlist now covers all five support libraries (`abix-c-api-symbols`), and the cross-compiler matrix continues to exercise GCC / Clang / libc++ mixed host, runtime and provider builds.
- `include/SKL/ABIX/CABI/` is the C11-only C ABI root: `CAPI.h`, `Runtime.h`, `Allocator.h`, `Module.h`, `OwnerLease.h`, `Binary.h`, `Search.h`, `WASM.h`, the `STD/` C records and the `WASM/` headers. `ABIX::capi`, `ABIX::capi_binary`, `ABIX::capi_search` and `ABIX::capi_wasm` expose them as separate CMake targets; `ABIX::c` aggregates the four. `test/c_api/check_c11.py` compiles every CABI header as C11 on GCC and Clang.
- `include/SKL/ABIX/CABI/Interface.h` groups the Interface contract records (`abix_interface_id`, `abix_interface_method`, the manifest entry and the owner/lease pair) at `ABIX_INTERFACE_CONTRACT_VERSION` 0.1.0. The C++ forwarding layer resolves an adapter once and calls the native pointer directly; it is not part of the C ABI.
- `include/SKL/ABIX/CABI/InterfaceLifecycle.h` and `libabix-interface-abi` (`ABIX::capi_interface`) expose the Interface lifecycle to C: catalog create/register/find/unregister, module control/lease and `abix_module_discover` over an existing module handle. The catalog is fixed at 64 modules / 512 interfaces. The polymorphic forwarding layer stays header-only C++.
- The Interface contract records and the catalog/lease/discovery lifecycle are C ABI (`CABI/Interface.h`, `CABI/InterfaceLifecycle.h`); the polymorphic forwarding layer (`InterfaceRef` / `Proxy` / `Declaration`) stays header-only and is frozen by `abix-interface-inline-only`. `Function::call` / `LockGuard` stay inline.
- `abix_domain_api` exposes `abix_rcu_stats`, so a C consumer can read the advancement diagnostics without the C++ class.
- `ABIX::loader`: a header-only OS module layer (`SKL/ABIX/Loader/Module.h`) with `loader::Module::open` / `symbol` / `close`, movable ownership, a diagnostic path copy and `loader::Options { lazy, global, nodelete }`. It links only the platform loader and does not include RCU, the ABIX table, MICS or `libabix-runtime`.
- `loader::AllocatorOps` plus a default malloc/free pair; a host can inject its own allocation policy without installing the process-wide ABIX allocator.
- `ABIX::contract`: `contract::View`, `AbixTableView`, `NullContract` and `Contract/Result.h`. `View` borrows an exported table and performs the same linear name/hash/signature/version lookup as `runtime::find_linear`, but does not include `Runtime/Search.h`, `Util/Mem.h` or the runtime support library. `runtime::LookupResult` remains an alias of `contract::LookupResult`.
- `ABIX::dll` composes loader + contract + runtime for `dll::Object` / `dll::Function`; `ABIX::loader`, `ABIX::contract`, `ABIX::lifetime` and `ABIX::dll` are installed as separate CMake components (`find_package(ABIX COMPONENTS loader contract lifetime)`).
- `ABIX::lifetime` provides four explicit publish/acquire/reclaim policies: `RcuSlot` (full grace period, `Lifetime/Rcu.h`), `RwLockSlot` (shared/exclusive lock, `Lifetime/RwLock.h`), `RefCountSlot` (reload returns `busy` while a call is active, `Lifetime/RefCount.h`) and `UnsafeSlot` (caller-managed, `Lifetime/None.h`). `ABIX::lifetime_rcu` adds the RCU domain for `RcuSlot`; the other three headers link only `ABIX::lifetime`.
- `dll::Object` now loads through `loader::Module` and resolves raw symbols through the same OS layer; `dll::Function` resolves through `contract::View` when no hash index is present and keeps the indexed path for large tables. The `.abix` container format is unchanged; `dll::Object` layout changes are covered by the P1 C ABI work.
- Independent link tests (`abix-loader-link-only`, `abix-contract-link-only`, `abix-lifetime-link-only`) and an `ldd`/`otool` check proving none of those consumers pulls in `libabix-runtime`.
- The package test now builds a loader-only, a contract-only, a lifetime-only and a wasm-only consumer from the installed package.
- `ABIX::wasm`: C11/C++17 headers for the WASM profile v1 (`CABI/WASM/ABI.h`, `CABI/WASM/Codec.h`, `CABI/WASM/Contract.h`). They define the canonical value shapes, `abix_wasm_check_contract`, allocation-free encode/decode for scalars, strings, spans, POD, handles, errors, interfaces and events, and the canonical `abix_wasm_contract_id`. The target links no runtime and no MICS.
- `CABI/WASM/ABI.h` and `Codec.h` add `abix_wasm_shared_span`, `abix_wasm_event_ex`, `abix_wasm_record_desc`, the async token/completion records and their canonical writers/readers; `test/wasm/vectors/contract_id_features.json` pins the feature-mask ids and `records_extra.json` pins the record bytes. The `abix.wasmcontract/1` sidecar gains `features`, `shared_spans` and `tasks`, and the `ABIX::wasm` layer still has no runtime/MICS dependency.
- `abix.wasmcontract/1`: canonical big-endian contract body, `ABIX_WASM_CONTRACT_DOMAIN`, the JSON Schema in `docs/abix/abix.wasmcontract.schema.json`, and vector files for contract ids and classification. `abix-wasm-codec`, `abix-wasm-vectors` and the no-runtime link check are wired into `ctest`.
- `abix_wasm_classify` (full `.abix` classifier) remains an optional P2 item; AMC can keep its local classifier until the shared implementation lands.
- MICS 0.6.0 baseline: rich `FieldInfo` / `FnInfo` / `BaseInfo` descriptors, `SKL_RFD_AUTO` under `MICS_STD_REFLECTION=ON`, macro-vs-std conformance coverage, and ABIX-owned `SKL/ABIX/Util/AbiHash.h`. MICS no longer defines `cc::tag`.

### Changed

- `Runtime/Search.h`, `BinaryImage.h` and the ELF/Mach-O/PE headers no longer carry the parser/hash-index implementations; only the shared types, probes, `constexpr` helpers and hot-path wrappers remain.
- `test/c_api/check_symbols.py` takes `--search` and `--binary` and keeps one allowlist per library.
- The package test now requests `ABIX 0.6.0`; `SameMinorVersion` rejects the 0.5 line and future 0.7 requests.

### Fixed

- A bounded `rcu::Domain::synchronize_until` yields while waiting for the grace period, so a writer does not monopolize the CPU on a single-core or oversubscribed host.
- `contract::View` now continues scanning when an entry has the same name but another version, and reports `version_mismatch` only when no compatible version exists. The `version_dll` fixture's v1.0/v2.0 `log` entries coexist again; the previous early return made the v2 lookup fail.

### Breaking (dependency)

- MICS `FieldInfo` / `FnInfo` / `BaseInfo` layouts changed. All ABIX consumers, plugins and AMC-generated hosts must be rebuilt against the same MICS revision; old descriptors cannot be mixed with new ones.
- `cc::tag` and the ABIX hash helpers moved from MICS to `SKL/ABIX/Util/AbiHash.h`. External code that used `skl::mics::cc::tag` must use `skl::abix::cc::tag`. Hash values are unchanged and covered by the existing golden tests.
- `register_dll_table` is an explicit deprecated no-op instead of a silent success.

### Compatibility

- `.abix` container format remains `400000`.
- The WASM profile and contract stay `0.1.0`; its id includes the feature mask and `guest_pointer_bits`. `.abix` stays `400000`; the native C ABI, ABIX-STD string layouts and the owner/lease layouts are untouched.
- `dll::Function::call` and `rcu::LockGuard` do not cross the new C ABI; the new entries are bind/reload/unload-time operations.
- `ABIX::loader`, `ABIX::contract`, `ABIX::lifetime` and `ABIX::wasm` still do not link `libabix-runtime`.

## v0.5.0 — Loader API cleanup and raw mode (2026-12-05)

### Breaking

- `dll::Object::load` / `reload` / `unload` now return `Status` directly; the `bool` + `Status&` overloads are removed. `if (lib.load(path))` keeps working through `Status::operator bool`, while `bool ok = lib.load(...)` must become `Status ok = ...` or an `if`.
- `dll::Object::load` takes `LoadOptions { mode, lazy, global, nodelete }`. The defaults are the historical contract-only, `NOW | LOCAL` load.
- The old `dll::RawFunction<FnPtr>` pointer view is renamed `dll::RawPointer<FnPtr>`; `Function::raw()` returns the new name. The name `RawFunction<Sig>` now belongs to the callable raw handle.
- `Object::resolve(name)` is renamed `Object::find_symbol(name)`. Use `resolve_raw<Sig>(name)` for the typed, lifetime-checked raw lookup.
- ABIX-STD removes the transitional `abix_str_utf8` and `abix_owned_str_utf8` aliases. Use `abix_str8` / `abix_owned_str8` for dynamic-width values, or `abix_text_utf8` / `abix_owned_text_utf8` for UTF-8 text. AMC-generated code must be on the matching 0.5.0 line.
- The package version is now `0.5.0` with `SameMinorVersion`: `find_package(ABIX 0.5.0)` succeeds, while `0.4.x` and `0.6.x` requests fail.
- `.abix` format remains `400000`; `libabix-runtime` remains ABI/soname `2`; the C ABI is unchanged.

#### Migration table

| 0.4.0                                                     | 0.5.0                                                 |
| --------------------------------------------------------- | ----------------------------------------------------- |
| `dll::RawFunction<FnPtr>` (returned by `Function::raw()`) | `dll::RawPointer<FnPtr>`                              |
| `Object::resolve(name)`                                   | `Object::find_symbol(name)`                           |
| `bool load(path, Status&)`                                | `Status load(path, const LoadOptions& = {})`          |
| `bool reload(path, Status&)`                              | `Status reload(path)` / `reload(path, options)`       |
| `bool unload(Status&)`                                    | `Status unload()`                                     |
| —                                                         | `Object::resolve_raw<Sig>(name)` → `RawFunction<Sig>` |
| `abix_str_utf8`                                           | `abix_str8` (or `abix_text_utf8`)                     |
| `abix_owned_str_utf8`                                     | `abix_owned_str8` (or `abix_owned_text_utf8`)         |

### Added

- `dll::LoadMode { contract, raw, automatic }` and `dll::LoadOptions { mode, lazy, global, nodelete }`. `lazy` maps to `RTLD_LAZY` on POSIX and is a no-op on Windows; `global` maps to `RTLD_GLOBAL`; `nodelete` maps to `RTLD_NODELETE` or pins the Windows module.
- `dll::RawFunction<Sig>`: a callable, RCU-protected raw handle with `call` / `try_call` / guarded variants / `valid()`. It pins `Control`, so `unload()` returns `stale_handle` while it is alive, and a reload makes it fail with `table_changed`.
- `Object::resolve_raw<Sig>(name)` performs the lookup inside an RCU read-side section and returns `StatusOr<RawFunction<Sig>>`; missing symbols use `not_found`.
- `Object::load_mode()` and `Object::is_degraded()` expose the actual mode and whether `automatic` fell back to raw. A malformed table is a hard `load_failed`, never a fallback.
- Raw-mode fixtures `raw_dll` (no table) and `raw_bad_table_dll` (malformed getter), plus `test/dll/raw_test.cpp` covering raw calls, guarded calls, reload invalidation, handle pinning, automatic fallback, option mapping and concurrent reads.
- `LoadOptions` is persisted on `Control` and inherited by `reload(path)`, so a raw object stays raw across reloads.

### Fixed

- Windows `nodelete` pins the loaded module with `GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS)`; a pin failure unloads the module and fails the load instead of silently ignoring the option.

## v0.4.1 — Windows UTF-8 loader and documentation fixes (2026-12-04)

### Fixed

- Windows: `dll::Object::load` converts the UTF-8 path to UTF-16 and calls `LoadLibraryW`, so modules under non-ASCII (for example Chinese or Japanese) install directories load. Invalid UTF-8 fails closed with `load_failed` and never falls back to the ANSI code page; `GetLastError()` is logged for conversion and load failures.
- tests: `test/dll/unicode_path_test.cpp` copies the `math_dll` fixture into a non-ASCII temporary directory and checks load plus call on every platform, and checks that an invalid UTF-8 path fails without crashing. This keeps the loader from regressing to the `A` API.
- cmake: `lease_api.json` now points at `SKL/ABIX/Interface/OwnerLease.h`, matching the header the installed package actually ships.

### Documentation

- `docs/abix/abix.md` and `docs/abix/without_amc.md` now describe the packed `format_version`, CLE v2, the full section-id map, `TYPE_ELEMENTS`, `CALL_ABI` and `FUNCTION_SYMBOLS`, and the current record layouts. The v4/v5 migration rules were removed with the old numbering.
- `DLL/Function.h` comments now name `call()` instead of the non-existent `operator()`.
- `docs/abix/api.md` / `api_zh.md` and `docs/benchmark/benchmark.md` / `benchmark_zh.md` quote checked `call()`, bound `bind().call()` and raw `.fn` as separate rows (5.10 / 3.97 / 1.14 ns on the Linux x86-64 reference host, commit `a3bccfd`, GCC 16.2.1). The collection notes state the platform, compiler, commit and CPU-scaling caveat instead of mixing the pre-`strcmp` 4.16 ns checked value with the bound path.
- `docs/abix/std.md` / `std_zh.md` state the canonical owned-string naming: `abix_owned_str8` is the dynamic owned view, `abix_owned_text_<enc>` is the typed owned view, and `abix_owned_str_utf8` is a transitional alias of `abix_owned_str8`.
- `docs/abix/wasm-profile.md` / `wasm-profile_zh.md` define the WASM projection profile v1: a restricted canonical value ABI (scalars, UTF-8 strings, spans, flat POD records, handles, EPCD errors, results, interfaces and a single event entry), the WASM-safe subset and fail-closed diagnostics, handle/bridge semantics, and the `wasm_contract_id` load gate. WASM remains a profile, not a target: `target.pointer_bits` stays `64`, `SKL_ABIX_FORMAT_VERSION` stays `400000`, and no public `abix_wasm_*` API is added. `test/wasm/` pins a format-`400000` `.abix` fixture, canonical byte vectors and rejection ids; it has no runtime dependency and is not wired into CMake or `ctest`.

### Added

- `test/cross_compiler/` and `run_matrix.py`: a cross-compiler C ABI acceptance matrix. The fixture builds a provider, a host and a pure C consumer, then runs every `(host, runtime, provider)` combination with GCC, Clang and `clang -stdlib=libc++`, so one toolchain's `libabix-runtime` is driven by another toolchain's code. The C consumer reads the module manifest through the C header and calls the raw adapter. `ABIX_BUILD_CROSS_COMPILER_FIXTURE` builds the targets and `abix-cross-compiler-matrix` runs the matrix (27 host/runtime/provider combinations and 9 C-consumer/provider combinations). The Linux CI job runs it after the behaviour suite and installs libc++.
- `Runtime/RuntimeABI.h` gains `abix_domain_api`, `abix_runtime_domain_handle()` and `abix_runtime_domain_api()`: an opt-in C operation table for `rcu::Domain` enter/exit. `ABIX_PORTABLE_DOMAIN` routes `rcu::LockGuard` through it; measured on Linux x86-64 it moves `BM_ABIX_Call` from 5.11 ns to 8.96 ns, so it stays off by default while the inline path remains the fast path.
- `Interface/ModuleABI.h` is the C spelling of `ModuleManifest`, `InterfaceManifestEntry` and `InterfaceMethod`, plus `ABIX_DEFINE_MODULE_QUERY` for C providers. `Module.h` and `Contract.h` assert that the C and C++ sizes and offsets match, and `abix-module-abi-c` compiles a C target in the normal test build.
- `SKL/ABIX/CAPI.h` is the C ABI umbrella (`ABIX_C_API_VERSION`): runtime, allocator, owner/lease, `ModuleABI.h`, callback and owned-string records. It is valid C11 and deliberately excludes the C++ loader/proxy/STD templates.
- `ABIX::c` is the C consumer target: C11, the public include root, and both runtime libraries. The runtime package test now builds and runs a C executable against the installed target.
- The runtime shared libraries carry `SOVERSION` from `ABIX_RUNTIME_ABI_VERSION` (currently `2`), so `libabix-runtime-rcu.so.2` is the stable soname.
- `abix-c-api-symbols` freezes the exported C surface: `libabix-runtime-rcu` and `libabix-runtime-pool` must export exactly the allowlisted `abix_*` symbols.
- `SKL/ABIX/Util/Version.h` is the single version system: `SKL_ABIX_VERSION_NUMBER(major, minor, patch)` packs `major * 10'000'000 + minor * 100'000 + patch`, `SKL_ABIX_VERSION_EXTRACT` unpacks it, and `SKL_ABIX_PROJECT_VERSION`, `SKL_ABIX_PROJECT_VERSION_STRING` and `SKL_ABIX_FORMAT_VERSION` are derived from it. The release macros avoid the existing `SKL_ABIX_VERSION(x)` DLL-token macro. `CMakeLists.txt` reads the triple from this header, so `project(... VERSION ...)`, `ABIX_VERSION` and the macros cannot drift; `ABIXConfig.cmake` additionally exports `ABIX_VERSION_NUMBER`.

### Breaking

- `.abix` format 0.4.0 (400000) adds the optional `35 Validation` section (`0` none, `1` boundary, `2` debug) for the AMC code-generation boundary policy, and the optional `34 TypeStrings` table (`type_index`, `encoding`, `flags`). The table carries the ABIX-STD encoding of a typed text view; unknown encodings and unknown flag bits fail closed. Encoding participates in `TypeID` and is excluded from `LayoutHash`/`CALL_ABI`. The container layout changed, so 0.4.0 artifacts must be regenerated.
- ABIX-STD string encoding is frozen. `abix_encoding` is `0..12` with exact code-page names (`cp1252`, `cp932` = Windows-31J, `cp949` = UHC; `gbk` = cp936, `big5` = cp950). `abix_str8/16/32` are the dynamic width views, `abix_text_<enc>` the typed C views, `abix_std::text<E>` the checked C++ view, and `abix_owned_str8/16/32` / `abix_owned_text_<enc>` the owned forms. `len` is measured in code units; the canonical empty is `{ NULL, 0, encoding, 0 }`; `flags` replaces `reserved` and bit 0 is `nul_terminated`. Unknown encodings and unknown flag bits fail closed. `abix_str_utf8` and `abix_owned_str_utf8` remain transitional aliases for 0.4.0 and are removed in 0.5.0.
- `.abix` container versioning moved to the packed numeric scheme and restarts at `0.4.0` (`SKL_ABIX_FORMAT_VERSION == 400000`). The header field widened from `u16` to `u32` and the header grew from 20 to 24 bytes (`hash_algorithm` moved to `0x08`, a reserved `u16` at `0x0A`, directory at `0x14`). Artifacts written with the previous `1`–`5` counter are no longer readable, and `format_version = 4` compatibility is gone.
- Removed the legacy `log_sink_t` callback and the `set_log_sink` / `get_log_sink` accessors. `LogState` now carries one `log_record_sink_t`; use `LogRecord::length` / `truncated` for what the old callback could not report.
- Removed the historical `model::TypeInfo` alias; use `model::TypeDesc`.
- Removed the backward-compatible `SKL_ABIX_INTERFACE_DATA` macro; use `SKL_ABIX_INTERFACE_UNIQUE_DATA` or `SKL_ABIX_INTERFACE_DECLARE(UNIQUE, ...)`.
- Removed `RawFunction::operator FnPtr`; take `.fn` after `valid()`.
- Renamed the untyped discovery binding to `bind_interface_raw`; it no longer claims to verify a contract. The checked form is `bind_interface<Traits>`, which rejects `interface_not_found`, `version_mismatch` and `signature_mismatch` and releases its lease on failure. `BoundInterface::valid()` now also requires `status == ok`.
- The package version is now `0.4.0` with `SameMinorVersion` compatibility: `find_package(ABIX 0.4.0)` succeeds, while `0.3.x` and `0.4.1` requests fail.

### Added

- `dll::Function::call(LockGuard&, ...)` and `try_call(LockGuard&, ...)` let one read-side section cover a batch of calls while keeping the per-call image/entry validation.
- `rcu::LockGuard::domain()` / `valid()` and a Debug-only thread-ownership check for guarded calls.
- `rcu::Domain::shared_layout_ok()` and the `abix_rcu_layout` C ABI record: `SKL_ABIX_RCU_MAX_READERS`, the cache-line size and the reader/epoch layouts are validated against `libabix-runtime` before any reader/writer operation. A full reader table or a layout mismatch makes `enter()` return false and `dll::Function::call()` report `CallError::runtime_unavailable` instead of aborting.
- Variadic function types are part of `dll::FnSig` identity, so `int(int)` and `int(int, ...)` cannot share one resolved entry.
- The `Function::call` fast path now revalidates the entry name with `strcmp` in addition to the 32-bit name hash. The hash is a filter/checksum, not the identity; a collision or a reused index cannot dispatch the wrong function.
- Lease `pin`/`unpin` loader hooks now run outside the control mutex. A re-entrant lease acquire from a module initializer/destructor fails closed instead of deadlocking; a dedicated reentrancy test covers the pin and unpin transitions.

### Changed

- `rcu::Domain::instance()` caches the process-wide pointer once per image, and `rcu::Domain::exit()` publishes quiescence with a release store. On the reference host `BM_ABIX_Call` moves from 9.09 ns to 4.16 ns (5.10 ns after the name `strcmp`) and `BM_EBR_EnterExit` from 6.42 ns to 4.73 ns.
- `dll::Function` now holds its read-side section in a `rcu::LockGuard` internally; the public call semantics are unchanged.
- README, roadmap, competitors and API docs now describe the fixed/reusable reader table, the 0.4.0 version and the checked/raw interface binding split instead of the pre-0.4 reader model.

## v0.4.0 — Breaking ABIX-STD layouts and advanced cross-language contracts (2026-11-09)

### Breaking

- Replaced `abix_optional<T>` with the explicit `{ uint32_t discriminant; uint32_t reserved; alignas(T) T value; }` layout. Only `0` and `1` are valid discriminants; a non-zero `reserved` fails closed; `value` is not read for None.
- Replaced `abix_result<T>` with the explicit `{ int32_t status; uint32_t reserved; alignas(T) T value; }` layout. `status` is a transport status, not the 16-byte `ErrorCode`.
- Replaced `abix_str<CodeUnit>` with `{ const CodeUnit *data; uint64_t len; uint32_t encoding; uint32_t reserved; }`; the former implicit trailing padding is now an explicit validity sentinel.
- Removed the v0.3.x layouts without a compatibility layer or `_v1`/`_v2` aliases. Old `.abix` artifacts and generated bindings must be regenerated with AMC v0.4.0+.
- The package version is now `0.4.0` with `SameMinorVersion` compatibility: `find_package(ABIX 0.4.0)` succeeds, while `0.3.x` and `0.5.x` requests fail.

### Added

- `SKL/ABIX/Interface/OwnerABI.h`: the C-visible canonical `abix_owner_handle` (`object`, `mode`, `flags`, `destroy`, `module_instance`) with 64-bit layout assertions; `skl::abix::owner::handle` is now its C++ alias.
- `SKL/ABIX/CABI/STD/OwnedString.h` / `OwnedSpan.h`: `abix_owned_str` and `abix_owned_span<T>` as an existing borrowed view plus an owner, so the view stays zero-copy and the owner is the only release path.
- `cmake/owner_handle.json` and the installed `ABIX_OWNER_HANDLE_JSON`: the canonical 64-bit owner-handle layout for AMC and language adapters.
- `test/conformance/`: one native library consumed by C, C++, Rust and Zig consumers with explicit `#[repr(C)]` / `extern struct` adapters, including 32-bit/64-bit C/C++ layout checks, invalid-discriminant and non-zero-`reserved` rejection, and owned-string/owned-span release.
- `test/std_contract_test.cpp`: explicit v0.4.0 layout assertions for `int32_t`, `int64_t` and pointer instances, the owner handle and owned views, plus v0.3.x optional/result byte-layout negative cases.
- Advanced-contract decisions recorded in the local `memory/` notes: A4-0 gap audit, A4-1 Variant/Range/MapView decision, A4-2 Interface/trait-object mapping, A4-3 tagged union, A4-4 lifetime boundary, A4-5 compatibility and A4-6 conformance.
- `ABIXConfigVersion.cmake` negative tests in `test/cmake_runtime_package_test.py`.

### Changed

- `docs/abix/std.md` / `std_zh.md` now document the v0.4.0 explicit layouts, the owner handle, owned views, the layout matrix and the conformance fixture.
- `ABI-SPEC.md` §9.1 records the explicit ABIX-STD layouts, the canonical owner handle and owned views, §14.2 records the STD layout revision and lockstep matrix, and §16 documents the ABIX-STD validity-sentinel exception to ordinary reserved fields.
- The migration and advanced-contract notes moved out of the published `docs/` tree into the local `memory/` working notes until the 1.0.0 documentation freeze; [`docs/abix/std.md`](docs/abix/std.md) keeps the normative layout summary.
- Bumped the MICS submodule to include the consteval fallback and qualified `enum_traits` fixes required by the v0.4.0 headers.

### Compatibility

- Breaking for ABIX-STD consumers, generated bindings and `.abix` artifacts. Regenerate all artifacts with AMC v0.4.0+.
- No `.abix` format version change and no change to `TypeID`, `LayoutHash` or `ABIHash` rules.
- `abix_span`, `abix_callback` and `abix_callback_owned` keep their v0.3.x layouts.
- The owner handle keeps its 32-byte 64-bit layout; only its canonical C spelling (`abix_owner_handle`) and the owned-view containers are new. `skl::abix::owner::handle` remains source-compatible and is now an alias of the C type.
- `Model::Target` / `BinaryImage::Target` are unchanged; AMC `TargetFacts` remains the layout authority.

## v0.3.4 — v0.4 lockstep documentation fix (2026-11-08)

### Fixed

- Correct the v0.4 migration lockstep matrix: AMC v0.3.3 remains on ABIX 0.3.x; AMC v0.4.0+ is the breaking lockstep release.
- Update the regeneration checklist to AMC v0.4.0+.

### Compatibility

- Documentation-only patch. No header, layout, package-version or runtime behavior change.

## v0.3.3 — v0.3.x surface freeze and v0.4.0 migration (2026-11-08)

### Added

- `v0.4-migration.md` and `v0.4-migration_zh.md` (since moved to `memory/`): the breaking STD layout changes, the AMC/ABIX lockstep matrix and the regeneration checklist.
- Deprecation notes in `docs/abix/std.md` and `std_zh.md` for `abix_optional`, `abix_result` and `abix_str`.

### Compatibility

- No layout change in v0.3.3. This is the last additive 0.3.x release before the v0.4.0 breaking update.

## v0.3.2 — STD conformance and language adapter rules (2026-11-08)

### Added

- `docs/abix/std.md` and `std_zh.md`: explicit Rust/Zig adapter rules for `abix_optional`, `abix_result`, `abix_str`, `abix_span`, callbacks and `Owner<T>`.
- `test/std_contract_test.cpp`: conformance checks for `abix_result` status round-tripping, the single-byte optional discriminant and owned-callback defaults, plus invalid-discriminant and incomplete-callback checks that the ABI does not silently normalize.
- `docs/abix/safety.md` and `safety_zh.md`: the S1/S2 metadata decision, its AMC `.semantic` location and the `checked` versus `enforced` boundary.
- `ABI-SPEC.md` §10.2: `TargetFacts` is the layout authority; a missing target is `unverifiable`, never the host.

### Compatibility

- Additive: no existing STD layout, `ErrorCode` layout or `ModuleLease` semantics changed.

## v0.3.1 — Cross-language lease C ABI (2026-11-08)

### Added

- `SKL/ABIX/Interface/LeaseABI.h`: the C ABI contract for cross-language module leases, including the Host-owned function table, registry-scoped `uint64_t` tokens and `abix_status`.
- `abix::to_error_code(abix_status)` and `abix::is_success(abix_status)` mapping to the existing `ErrorCode` / `CallError` / `ModuleStatus` identity.
- `test/lease_abi_test.cpp`: contract tests with a mock Host registry covering token lifetime, duplicate release, registry CLOSING/destroy, draining/busy, independent registries and token overflow.
- `docs/abix/lease.md` and `lease_zh.md`: the normative contract and the ABIX / AMC / plugin responsibility boundary.
- Additive `abix_callback_owned` with an explicit `release`, `flags` and `reserved` field; the borrowed `abix_callback` layout is unchanged.
- `test/std_contract_test.cpp`: portable layout audit for `abix_optional`, `abix_result`, `abix_str`, `abix_span`, `abix_callback`, `abix_callback_owned` and the `Owner<T>` projection across pointer widths and alignments.
- Additive `abix_std::Owner<T>` as a source-level projection of `owner::handle`; it adds no ABI type or layout field.

### Compatibility

- Additive: no existing STD layout, `ErrorCode` layout or `ModuleLease` semantics changed.
- ABIX still does not export a global lease registry; the Host owns the registry and function table.

## v0.3.0 — AMC split, runtime-only ABIX and error ABI

AMC is now an independent repository and package. ABIX keeps the header-only runtime and no longer contains or builds the AMC toolchain, its artifact libraries, Aue, or the LLDB plugin. v0.3.0 also adds the ABIX-side error identity contract.

### Added

- `SKL/ABIX/Error/` with the fixed-layout `skl::abix::ErrorCode` (`{uint64 domain, int32 value, uint32 reserved}`, 16 bytes / 8-byte aligned) and the `success()`, `is_success()`, `is_canonical()` contract.
- ABIX domain allocation under the SKL owner mask: module `0x002`, local domains `0x0001..0x0005` for `call`, `interface`, `module`, `manifest` and `lifecycle`; the allocation table is recorded in `memory/error-abi.md`.
- `constexpr`, allocation-free `to_error_code()` mappings for `CallError`, `InterfaceStatus`, `ModuleStatus` and `ManifestStatus`. Success maps to canonical `{0, 0, 0}`; unknown values keep their numeric identity.
- A frozen Error ABI specification (`memory/error-abi.md` and `memory/error-abi_zh.md`, plus `ABI-SPEC.md` §6.2) covering layout, success, domain allocation, unknown/reserved values, unload lifetime, language mapping and EPCD interoperability.
- `test/error_code_test.cpp` for layout, canonicality, domain values and known/unknown mappings; the v0.2.1 test-only prototype header is removed.
- Explicit error outputs for setup-time DLL operations: `Object::load(path, error)`, `Object::reload(path, error)`, `Object::unload(error)` and `Function::try_resolve()`. They report a `CallError` without reading or writing `last_error()`; the original signatures remain as compatibility wrappers.
- `test/error_flow_test.cpp` for explicit success/failure reporting, unchanged `last_error()` behavior, unload refusal through `stale_handle`, and a saved `ErrorCode` remaining valid after the module object is destroyed.
- Lifecycle coverage in `test/interface_module_test.cpp`: a saved `ErrorCode` survives `ModuleRegistry` unload, a `ModuleLease` blocks unload, and lease acquisition after unload fails closed instead of touching a retired module.
- Optional `test/epcd_compat_test.cpp`, built only when EPCD headers are available: verifies `ErrorCode` size/alignment/offsets, shared domain masks and field-by-field conversion without making EPCD a runtime dependency.

### Changed

- Removed the `AMC/` directory, including its targets, tests, headers, tools, Aue and artifact-library sources. AMC is developed in <https://github.com/Sukanle/AMC> and consumes an installed runtime-only ABIX package; when no package is found it fetches ABIX into its own `dependencies/` directory.
- `AMC::format`, `AMC::abi`, `AMC::metadata` and `AMC::tools` now belong to the AMC package. ABIX no longer exports `ABIX::format/abi/metadata/tools`.
- ABIX package configuration is runtime-only: `ABIX::runtime`, `ABIX::ABIX` and `MICS`; fmt is not a runtime dependency.
- Removed the monorepo-only AMC integration tests. AMC now has standalone core, e2e, package, feature, Rust provider/panic, cancellation, interop and capability-generation tests, plus an independent CMake integration test.
- Aue moved to the AMC repository; AMC-specific tooling is no longer required to build the ABIX runtime and its tests.

### Compatibility

- This is a package-layout breaking change: consumers that need `ABIX::format/abi/metadata/tools` should depend on the AMC package.
- The error ABI is additive: existing `CallError` / `InterfaceStatus` / `ModuleStatus` / `ManifestStatus` values are unchanged, and `last_error()` keeps its thread-local, per-DSO semantics.
- No `.abix` wire-format change.
- ABIX Runtime does not depend on EPCD; interoperability is a field-by-field conversion on the EPCD side.
- ABIX runtime remains no-exception/no-RTTI; AMC keeps its own exception/RTTI policy.

## v0.2.4 — No-exception/no-RTTI runtime build

Build-contract release: ABIX runtime targets are compiled as an explicit-control-flow layer, without C++ exception handling or RTTI metadata.

### Added

- `ABIX_RUNTIME_NO_EXCEPTIONS=ON` and `ABIX_RUNTIME_NO_RTTI=ON` (both default) apply `-fno-exceptions -fno-rtti` (MSVC `/EHs-c- /GR-`) to ABIX runtime tests and DLL plugins.
- The README documents the runtime contract and the AMC exception/RTTI boundary.

### Changed

- ABIX runtime tests/plugins no longer carry exception landing pads or RTTI metadata in their generated objects.
- AMC keeps the compiler defaults: C++ exceptions and RTTI remain enabled for its LLVM/Clang/fmt/toml++ and `try/catch` paths.

### Compatibility

- No public ABI or `.abix` format change.
- `ABIX::runtime` remains header-only and does not force flags on consumers.
- AMC is not part of the no-exception/no-RTTI contract.

## v0.2.3 — Runtime-only package and diagnostics

Packaging and diagnostics release: the header-only runtime and its CMake package are now installable without AMC, LLVM, Clang, fmt or the static ABIX libraries.

### Added

- `ABIX::runtime` and the ABIX package metadata are created and installed outside the AMC/LLVM branch.
- `ABIX_BUILD_RUNTIME_ONLY=ON` skips AMC, tests, benchmarks and DLLs for runtime-only builds.
- `ABIX_INSTALL` controls ABIX install rules; it defaults to ON only for a top-level build.
- `abix-cmake-runtime-package-test` installs a runtime-only package and consumes it with `ABIX::runtime` while fmt is disabled.
- Logging now has an explicit `LogState`, ABIX-atomic sink/level registration, a runtime threshold, and a length-aware `LogRecord` callback with truncation.
- `ABIX_LOG_*_TO(state, ...)` macros route diagnostics through an explicit state for host-owned logging.
- Log configuration uses `SKL/ABIX/Util/Atomic.h` over plain function-pointer and `uint8_t` storage instead of `std::atomic`, avoiding standard-library object-layout coupling across DLL/CRT boundaries.
- `ABIX_LOG_THREAD_SAFE` selects thread-safe configuration (default) or the low-overhead single-threaded/fixed-sink policy; `ThreadSafeLogState` and `SingleThreadedLogState` are also available explicitly.
- Added an optional Quill integration test (`ABIX_ENABLE_QUILL_TEST`).

### Changed

- `ABIXConfig.cmake` requires MICS for the runtime, but only requires fmt when the format/ABI/metadata/tools components or the full aggregate are used.
- `ABIX::ABIX` is always available: it is runtime-only in a runtime-only package and gains the optional libraries in a full build.
- Subproject defaults for tests, benchmarks, AMC, DLL variants and bundled MICS installation are now OFF. `MICS_INSTALL` is no longer forced.
- Global build-type, compiler-option and compile-command settings are limited to top-level builds.
- The logging default threshold is `Warning`; callers that need `Info`/`Debug` must lower it. The legacy `log_sink_t` callback was retained in v0.4.0.
- Log macros no longer rely on the GNU `##__VA_ARGS__` extension.

### Compatibility

- Additive packaging change; no `TypeID`, `.abix` format or public ABI change.
- `find_package(ABIX 0.2 CONFIG REQUIRED)` and `ABIX::runtime` work from the installed prefix without a LLVM/AMC installation.

## v0.2.2 — Built-in type IDs

Additive release: predefined canonical `TypeId` constants for the primitive ABI descriptors. No existing identity or wire format changes.

### Added

- `SKL/ABIX/Model/ABI.h` exposes predefined IDs for void/bool, signed and unsigned integers, pointer-sized `isize`/`usize`, IEEE and extended floating formats, `long double`, and the character kinds.
- `wint_t` resolves to its underlying integer `TypeId`; ABIX does not invent a `prim:wint` descriptor because `wint_t` is a typedef, not a distinct ABI kind.
- `test/builtin_types_test.cpp` checks every predefined ID against `canonical_type_id()` and the host `long double` / character signedness.

### Changed

- Normalised the internal bfloat16 format spelling to `bf16`, matching the canonical `prim:fbf16` descriptor.

### Compatibility

- Additive only: existing `TypeID` / `LayoutHash` / `ABIHash` values are unchanged.
- No `.abix` format or public ABI change.

## v0.2.1 — Maintenance

This is a maintenance release: it fixes existing behavior and adds tests and documentation. It does not change the public ABI or the error protocol.

### Fixed

- `last_error()` is now genuinely thread-local. Its documentation now states that it is per-thread and per-DSO host diagnostic state, not a cross-module error channel.

### Changed

- Existing error-status enums now carry explicit numeric values and stable `to_string()` spellings. Existing numbers are unchanged; this is additive.
- `docs/development/roadmap.md` and the README list the maintenance release.

### Tests

- Added thread-isolation and stable error-string tests.
- Added cross-language error-propagation coverage for success, known failure and an unknown status code.
- Added `[[error]]` negative tests: no contract, unknown function, out-of-range parameters/fields, and unknown status preservation.
- Added a provider-side Rust panic boundary test (caught panic and uncaught panic abort).

### Documentation

- Documented the per-thread / per-DSO scope of `last_error()`.
- Documented that Zig does not project error sets / error unions yet.

### Compatibility

- No `.abix` format change.
- No `TypeID` / `LayoutHash` / `ABIHash` change.
- `[[error]]` v1 and `abix.error/1` are unchanged.
- No public ABI or generated-code semantic change.
