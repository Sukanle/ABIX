# Interface Refactor Patterns

Code-oriented recipes. Each recipe names the smallest change and the failure modes to test.

## 1. Wrap an existing class (no inheritance)

Existing:

```cpp
class Renderer {
public:
    int width() const;
    void resize(int w, int h);
};
```

Contract + adapter:

```cpp
constexpr auto i32 = skl::abix::model::canonical_type_id("prim:i32");
constexpr auto void_id = skl::abix::model::canonical_type_id("prim:void");
constexpr auto width_sig = skl::abix::poly::method_signature("width", i32, nullptr, 0);
constexpr auto resize_params = skl::mics::util::array{i32, i32};
constexpr auto resize_sig = skl::abix::poly::method_signature("resize", void_id, resize_params);

int renderer_width(const void *self) {
    return static_cast<const Renderer *>(self)->width();
}
void renderer_resize(const void *self, int w, int h) {
    const_cast<Renderer *>(static_cast<const Renderer *>(self))->resize(w, h);
}
```

Register:

```cpp
const InterfaceMethod methods[] = {
    {width_sig,  interface_entry(&renderer_width),  0, 0},
    {resize_sig, interface_entry(&renderer_resize), 1, 0},
};
registry.add({RendererTraits::id, renderer_id, methods, 2, 1, 0});
```

Notes:

- Do not change `Renderer`'s layout or add a base class.
- If the method is `const`, the adapter may cast away const; make the contract's mutation semantics explicit.
- If the method returns a reference/pointer, define ownership (borrowed/owned/copied) before exposing it.

## 2. Heterogeneous collection

Existing:

```cpp
std::vector<std::unique_ptr<Shape>> shapes;
```

Interface form:

```cpp
struct Entry {
    void *object;
    skl::abix::model::TypeId type;
};
std::vector<Entry> entries;
```

Then resolve each entry once and cache the adapter. For many objects of the same implementation, build one `InterfaceSlotTable` and use `SharedInterfaceProxy`; for a few objects or per-instance adapter tables, use `UniqueInterfaceProxy`.

Test:

- object lifetime outlives the binding;
- each entry resolves the intended `(type, interface, version)`;
- a missing entry reports `interface_not_found` rather than calling a null adapter.

## 3. Replace a virtual interface incrementally

1. Keep the abstract base class and all existing virtual calls.
2. Add a new Interface contract beside it.
3. Add adapters that call the existing virtual methods.
4. Migrate one consumer to bind the contract.
5. Compare behavior (dual-run or golden tests).
6. Repeat per consumer; remove the base class only when no consumer needs it.

This is a strangler pattern: the old path stays valid until the new one is proven. Do not rewrite the hierarchy first.

## 4. Plugin DLL discovery

Provider:

```cpp
const ModuleManifest manifest = { /* manifest_version, module_abi, flags, ... */ };
SKL_ABIX_DEFINE_MODULE_QUERY(&manifest)
```

The macro defines the one fixed `extern "C"` entry `abix_module_query_v1`; do not also declare it by hand.

Host:

```cpp
dll::Object module;
module.load(path);

ModuleControl control;
control.name = "renderer";
control.id = next_module_instance_id();

ModuleCatalog catalog;
auto discovered = discover_module(module, control, catalog);
if (!discovered.ok()) { /* map ManifestStatus / ModuleStatus */ }

const auto *binding = catalog.find_first(ShapeTraits::id, 1);
auto bound = bind_interface<ShapeTraits>(*binding, object);
```

Failure modes to test:

- library missing / wrong path;
- missing `abix_module_query_v1`;
- unsupported manifest version;
- malformed manifest (null table, duplicate slot, too many interfaces/methods);
- duplicate `(interface_id, version)` in one module;
- version mismatch;
- signature mismatch;
- unload while a lease is held (`busy`);
- reload gives a new `ModuleInstanceId` and old bindings are not reused.

## 5. Versioning

Append-only:

```text
v1 slots: 0 area, 1 perimeter
v2 slots: 0 area, 1 perimeter, 2 bounding_box
```

- Register v1 and v2 as separate interface versions.
- `find(..., version = 0)` selects the newest; an exact version pins a contract.
- Do not change the meaning of an existing slot.
- Do not reuse a removed slot for a different method.
- A breaking change (renamed method, changed parameter type/order) is a new interface version, not a new slot in the same version.

## 6. Owner ABI

Provider:

```cpp
using namespace skl::abix::owner;
handle h = make_owned(new Renderer, &destroy_renderer, control.id);
```

Consumer:

```cpp
skl::abix::owner::guard object = skl::abix::owner::guard::adopt(h, control);
// use object.object() through a binding
// release calls destroy_renderer once, then drops the lease
```

Rules:

- `adopt` for owned/copied handles must receive the creating module's `control` so the module stays loaded.
- `borrow` / `adopt_borrowed` for non-owning references.
- Never `delete` / `free` a provider object in the consumer.
- Moving transfers ownership; releasing twice is a no-op.
- If the module is already draining, adoption fails and the destroy entry is never called.

## 7. STL and foreign boundaries

Allowed:

- provider and consumer are C++, share compiler/standard library/allocator/CRT/exceptions/RTTI settings;
- the contract is not a plugin boundary built by another toolchain;
- both sides accept the STL type's lifetime rules.

Not allowed across a plugin/foreign-language/foreign-toolchain boundary:

- `std::string`, `std::vector`, `std::unique_ptr`, exceptions, RTTI-dependent types.

Use:

- `abix_str_*` / `StringView` for text;
- `abix_span_*` / `SequenceView<T>` for contiguous data;
- `abix_optional<T>` / `abix_result<T,E>` for optional/error values;
- `Opaque<T>` + accessors for containers with a hidden layout;
- explicit copy/marshal when ownership is unclear.

If the boundary is already JSON/HTTP, do not add ABIX-STD to that path. JSON/HTTP is a serialization/transport contract; ABIX-STD is for a native in-process call that needs a shared memory view and ownership semantics. Keep the JSON/HTTP contract, and use Interface only for the native side that actually loads and calls the provider.

## 8. Testing recipe

| Test                              | What it proves                                       |
| --------------------------------- | ---------------------------------------------------- |
| Happy-path call through a proxy   | Registration, resolve, adapter, call                 |
| Missing interface                 | `interface_not_found`                                |
| Version mismatch                  | `version_mismatch`                                   |
| Signature mismatch                | `signature_mismatch`, not a silent call              |
| Duplicate implementation          | `duplicate_implementation`                           |
| Capacity overflow                 | `capacity_exceeded`, no out-of-bounds write          |
| Unload with a live lease          | `busy`, binding remains valid                        |
| Reload                            | New module instance id; old lease/binding not reused |
| Double release                    | No-op, no double destroy                             |
| Concurrent reads after population | No data race                                         |
| Concurrent `add()`                | Caller serializes; document the requirement          |
| Boundary data                     | No STL layout crossing; ownership is explicit        |
| Performance                       | One lookup per bind, not per call                    |

## 9. Rollback

Keep the old interface path behind a compile-time or runtime switch until the new path passes:

- behavior equivalence;
- ABI verification;
- unload/lease stress;
- performance measurement;
- error-path tests.

If the new contract fails, the old path remains available and the new registration can be removed without touching provider layouts.
