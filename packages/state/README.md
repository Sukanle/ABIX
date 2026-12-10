# abix.state

The process-wide state owner. `libstate` is the single definition site for the ABIX allocator table (`abix_allocator_*`), so two DSOs never seal two different allocators.

```toml
[dependencies]
abix.state = { path = "../state" }
```

`abix.utils` depends on this package; `skl.abix.mem` calls the `abix_allocator_*` C functions and leaves the definitions to `libstate`. A host installs its allocator once with `abix_allocator_set()` before creating any ABIX object.

Build the artifact with `mcpp build -p abix.state`. The ABI check (`scripts/check_abi_surfaces.py`) verifies that every allocator symbol is defined only by this library.
