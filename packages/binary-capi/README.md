# abix.binary-capi

The compiled C ABI for the ELF / Mach-O / PE parser. Link `libbinary-capi`; the C++ model (`skl.abix.binary`, `BinaryImage`) stays in `abix.binary`.

```toml
[dependencies]
abix.binary-capi = { path = "../binary-capi" }
```

```c
#include <SKL/ABIX/CABI/Binary.h>

abix_binary_parse_result result = abix_binary_parse(data, size);
if (result.image != NULL) {
    const abix_binary_image_info *info = abix_binary_info(result.image);
    abix_binary_free(result.image);
}
```

The library exports only `abix_binary_*`; C++ module symbols belong to `abix.binary` (`libbinary`). `scripts/check_abi_surfaces.py` enforces the split.
