# abix.runtime-capi

The compiled runtime lookup layer: hash-index build/lookup and the process-wide slot pool. `libruntime-capi` exports only `abix_hash_index_*`, `abix_lookup_*`, `abix_search_abi_version` and `abix_runtime_slot_pool`.

`abix.runtime` keeps the C++ `Table` / `Entry` / `HashIndex` / `SlotPool` types and inline wrappers. The type layout is shared through `skl.abix.runtime.types`; the C ABI library carries a private copy of the same layout so it does not depend back on the C++ projection.

Build with `mcpp build -p abix.runtime-capi`. `scripts/check_abi_surfaces.py` verifies the C ABI surface and standalone loading.
