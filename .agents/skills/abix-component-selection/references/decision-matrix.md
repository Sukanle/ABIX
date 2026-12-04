# Decision Matrix

Capability-first comparison. "ABIX fit" describes where ABIX is a natural fit, not a claim that alternatives are worse. Alternatives are representative, not exhaustive.

## 1. ABI description and verification

| Question                    | ABIX / AMC                                                                                            | libabigail / ABI Compliance Checker                                 | Custom tests / DWARF                       |
| --------------------------- | ----------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------- | ------------------------------------------ |
| What it produces            | `.abix` IR + metadata + compatibility/map records                                                     | ABI corpus / XML / diff report                                      | Whatever the team builds                   |
| Scope                       | Model + IR + artifact + runtime projection                                                            | Analysis and diff of ELF/DWARF                                      | Project-specific                           |
| Choose ABIX when            | You need a reusable ABI object, cross-language projection, runtime metadata, or contract verification | You only need to diff two ELF libraries                             | The ABI surface is tiny and changes rarely |
| Choose the alternative when | —                                                                                                     | You need a mature, standalone ELF ABI diff with minimal integration | You cannot add a toolchain dependency      |
| Main cost                   | AMC/LLVM build-time dependency, artifact workflow                                                     | ELF/DWARF limitations, no IR/runtime contract                       | Maintenance and blind spots                |

## 2. Non-intrusive polymorphism / plugin contracts

| Question                    | ABIX Interface                                                                                              | C++ virtual functions          | ngcpp/proxy                           | COM                      | Wasm Component Model                  |
| --------------------------- | ----------------------------------------------------------------------------------------------------------- | ------------------------------ | ------------------------------------- | ------------------------ | ------------------------------------- |
| Abstraction carrier         | `InterfaceId` + ordered method slots + adapter                                                              | Base class + vtable            | C++20 facade + dispatch               | IID + vtable + runtime   | WIT + portable component runtime      |
| Modifies provider type      | No                                                                                                          | Yes (inheritance)              | No                                    | Yes (implementation)     | No (separate component)               |
| Cross-DLL                   | Yes, with manifest/lease                                                                                    | Fragile                        | Same-toolchain mainly                 | Yes                      | Yes                                   |
| Cross-language              | Yes, via AMC/providers                                                                                      | No                             | C++ only                              | Windows-oriented         | Yes, inside Wasm                      |
| Versioning                  | Explicit interface version + slots                                                                          | Add/remove virtual = ABI break | Facade versioning                     | IID/interface versioning | WIT/package versioning                |
| Choose ABIX when            | You need a versioned, non-intrusive native contract across DLLs/languages and want to keep native execution | One C++ world, no boundary     | C++20-only, compile-time facade       | Windows COM ecosystem    | Portable sandboxed components         |
| Choose the alternative when | —                                                                                                           | No boundary                    | C++20-only and no cross-language need | You are already in COM   | You need a portable component runtime |

Important: ABIX Interface is **not** a vtable standard. It defines a contract above the vtable and uses provider adapters. It does not make C++ virtual calls portable by itself.

## 3. Cross-language binding generation

| Question                    | AMC providers                                                                            | bindgen / SWIG / cbindgen                                                   | Hand-written FFI                |
| --------------------------- | ---------------------------------------------------------------------------------------- | --------------------------------------------------------------------------- | ------------------------------- |
| Input                       | Source or `.abix`                                                                        | C/C++ headers                                                               | ABI spec / headers              |
| Output                      | C++/Rust/Zig/Lua projections, adapters                                                   | Rust/Python/Java/etc. bindings                                              | Manual declarations             |
| ABI identity                | `TypeID` / `LayoutHash` / `ABIHash`                                                      | Source-level mapping                                                        | Whatever the author encodes     |
| Choose AMC when             | You want ABI-level projection, layout validation, and one artifact for multiple backends | You need a mature binding generator for a specific language                 | The surface is small and stable |
| Choose the alternative when | —                                                                                        | Source headers are the source of truth and ABI-level identity is not needed | Tooling must be minimal         |
| Main cost                   | Build-time AMC/LLVM, provider setup                                                      | C++ feature limitations, source-oriented                                    | Drift and maintenance           |

## 4. Cross-DLL function table / binding

| Question                    | ABIX DLL binding                                                     | Hand-written C ABI + `dlsym`                   | C++ virtual plugin API         |
| --------------------------- | -------------------------------------------------------------------- | ---------------------------------------------- | ------------------------------ |
| Contract                    | Stable export table, typed function handles                          | C symbols + function pointers                  | Compiler vtable                |
| Versioning                  | Table format/version + entries                                       | Manual                                         | ABI break on virtual changes   |
| Discovery                   | `dll::Object` / table lookup                                         | Platform loader calls                          | Custom factory                 |
| Choose ABIX when            | You want a portable, typed, versioned table and explicit load errors | The surface is tiny or must avoid dependencies | Same compiler/toolchain only   |
| Choose the alternative when | —                                                                    | You need zero dependencies                     | No cross-toolchain requirement |

## 5. Runtime type metadata

| Question                    | ABIX Metadata / `TypeRegistry`                                             | Custom RTTI / generated tables                 | Debug info only               |
| --------------------------- | -------------------------------------------------------------------------- | ---------------------------------------------- | ----------------------------- |
| Runtime lookup              | `TypeID` + version                                                         | Custom                                         | Not intended for runtime      |
| Validation                  | Layout conflict detection at registration                                  | Custom                                         | None                          |
| Metadata modes              | Debug / RelWithDebInfo / Release                                           | Custom                                         | DWARF/PDB                     |
| Choose ABIX when            | You need validated, versioned runtime metadata and a compact release image | The metadata is simple and internal            | Debugging is the only use     |
| Choose the alternative when | —                                                                          | You control both ends and the surface is small | You do not need runtime facts |

## 6. Object ownership across a boundary

| Question                    | ABIX Owner ABI                                                           | Reference counting         | `shared_ptr` across DLL          | GC                                 |
| --------------------------- | ------------------------------------------------------------------------ | -------------------------- | -------------------------------- | ---------------------------------- |
| Release location            | Creator's destroy entry                                                  | Whoever holds the last ref | ABI/allocator-sensitive          | Runtime                            |
| Modes                       | borrowed / owned / copied                                                | Single model               | Single model                     | Implicit                           |
| Cross-language              | Explicit C handle                                                        | Possible                   | Fragile                          | Language-specific                  |
| Choose ABIX when            | You need explicit creator-owned release and lease-backed module lifetime | The object graph is simple | Same toolchain/allocator         | You already have a GC runtime      |
| Choose the alternative when | —                                                                        | Refcount is enough         | Same CRT/toolchain is guaranteed | Native determinism is not required |

## 7. Safe unload / hot reload

| Question                    | ABIX RCU + lease                                 | Refcount / quiescence                      | Hazard pointers                 | No unload            |
| --------------------------- | ------------------------------------------------ | ------------------------------------------ | ------------------------------- | -------------------- |
| Reader cost                 | Low epoch enter/exit                             | Atomic inc/dec                             | Hazard publication              | Zero                 |
| Writer wait                 | Grace period                                     | Drain                                      | Scan                            | None                 |
| Choose ABIX when            | Read-mostly calls and modules must unload safely | Calls are short and refcount is acceptable | You already use hazard pointers | Modules never unload |
| Choose the alternative when | —                                                | The workload is write-heavy                | You have the infrastructure     | Simplicity wins      |

## 8. Cross-language data passing

| Question                    | ABIX-STD                                         | JSON / HTTP                                            | Protobuf / FlatBuffers                                   | Manual C structs          |
| --------------------------- | ------------------------------------------------ | ------------------------------------------------------ | -------------------------------------------------------- | ------------------------- |
| Boundary                    | Native binary, same process                      | Process/network transport                              | Wire/serialized                                          | Native binary             |
| Contracts                   | borrow / own / copy, span/string/optional/result | JSON schema + HTTP semantics                           | Schema + serialization                                   | Whatever is declared      |
| Zero-copy                   | Yes, for borrowed views                          | No (parse/serialize)                                   | FlatBuffers can be zero-copy; Protobuf is not            | Yes                       |
| Choose it when              | You need native ABI views and explicit ownership | The boundary is already HTTP or must be human-readable | Data crosses a network/process or needs schema evolution | The data is trivial       |
| Choose the alternative when | —                                                | You need native calls and cannot afford serialization  | A native in-process view is enough                       | A single struct is enough |

Boundary rule: JSON/HTTP and ABIX-STD solve different layers. JSON/HTTP serializes data across a process/network boundary; ABIX-STD defines native in-process views and ownership. If JSON/HTTP already handles the boundary, ABIX-STD is not a dependency and is not a replacement. Use ABIX-STD only for the native call path; the two can coexist.

## 9. Offline binary inspection

| Question                    | ABIX Binary capability                   | `readelf` / `objdump` / `otool` | libbfd                      |
| --------------------------- | ---------------------------------------- | ------------------------------- | --------------------------- |
| Portability                 | One API over ELF/Mach-O/PE               | Per-platform tools              | Library, platform-dependent |
| Metadata region             | Native support                           | Manual section parsing          | Manual                      |
| Choose ABIX when            | The tool must be portable and integrated | Ad-hoc inspection is enough     | You already use libbfd      |
| Choose the alternative when | —                                        | One platform, one-off           | Existing toolchain          |

## 10. What ABIX is not competing with

| Need                          | Better-fit layer                   |
| ----------------------------- | ---------------------------------- |
| Network RPC / service schema  | gRPC, Protobuf, Cap'n Proto        |
| Package dependency resolution | Conan, vcpkg                       |
| Build graph                   | CMake, Bazel                       |
| Sandboxed portable components | Wasm Component Model               |
| Debug information format      | DWARF, PDB                         |
| Source-level refactoring      | Compiler/clangd tooling            |
| General serialization         | Protobuf, FlatBuffers, MessagePack |
