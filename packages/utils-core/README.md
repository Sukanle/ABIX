# abix.utils-core

Stateless utility primitives: atomics, hashing, logging and synchronization.

This package deliberately has no dependency on the allocator or on any process-wide state, so `abix.state` can depend on it without a cycle.

```toml
[dependencies]
abix.utils-core = { path = "../utils-core" }
```

`abix.utils` re-exports this module together with `mem` and `owned_text`, so most consumers keep importing `skl.abix.utils`. State owners that must not pull the allocator can import `skl.abix.utils.core` directly.
