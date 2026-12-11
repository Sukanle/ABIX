# abix.rcu-capi

The process-wide RCU domain. `librcu-capi` owns the epoch, reader table, retired lists, module-id counter and the `abix_runtime_*` C ABI; it exports no C++ module symbols.

`abix.rcu` is the stateless C++ projection: `DomainProxy`, `DomainGuard`, `Deadline` and `ReclaimClass` call this library through the versioned C ABI.

Build with `mcpp build -p abix.rcu-capi`. `scripts/check_abi_surfaces.py` verifies that the library exports only `abix_*`.
