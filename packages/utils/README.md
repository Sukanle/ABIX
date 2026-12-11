# abix.utils

The allocation-aware utility facade:

- re-exports `abix.utils-core` (atomics, hashing, logging, synchronization);
- provides `skl::abix::mem` over the process-wide `abix_allocator_*` table;
- provides `OwnedText`.

```toml
[dependencies]
abix.utils = { path = "../utils" }
```

`abix.utils` depends on `abix.state` for the allocator and on `abix.utils-core` for the stateless primitives. Import `skl.abix.utils` for the facade, or `skl.abix.utils.core` when the allocator must not be pulled in.
