# abix.state

The process-wide state owner. `libstate` is the single definition site for:

- the ABIX allocator table (`abix_allocator_*`);
- the RCU domain, reader table, retired lists and module-id counter (`abix_runtime_*`).

```toml
[dependencies]
abix.state = { path = "../state" }
```

`abix.utils` depends on this package for allocation; `abix.rcu` is the stateless C++ handle over the RCU C ABI. The internal RCU engine modules live in this package but are hidden: the shared target exports only `abix_*`.

`abix.utils-core` provides the stateless atomics/sync primitives this package uses, so there is no `utils -> state -> utils` cycle.

Build with `mcpp build -p abix.state`. `scripts/check_abi_surfaces.py` verifies that allocator and RCU symbols are defined only by this library.
