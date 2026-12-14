# ABIX loader boundary and threat model

> Status: ABIX 0.7.0 Phase B. The loader C ABI, custom backends, the built-in `ImageResolver`, metadata transport and the unmap ordering are implemented. Signature verification and AMC artifact fields are Phase C.

## 1. What ABIX guarantees

ABIX defines the trusted boundary between bytes and callable symbols:

```text
artifact bytes -> image -> symbols -> contract
```

It does **not** implement encryption, packing, virtualization, anti-debugging or key management. A third-party loader backend is trusted host code: it runs in the host process with the host's privileges and decrypts the image before ABIX sees a symbol.

The loader stack has four separable layers:

| Layer          | Owner               | Contract                                                        |
| -------------- | ------------------- | --------------------------------------------------------------- |
| Loader backend | third party         | `open -> map -> run_initializers -> publish -> retire -> unmap` |
| Resolver       | ABIX or third party | mapped image -> symbol                                          |
| Contract       | ABIX                | ABIX table / metadata region                                    |
| Lifetime       | ABIX                | RCU grace period, lease, refcount                               |

A missing layer is fail-closed. ABIX never silently falls back to `dlopen` when a custom `loader_id` was selected.

## 2. C ABI records

`SKL/ABIX/CABI/Loader.h` is the stable boundary.

- `abix_module_open/symbol/close` is the built-in OS loader.
- `abix_loader_backend` is the `bytes -> image` injection point.
- `abix_symbol_resolver` is the `image -> symbol` injection point.
- `abix_integrity_provider` is the detached digest/signature hook (Phase C).
- `abix_loader_registry_*` maps `loader_id` to backend / resolver / integrity.

Every injected record carries `abi_version` and `struct_size`. A mismatch fails with `ABIX_ERROR_LOADER_ABI_MISMATCH`; an unregistered id fails with `ABIX_ERROR_LOADER_MISSING`.

### 2.1 Backend call order

```text
open -> map -> run_initializers -> (publish) -> ... -> retire -> unmap
```

- `open` decrypts/unpacks but does not need executable mappings.
- `map` makes the image executable and read-only data available.
- `run_initializers` runs `.init_array` / TLS initialization **once**, before `publish`. A failure is a load failure; no reader observes the image.
- `unmap` runs only after the RCU grace period and must be idempotent.
- `metadata` returns the decrypted raw metadata region, if the backend keeps one. ABIX borrows the pointer until unmap; it does not parse the region.
- `image_view` exposes the mapped image's `base`/`size`. It is required only when the backend provides neither `symbol` nor an `abix_symbol_resolver`; ABIX then uses the built-in `ImageResolver`.
- `artifact_digest` / `image_digest` are optional identity hooks. They are distinct from a signature and from `metadata_id`.

### 2.2 Resolver priority

For a custom backend the order is:

1. a registered `abix_symbol_resolver` (or `LoadOptions::resolver`);
2. the backend's optional `symbol` callback;
3. the built-in `ImageResolver` over `image_view`;
4. otherwise `ABIX_ERROR_RESOLVER_MISSING`.

The built-in OS loader resolves through the platform handle. The paths do not silently cross over: registering a resolver disables `backend->symbol`, and a resolver is never replaced by `dlsym`.

## 3. ImageResolver

`abix.loader` exports `ImageResolver`, a read-only, bounds-checked parser for the three standard containers:

- **ELF**: `PT_DYNAMIC` + `DT_SYMTAB` / `DT_STRTAB` and `DT_HASH` or `DT_GNU_HASH`.
- **PE**: the export directory using RVAs relative to the mapped base.
- **Mach-O**: `LC_SYMTAB` names translated through `LC_SEGMENT` / `_64`.

It never executes image code and never treats a malformed table as a successful lookup. A backend that virtualizes symbols must provide its own resolver instead.

## 4. Unmap ordering

The hard invariant is:

```text
retire(image) -> [RCU grace] -> unmap(image) -> zero
```

- `unmap` must not run inside the writer lock.
- `unmap` must not run before the grace period; a reader inside a section pins the image.
- A custom image must not use `force_unload`: that path bypasses RCU and is only safe for the OS loader's `dlclose`.
- If a backend reuses a pool, pages can be recycled only after the grace period.

Failure paths:

| Failure                  | Behavior                                                    |
| ------------------------ | ----------------------------------------------------------- |
| `open` fails             | nothing published; no grace period                          |
| `map` fails              | `unmap` rolls the image back; no publish                    |
| `run_initializers` fails | image is discarded through `unmap`; no publish              |
| `publish` fails          | the old image stays; the new image follows the discard path |
| `unmap` fails            | diagnostic; the image stays retired, never forced           |

## 5. Metadata transport

| Form                | How                                           | Trade-off                              |
| ------------------- | --------------------------------------------- | -------------------------------------- |
| Embedded plaintext  | region kept as a section                      | verifiable before mapping; leaks names |
| Encrypted + backend | region decrypted and returned by `metadata()` | no leak; verified after decrypt        |
| Sidecar `.abix`     | contract distributed separately               | offline/signable; extra channel        |

`dll::Object::metadata()` exposes the current image's borrowed region. The view is valid until the next load/reload/unload. AMC materializes descriptors; ABIX does not parse the region in the loader path.

A missing region is not silently accepted as a valid contract: a contract gate that needs `metadata_id` must report `ABIX_ERROR_METADATA_UNAVAILABLE`.

### 5.1 Plugin policy (V7-15)

`amc build` writes the optional `PLUGIN_POLICY` section (section id 36, record size 60, encoding version 1) into `.abix` and mirrors it in `.abix.meta`. `abix.plugin` reads it before loading:

- `read_plugin_policy` / `read_plugin_policy_file` validate the `.abix` container directory and decode `tier`, `host`, `loader`, `metadata_transport`, `image_layout` and the optional `host_build_id`.
- `read_plugin_policy_text` / `read_plugin_policy_meta_file` provide the narrow `[plugin]` `.abix.meta` fallback with the same fail-closed rules.
- A leaf artifact without the section is valid (`present == false`). Malformed directories, duplicate sections, unknown required sections, unknown policy versions/enums and out-of-range names fail closed.
- `loader` names map to the host registry's `uint32_t` id through `abix_loader_id_from_name` / `loader::id_from_name` (FNV-1a 32; empty, `builtin`, `os`, `dlopen` map to 0; a zero digest is remapped to 1).
- The policy is distribution metadata, not an ABI fact: it never enters the `ABIHash`.

## 6. Threat model

- The loader backend is **trusted host code**. It can read plaintext and modify memory. It must not be shipped inside the module it loads: a malicious module must not gain execution before verification.
- ABIX holds no keys and implements no KMS, certificate chain or revocation.
- Hash is not a MAC and not a signature. `artifact_digest` / `image_digest` identify bytes; authenticity requires `verify(artifact_digest, signature)`. Verification must happen before `open`: `dll::LoadOptions` carries the detached envelope as `signature` / `signature_size`, and `Object::load` calls `artifact_digest` then `verify` before the backend or OS loader sees the path. A failed digest or signature returns `INTEGRITY_FAILED` and never reaches `open`.
- Full-package encryption cannot verify contract identity before mapping. The two supported orders are:
  - plaintext signature header: verify -> decrypt -> metadata -> map;
  - no plaintext header: decrypt -> metadata -> map, with security delegated to the trusted backend.
- ABIX provides no sandbox, DRM, anti-cheat, anti-debug or obfuscation. Those are explicitly out of scope; encryption is not isolation.

## 7. What must not be claimed

- "Encrypted" does not mean "authenticated".
- "Hash verified" does not mean "signed".
- "Custom backend" does not mean "sandboxed".
- "Loader failed" does not mean "ABIX fell back to `dlopen`"; it does not.

## 8. Related documents

- `memory/plan-v0.7.0.md` — Phases A/B/C/D and task IDs.
- `docs/abix/api.md` — `dll::Object` / `Function` API.
- `docs/architecture/binary-image.md` — offline Metadata Region location.
- `docs/abix/lease.md` — lease and lifetime contract.
