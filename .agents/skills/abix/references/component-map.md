# ABIX Component Map

Source-grounded details for each ABIX component. Paths are relative to the repository root. Headers are included as `"SKL/ABIX/..."`; the include root is `include/` in the source tree and the install prefix on an installed package.

> Authority order: `ABI-SPEC.md` > `ARCHITECTURE.md` > `LANGUAGE-PLUGIN.md` > `docs/` > implementation. If this map disagrees with those documents, the documents win.

## 1. ABI model and identity

| Item          | Detail                                                                                                                        |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| Headers       | `include/SKL/ABIX/Model/Model.h`, `ABI.h`, `Compat.h`, `Map.h`, `Bootstrap.h`                                                 |
| Namespace     | `skl::abix::model`                                                                                                            |
| Key types     | `TypeId` (128-bit), `LayoutHash` (128-bit), `SignatureHash`, `TypeDesc`, `TypeLayout`, `Field`, `Target`, compatibility kinds |
| Key functions | `canonical_type_id`, `canonical_layout_hash`, `abi_signature_hash`, compatibility helpers                                     |
| Dependencies  | ABIX headers + MICS headers                                                                                                   |
| Standalone    | Yes, header-only                                                                                                              |
| Owns          | The ABI semantic model: what a type/layout/function is and how it is identified                                               |
| Does not own  | Parsing source, serializing `.abix`, loading modules, calling functions                                                       |
| Docs          | `.agents/ABI-SPEC.md` §4–§12, `docs/architecture/compatibility.md`, `docs/development/type-model.md`                          |

Use it when you need to compute or compare ABI identity and layout without pulling in the runtime. Do not hand-write canonical type spellings for pointers or complex types; read them from an `.abix` artifact or an AMC query.

## 2. Metadata runtime

| Item         | Detail                                                                                                                                    |
| ------------ | ----------------------------------------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/Metadata/Descriptor.h`, `Metadata.h`, `TypeRegistry.h`; `include/SKL/ABIX/Runtime/TypeRegistry.h`                       |
| Namespace    | `skl::abix::metadata`, `skl::abix::runtime`                                                                                               |
| Key types    | `ModuleDescriptor`, `TypeDescriptor`, `FieldDescriptor`, `runtime::TypeRegistry`, `runtime::RegistryEntry`, `RegisterStatus`              |
| Dependencies | ABIX runtime support libraries (`ABIX::runtime`) for the registry implementation; generated descriptor headers from AMC                   |
| Standalone   | Runtime component; not header-only in the same sense as the model                                                                         |
| Owns         | Validating and registering module metadata; versioned lookup by `TypeID`; materializing the Metadata Region into pointer-rich descriptors |
| Does not own | Extracting metadata from source; the canonical ABI model (it consumes it)                                                                 |
| Docs         | `docs/architecture/runtime.md`, `docs/abix/metadata_modes.md`, `docs/abix/api.md` §"ABI Metadata Runtime and AMC"                         |

Registration rules worth remembering:

- A repeated `TypeID` within one module version must carry the same `LayoutHash`; a conflict is rejected.
- A later version may carry a different layout and coexist as its own entry.
- `find_by_id` returns the newest version; `find_type(id, version)` pins an exact version.
- `type_of<T>()` requires generated `TypeTraits<T>`.

Use it when a host must validate loaded modules or answer type questions at runtime. Skip it when the ABI is fully known at compile time and no runtime metadata is needed.

## 3. DLL binding (`DLL` + `Runtime`)

| Item         | Detail                                                                                                                                         |
| ------------ | ---------------------------------------------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/DLL/DLL.h`, `Object.h`, `Function.h`, `Export.h`, `FnSig.h`, `DLLPtr.h`; `include/SKL/ABIX/Runtime/Closure.h`                |
| Namespace    | `skl::abix::dll`, `skl::abix::runtime`                                                                                                         |
| Key types    | `dll::Object`, `dll::Function<Sig, CC>`, `dll::CallError`, `Runtime::Entry` / `Table`, `runtime::Closure`                                      |
| Dependencies | `ABIX::runtime` (RCU domain, pool, allocator); MICS                                                                                            |
| Standalone   | Runtime component                                                                                                                              |
| Owns         | Loading a module, locating the stable ABIX export table, resolving typed function entries, native invocation, smart pointers for DLL resources |
| Does not own | Rich interface contracts, cross-language type projection                                                                                       |
| Docs         | `docs/abix/api.md` §3–§10, `docs/architecture/runtime.md`                                                                                      |

Two distinct mechanisms live here:

1. **POD export table** — `SKL_ABIX_DEFINE_TABLE` / `SKL_ABIX_ENTRY` produce a flat, versioned table of function entries. This is ABIX's stable public call ABI.
2. **Typed function handle** — `dll::Function<Sig>` reads an entry and calls it through a native function pointer. After binding there is no per-call lookup or marshalling.

Use it when the boundary is a C-style shared-library function table and the consumer can name the signatures. If the boundary needs interfaces with multiple implementations, discovery, versions, leases, or ownership, use Interface instead or on top.

## 4. Interface contract layer

| Item         | Detail                                                                                                                                                                                                                                                                      |
| ------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/Interface/Interface.h` and the individual headers: `Contract.h`, `Catalog.h`, `Ref.h`, `Proxy.h`, `Declaration.h`, `Module.h`, `ModuleCatalog.h`, `ModuleTable.h`, `Lease.h`, `Owner.h`, `Discovery.h`                                                    |
| Namespaces   | `skl::abix::poly` (contracts/proxies/discovery), `skl::abix::owner` (owner ABI)                                                                                                                                                                                             |
| Key types    | `InterfaceId`, `InterfaceMethod`, `InterfaceImplementation`, `InterfaceCatalog<Cap>`, `InterfaceRef<N>`, `UniqueInterfaceProxy<Traits>`, `SharedInterfaceProxy<Traits>`, `ModuleManifest`, `ModuleCatalog`, `ModuleControl`, `ModuleLease`, `owner::handle`, `owner::guard` |
| Dependencies | Header-only for the contract/catalog/ref/proxy path (needs MICS headers). Discovery/lease/owner need the ABIX runtime allocator and loader support; link `ABIX::runtime` for those                                                                                          |
| Standalone   | Yes — see [`../../abix-interface/SKILL.md`](../../abix-interface/SKILL.md) and `docs/abix/without_amc.md`                                                                                                                                                                   |
| Owns         | Non-intrusive polymorphism: interface identity, method identity, adapter binding, resolved slot cache, module manifests, leases, owner semantics                                                                                                                            |
| Does not own | Vtables, C++ inheritance, object layout, serialization, network transport, security                                                                                                                                                                                         |
| Docs         | `docs/abix/interface.md`, `docs/abix/without_amc.md`, `docs/abix/lease.md`                                                                                                                                                                                                  |

Core model:

- `InterfaceId` = content hash over name, version, and ordered method signatures.
- Method identity = `(interface_id, slot)`.
- An adapter receives the provider object handle as its first argument.
- `resolve()` / `bind()` is the only lookup; after that a call is a native indirect call.
- The provider type is never modified: a plain C++ `struct`, Rust type, or Zig type can implement the contract.

Use it for cross-DLL, cross-language, or plugin polymorphism. Skip it when a single C++ type hierarchy in one toolchain is enough; virtual functions are simpler and faster to adopt.

## 5. ABIX-STD

| Item         | Detail                                                                                                                        |
| ------------ | ----------------------------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/STD/Span.h`, `String.h`, `Optional.h`, `Result.h`, `OwnedSpan.h`, `OwnedString.h`, `Callback.h`, `Layout.h` |
| Namespace    | `abix_std` (types), C ABI spellings in the headers                                                                            |
| Key types    | `abix_span<T>`, `abix_str*`, `abix_optional<T>`, `abix_result<T,E>`, `abix_callback`, owned string/span views                 |
| Dependencies | C/C++ standard headers plus `Interface/OwnerLeaseABI.h` for owned views; no JSON, HTTP, RPC, or serialization library         |
| Standalone   | Yes, header-only                                                                                                              |
| Owns         | A small standard set of native-boundary data-passing contracts: borrow, own, copy                                             |
| Does not own | A replacement STL, a universal container model, a wire format, or a transport                                                 |
| Docs         | `docs/abix/std.md`, `.agents/ABI-SPEC.md` §9.1                                                                                |

Boundary check: if the producer and consumer already exchange JSON over HTTP (or use gRPC/Protobuf/FlatBuffers), that serialized/transport contract is the boundary. ABIX-STD is not a dependency of that path and does not replace it. ABIX-STD is for a **native in-process ABI call** where both sides agree on a memory view and ownership mode. The two can coexist: JSON/HTTP for network or process transport, ABIX-STD for native calls inside one process.

Rules:

- `borrow` — receiver must not release; producer keeps data alive.
- `owned` — receiver releases through the producer's declared release entry.
- `copy` — independent data from an explicit copy.
- Do not put `std::string` / `std::vector` across a foreign boundary. Map them to `abix_str_*` / `abix_span_*` with AMC `[[adapt]]` / `[[view]]`, or marshal explicitly.
- The v0.4.0 layouts are a breaking boundary; old artifacts/bindings must be regenerated.

Use it when data genuinely crosses a language/toolchain boundary. Inside one C++ toolchain, STL is fine.

## 6. RCU lifecycle

| Item         | Detail                                                                           |
| ------------ | -------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/RCU/RCU.h`, `Domain.h`, `Config.h`, `Deadline.h`               |
| Namespace    | `skl::abix::rcu`                                                                 |
| Key types    | `rcu::Domain`, `rcu::LockGuard`, reader registration, grace-period/wait policies |
| Dependencies | `ABIX::runtime` (`libabix-runtime-rcu`)                                          |
| Standalone   | Runtime component                                                                |
| Owns         | Epoch-based reclamation for read-mostly workloads and safe module unload         |
| Does not own | General-purpose smart pointers or a full hazard-pointer library                  |
| Docs         | `docs/abix/api.md` §4, `docs/benchmark/benchmark.md`                             |

Use it when a module can be unloaded while other threads may still be inside a call. If modules never unload, RCU is unnecessary complexity.

## 7. Binary capability layer

| Item         | Detail                                                                                                   |
| ------------ | -------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/Binary/BinaryImage.h`, `ELF.h`, `MachO.h`, `PE.h`                                      |
| Namespace    | `skl::abix::binary`                                                                                      |
| Key types    | `BinaryImage`, format/target/section/export/region queries                                               |
| Dependencies | ABIX headers + MICS                                                                                      |
| Standalone   | Yes, header-only capability layer                                                                        |
| Owns         | Format-agnostic inspection of ELF / Mach-O / PE: architecture, sections, exports, metadata-region lookup |
| Does not own | Linker/loader behavior, DWARF parsing, full object-file rewriting                                        |
| Docs         | `docs/architecture/binary-image.md`                                                                      |

Use it for offline inspection or for locating the ABIX metadata region in a compiled binary. For quick ad-hoc inspection, `readelf`/`objdump` may be enough; use this layer when the tool must be portable and integrated.

## 8. Bridge

| Item         | Detail                                                              |
| ------------ | ------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/Bridge/Bridge.h`, `Adapter.h`, `Refl.h`, `MICS.h` |
| Namespace    | `skl::abix::bridge`                                                 |
| Key types    | `bridge::Adapter`, reflection-assisted dynamic invocation helpers   |
| Dependencies | MICS reflection; runtime for some paths                             |
| Standalone   | Partly header-only; check the specific header                       |
| Owns         | Mapping MICS reflection information to ABIX call/adaptation paths   |
| Does not own | The core ABI model or a general-purpose reflection system           |
| Docs         | `docs/abix/api.md` §11                                              |

Use it only when reflection metadata is already part of the design. For a stable typed interface, prefer Interface or DLL binding.

## 9. Error and utilities

| Item         | Detail                                                                                                               |
| ------------ | -------------------------------------------------------------------------------------------------------------------- |
| Headers      | `include/SKL/ABIX/Error/*`, `include/SKL/ABIX/Util/*`                                                                |
| Namespaces   | `skl::abix`, `skl::abix::error`, `skl::abix::util`                                                                   |
| Key types    | `Status`, `StatusOr<T>`, `ErrorCode`, `ErrorDomain`, `LogState`, `LogRecord`, allocator table, atomic wrappers, hash |
| Dependencies | Headers; allocator/log implementations in the runtime libraries                                                      |
| Standalone   | Mostly header-only; some symbols live in the runtime support libraries                                               |
| Owns         | Explicit error/status handling, diagnostics, logging, allocation, hashing, atomics                                   |
| Docs         | `docs/abix/api.md` §12, `docs/development/logging.md`                                                                |

The runtime is built without exceptions/RTTI by default (`ABIX_RUNTIME_NO_EXCEPTIONS`, `ABIX_RUNTIME_NO_RTTI`). Failures are return values, not thrown exceptions. Host code may choose its own policy; ABIX does not force compile flags on consumers.

## 10. AMC toolchain (separate repository)

| Item         | Detail                                                                                    |
| ------------ | ----------------------------------------------------------------------------------------- |
| Repository   | <https://github.com/Sukanle/AMC>                                                          |
| Binaries     | `amc`, `amc-cpp`, `amc-rust`, `amc-zig`, `amc-dump`, `amc-mcp`                            |
| Inputs       | `.abic.toml` build configuration, source or binary                                        |
| Outputs      | `.abix`, `.abix.meta`, generated C++/Rust/Zig/Lua projections, adapters, metadata regions |
| Dependencies | LLVM/Clang for `amc-cpp`; `toml++`; not a runtime dependency of produced binaries         |
| Owns         | Build-time extraction, projection, diff, verify, generate, language providers, MCP        |
| Does not own | Runtime execution, interface dispatch, RCU lifecycle                                      |
| Docs         | `docs/getting-started/getting-started.md`, `docs/abix/abix.md`, AMC docs                  |

AMC adoption is independent of ABIX runtime adoption:

- Runtime-only ABIX: hand-written contracts, no AMC.
- Generate once / vendor output: AMC in CI, runtime-only in day-to-day builds.
- AMC as a build-time dependency: most automated, required for cross-language projection and layout validation.
