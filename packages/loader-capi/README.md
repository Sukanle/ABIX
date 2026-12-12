# abix.loader-capi

The 0.7.0 loader C ABI. Link `libloader-capi`; the C++ RAII wrapper (`skl.abix.loader::Module`) stays in `abix.loader`.

The package is deliberately independent of `libstate` / `libruntime-capi`: a consumer that only wants `dlopen` / `dlsym` does not inherit the RCU allocator or the hash-index pool.

```toml
[dependencies]
abix.loader-capi = { path = "../loader-capi" }
```

```c
#include <SKL/ABIX/CABI/Loader.h>

abix_module *module = NULL;
abix_status status = abix_module_open("libplugin.so", NULL, &module);
if (status == ABIX_SUCCESS) {
    int (*add)(int, int) = (int (*)(int, int))abix_module_symbol(module, "add");
    if (add != NULL) add(2, 3);
    abix_module_close(module);
}
```

## Surface

- `abix_module_open` / `abix_module_symbol` / `abix_module_close` — the built-in OS loader.
- `abix_loader_backend` — third-party `bytes -> image` injection point.
- `abix_symbol_resolver` — third-party `image -> symbol` injection point.
- `abix_integrity_provider` — detached digest/signature verification.
- `abix_loader_registry_*` — `loader_id -> backend / resolver / integrity`. `loader_id == 0` is the built-in OS loader and is not registerable.

`ABIX_LOADER_API_VERSION` is the entry-point contract; `ABIX_LOADER_BACKEND_VERSION`, `ABIX_SYMBOL_RESOLVER_VERSION`, `ABIX_INTEGRITY_PROVIDER_VERSION` and `ABIX_LOADER_REGISTRY_VERSION` version the injected records. A mismatched `abi_version` or a too-small `struct_size` fails closed with `ABIX_ERROR_LOADER_ABI_MISMATCH`.

The library exports only `abix_module_*` and `abix_loader_*`. `scripts/check_abi_surfaces.py` enforces that split and that the library can be `dlopen`ed with `RTLD_NOW` without linking the runtime.
