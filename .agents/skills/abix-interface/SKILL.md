---
name: abix-interface
description: Use when evaluating or adopting the ABIX Interface layer as a standalone non-intrusive polymorphism or native plugin contract, with or without AMC. Covers standalone modes, contract design, minimal code, discovery/lease/owner semantics, migration patterns, and pitfalls.
---

# ABIX Interface — Standalone Adoption

## Objective

Decide whether the ABIX Interface layer fits a boundary, then adopt it with the **smallest scope**:

- in-process, header-only polymorphism; or
- shared-library discovery with manifests, leases, and ownership; or
- AMC-generated contracts and cross-language projections.

Interface is a layer of ABIX, not of a compiler's object model. It can be used without AMC and, for the in-process path, without linking the ABIX runtime libraries.

## 1. What it is

Interface defines a **cross-language interface contract** and a **method-dispatch mechanism**:

- **Interface identity** — `InterfaceId`, a content hash over the interface name, version, and ordered method signatures.
- **Method identity** — `(interface_id, slot)`; the method signature is verified independently at bind time.
- **Implementation binding** — a provider adapter receives the provider's object handle as its first argument. The binding names the adapter by signature, never a vtable slot.
- **Resolution** — `resolve()` / `bind()` is the only lookup; after that, a call is a native indirect call.
- **Discovery and lifetime** — a module manifest exposes implementations; leases keep a module loaded; the Owner ABI defines borrow/own/copy.

It is **not** a vtable standard, a C++ inheritance replacement, COM, RPC, a universal object model, or a security boundary. `InterfaceId` never participates in `TypeID` / `LayoutHash` / `ABIHash`.

## 2. Standalone modes

| Mode                        | Scope                           | Headers                                                                   | Links                                      | AMC                                        | Use when                                                                                                  |
| --------------------------- | ------------------------------- | ------------------------------------------------------------------------- | ------------------------------------------ | ------------------------------------------ | --------------------------------------------------------------------------------------------------------- |
| A. In-process, header-only  | One process, registry + proxies | `Contract.h`, `Catalog.h`, `Ref.h`, `Proxy.h`, optionally `Declaration.h` | MICS headers only; no ABIX runtime library | Not required                               | Replace/extend virtual dispatch inside one toolchain; heterogeneous collections; a first proof of concept |
| B. Shared-library discovery | DLL plugin boundary             | A + `Module.h`, `ModuleCatalog.h`, `Lease.h`, `Owner.h`, `Discovery.h`    | `ABIX::runtime` (allocator/RCU/pool)       | Not required if manifests are hand-written | Native plugins, multiple implementations, versions, safe unload, creator-owned objects                    |
| C. AMC-generated            | A or B with generated contracts | Generated headers + runtime                                               | `ABIX::runtime`                            | Required at build time                     | Complex signatures, pointers, cross-language projections, layout validation                               |
| D. Cross-language           | C + foreign consumers           | C + ABIX-STD                                                              | `ABIX::runtime`                            | Required                                   | Rust/Zig/Lua consumers; boundary types; no STL across the boundary                                        |

Important include nuance: `Interface/Interface.h` is the umbrella and pulls `Discovery.h` (which pulls `DLL/Object.h` and `Runtime/ModuleId.h`). For a strict in-process, no-runtime integration, include the individual contract headers instead of the umbrella. The umbrella is convenient when you already link `ABIX::runtime`.

CMake, runtime-linked path:

```cmake
find_package(ABIX 0.5 CONFIG REQUIRED COMPONENTS runtime)
target_link_libraries(app PRIVATE ABIX::runtime)
```

CMake, header-only in-process path (if you vendor/install headers and MICS separately):

```cmake
target_include_directories(app PRIVATE
    /path/to/ABIX/include
    /path/to/MICS/include)
```

The runtime is built without exceptions/RTTI by default, but the Interface contract headers do not force compile flags on the consumer.

## 3. Contract design rules

1. **Name and version the contract.** `InterfaceId` includes the name, version, and ordered signatures. A breaking change is a new version, not a silent edit.
2. **Slots are append-only.** Never renumber or reuse a slot. Add new methods at the end; a removed/changed method needs a new interface version.
3. **Hash signatures, not source spellings.** Method signatures use `TypeID`s, not C++ type names. For simple primitive contracts, `canonical_type_id("prim:i32")` is reproducible; for pointers, records, templates, or overloads, use AMC's generated `signatures` array instead of guessing.
4. **Adapters take the object handle first.** The provider's concrete type is unchanged; a free function casts the handle and implements the operation. The consumer passes `ref.object()` / the proxy's cached object.
5. **Verify at bind time.** `UniqueInterfaceProxy::bind` checks every non-zero `Traits::signatures` entry and discards the signatures after binding. A raw `InterfaceRef::resolve` does not verify; use `verify()` or the typed proxy/binding when the contract must be checked.
6. **Use the Owner ABI for object lifetime.** `borrowed` / `owned` / `copied` are the only modes. An owned/copied handle is released through the creator's destroy entry; the consumer never `free()`s or `delete`s it.
7. **Hold a lease for module-backed objects and calls.** A cached binding is valid only while the module stays loaded. `BoundInterface` / Owner `guard` acquire a lease; do not unload while a binding or owned object is alive.
8. **Populate catalogs before concurrent reads.** `InterfaceCatalog` is not internally synchronized. Serialize `add()`; concurrent `find()` is safe once the catalog is no longer mutated. Use `ModuleCatalog` for runtime provider registration.
9. **Size capacities deliberately.** Catalogs, refs, proxies, and slot tables are fixed-capacity. Choose capacities from the real plugin/method count; do not rely on unbounded growth.
10. **Do not pass STL across a foreign boundary.** Inside one C++ toolchain, Interface can be a vtable replacement and STL types are allowed. Across a plugin/foreign-language/foreign-toolchain boundary, use ABIX-STD (`StringView`, `SequenceView<T>`, `Opaque<T>`) or explicit marshalling.
11. **Treat the signature hash as drift detection.** It catches stale generated code, a wrong adapter table, or a version mix-up. It is not proof against a malicious provider or a hash collision.

## 4. Minimal in-process example

```cpp
#include "SKL/ABIX/Interface/Contract.h"
#include "SKL/ABIX/Interface/Catalog.h"
#include "SKL/ABIX/Interface/Proxy.h"

using namespace skl::abix::poly;
using skl::abix::model::TypeId;

constexpr TypeId i32 = skl::abix::model::canonical_type_id("prim:i32");
constexpr auto area_sig = method_signature("area", i32, nullptr, 0);

struct ShapeTraits {
    static constexpr skl::mics::util::array signatures = {area_sig};
    static constexpr InterfaceId id = interface_id("Shape", 1, signatures);
    static constexpr uint32_t version = 1;
    struct alignas(8) Slots {
        uint32_t area;
    };
    alignas(8) static constexpr Slots slots =
        skl::mics::util::make_iota<Slots, signatures.size(), 0>();
};

class Shape : public UniqueInterfaceProxy<ShapeTraits> {
    using Base = UniqueInterfaceProxy<ShapeTraits>;
public:
    using Base::Base;
    int area() const noexcept {
        return this->template call<int (*)(const void *)>(ShapeTraits::slots.area);
    }
};

struct Square { int side; };
int square_area(const void *self) {
    return static_cast<const Square *>(self)->side * static_cast<const Square *>(self)->side;
}

int main() {
    constexpr TypeId square_id{0x11, 0x12};
    const InterfaceMethod methods[] = {
        {ShapeTraits::signatures[0], interface_entry(&square_area), 0, 0},
    };

    InterfaceCatalog<4> registry;
    if (registry.add({ShapeTraits::id, square_id, methods, 1, 1, 0}) != InterfaceStatus::ok)
        return 1;

    Square square{3};
    Shape shape(registry, &square, square_id);
    return shape.valid() ? shape.area() : 1;
}
```

The raw path (`InterfaceCatalog` + `InterfaceRef`) is lower-level but does not verify signatures by itself:

```cpp
InterfaceRef<4> ref;
if (ref.resolve(registry, &square, square_id, ShapeTraits::id, 1) != InterfaceStatus::ok) return 1;
const auto area = ref.method<int (*)(const void *)>(0);
int result = area(ref.object());
```

Use the proxy or `bind_interface<Traits>` when the contract must be checked; use `InterfaceRef` when you need diagnostics (`interface_id()`, `version()`, `signature(slot)`) or a raw handle.

## 5. Shared-library discovery sketch

Provider side:

```cpp
const InterfaceMethod methods[] = {
    {area_sig, interface_entry(&square_area), 0, 0},
};
const InterfaceManifestEntry interfaces[] = {
    {ShapeTraits::id, 1, 0, methods, 1, 0},
};
const ModuleManifest manifest = {
    abix_manifest_version, /*module_abi*/ 1, 0, 1, interfaces, 0, 0, nullptr,
};
SKL_ABIX_DEFINE_MODULE_QUERY(&manifest)
```

Consumer side:

```cpp
ModuleControl control;
control.name = "renderer";
control.id = next_module_instance_id();

ModuleCatalog registry;
if (registry.register_module(control, manifest) != ModuleStatus::ok) return 1;

const auto *binding = registry.find_first(ShapeTraits::id, 1);
auto bound = bind_interface<ShapeTraits>(*binding, &object);   // acquires a lease, verifies signatures
if (!bound.valid()) return 1;

const auto area = bound.ref.method<int (*)(const void *)>(ShapeTraits::slots.area);
int result = area(bound.ref.object());

registry.unregister_module(control.id);   // `busy` until the lease releases
```

Use `discover_module()` when loading the library from a path; use `register_module()` when the manifest is already known. `bind_interface_raw()` is the unchecked form; prefer `bind_interface<Traits>`.

## 6. Refactor patterns

| Existing pattern                              | Interface refactor                                                                                                                 |
| --------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| Abstract base class + `override`              | Keep the class; add free-function adapters and a `Traits`/proxy. Consumers bind through the contract; no inheritance is required.  |
| `std::vector<std::unique_ptr<Base>>`          | Store `{void* object, TypeId type}` plus a shared slot table; or bind a proxy per element.                                         |
| `dlsym`/`GetProcAddress` factory              | Export one `abix_module_query_v1` manifest; use `discover_module` + `ModuleCatalog`.                                               |
| Custom plugin refcount                        | Use `ModuleLease` / `BoundInterface`; use Owner ABI for objects that outlive a call.                                               |
| Versioned plugin API with `if (version >= N)` | Register exact interface versions; `version == 0` selects the newest. Append slots instead of branching on version inside methods. |
| C++ exceptions across a plugin boundary       | Return `Status` / `abix_result<T,E>`; ABIX runtime is no-exception by default.                                                     |
| `std::string`/`std::vector` in a plugin API   | Use ABIX-STD views + explicit ownership; do not expose STL layout across toolchains.                                               |

## 7. Alternatives

| Alternative                     | Choose it instead when                                                  |
| ------------------------------- | ----------------------------------------------------------------------- |
| C++ virtual functions           | One compiler/toolchain, no cross-DLL/language boundary; simplicity wins |
| ngcpp/proxy                     | C++20-only facade, no cross-language contract or dynamic discovery      |
| COM                             | You are already in the Windows COM ecosystem and want its runtime model |
| Wasm Component Model            | You need portable, sandboxed components rather than native binaries     |
| gRPC/Protobuf/JSON over HTTP    | The boundary is a network/process transport, not a native call          |
| Custom `dlsym` + function table | The surface is tiny or you must avoid all dependencies                  |

Interface's differentiator is the combination of **stable contract identity + native execution + explicit discovery/lifetime**, not "polymorphism" alone. JSON/HTTP does not replace the in-process native interface; it is a different boundary layer and can coexist with Interface.

## 8. Adoption checklist

- [ ] Boundary inventory: which DLLs/languages/toolchains participate?
- [ ] Interface list: name, version, methods, slots, ownership mode.
- [ ] Identity source: AMC-generated `signatures` or audited hand-written `canonical_type_id` values.
- [ ] Slot policy: append-only, no reuse, version bump for breaks.
- [ ] Adapter ownership: who writes/casts the object handle; no `this` adjustment surprises.
- [ ] Registry population: single-threaded setup or serialized `add()`.
- [ ] Discovery: manifest, `abix_module_query_v1`, `validate_manifest`, `discover_module`.
- [ ] Lifetime: `ModuleLease` / `BoundInterface` / `owner::guard`.
- [ ] Error mapping: `InterfaceStatus` / `ModuleStatus` to the host's error domain.
- [ ] Boundary data: no STL across foreign boundaries; ABIX-STD or marshalling.
- [ ] Tests: happy path, missing interface, version mismatch, signature mismatch, capacity, duplicate registration, unload while busy, double release.
- [ ] Performance: one resolve, no per-call lookup; measure the indirect call.
- [ ] Packaging: headers, MICS, `ABIX::runtime` only when needed.
- [ ] Documentation: contract, versioning policy, ownership rules, failure modes.

## 9. Pitfalls

1. Treating `InterfaceId` as a class name or vtable address.
2. Hand-writing pointer/complex `TypeID`s and getting a signature mismatch.
3. Including the umbrella header for an in-process build and unintentionally pulling the loader/runtime.
4. Reusing or renumbering slots after a release.
5. Forgetting the module lease for a discovered binding or owned object.
6. Deleting a provider object in the consumer instead of using the Owner ABI.
7. Passing `std::string`/`std::vector` across a foreign toolchain boundary.
8. Assuming the signature hash is a security check.
9. Calling `add()` concurrently with `find()`.
10. Choosing a capacity that is too small for the real plugin set, then treating `capacity_exceeded` as a crash.
11. Calling through `InterfaceRef` without verifying the signature when the contract is not trusted.
12. Forgetting that `version == 0` means "newest", not "version zero".

## 10. References

- `docs/abix/interface.md` — full contract, examples, API reference, trust model.
- `docs/abix/without_amc.md` — standalone modes and STL boundary rules.
- `docs/abix/lease.md` — cross-language lease C ABI.
- `docs/abix/std.md` — ABIX-STD boundary types.
- `docs/architecture/compatibility.md` — why interface identity is separate.
- [`references/standalone-modes.md`](references/standalone-modes.md) — include/link matrix.
- [`references/refactor-patterns.md`](references/refactor-patterns.md) — code-oriented migration recipes.
- [`../abix-refactor/SKILL.md`](../abix-refactor/SKILL.md) — project-level migration plan.
