# abix.interface-capi

The compiled C ABI for the Interface lifecycle: catalog, module control, lease and discovery. Link `libinterface-capi`; the C++ forwarding layer stays in `abix.interface` and is not exported from this library.

```toml
[dependencies]
abix.interface-capi = { path = "../interface-capi" }
```

```c
#include <SKL/ABIX/CABI/InterfaceLifecycle.h>

abix_interface_catalog *catalog = abix_interface_catalog_create();
abix_module_control *control = abix_module_control_create();
```

The library exports only `abix_*`; C++ module symbols belong to `abix.interface` (`libinterface`). `scripts/check_abi_surfaces.py` enforces the split.
