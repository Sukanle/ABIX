# Cross-compiler C ABI acceptance matrix

This directory is the acceptance gate for ABIX's **binary** boundary. It does not run the behaviour suite; it answers one question:

> Can a host built by toolchain H use a provider built by toolchain P while both call a `libabix-runtime` built by toolchain R, without rebuilding anything?

Only the C ABI surface is exercised: `abix_runtime_*`, `abix_allocator_*`, `abix_owner_handle`, the module manifest, the interface adapter table and the provider's own inline `rcu::Domain` entry. No C++ type is exchanged.

## Run

```sh
python3 test/cross_compiler/run_matrix.py --root .
```

Useful options:

```sh
# choose the drivers
python3 test/cross_compiler/run_matrix.py --gcc g++-14 --clang clang++-22

# clang -stdlib=libc++ is added automatically when it links
python3 test/cross_compiler/run_matrix.py --clang clang++-22

# keep the nested build trees
python3 test/cross_compiler/run_matrix.py --reuse

# machine-readable report
python3 test/cross_compiler/run_matrix.py --json build/cross-compiler.json
```

The script configures and builds `build/cross-compiler/<toolchain>` once per toolchain with `ABIX_BUILD_CROSS_COMPILER_FIXTURE=ON`, then runs every `(host, runtime, provider)` combination. The host is started with the requested runtime's `lib` directory on the loader path; the host prints `RUNTIME_LIB` and the runner rejects a row when the loader silently picked another build.

From an existing build tree:

```sh
cmake --build build/Release --target abix-cross-compiler-matrix
```

## Fixture

| File            | Built by        | Purpose                                                                                                                                           |
| --------------- | --------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| `provider.cpp`  | toolchain P     | exports `abix_module_query_v1`, `abix_cross_instance`, `abix_cross_probe_v1`; enters the process Domain, allocates through `abix_allocator_alloc` |
| `host.cpp`      | toolchain H     | loads P's DSO, compares runtime/layout facts, validates the manifest, calls the adapter, frees the provider's allocation                          |
| `c_consumer.c`  | toolchain H (C) | includes `CAPI.h`, proves the C ABI umbrella is valid C, reads a provider's manifest and calls the adapter                                        |
| `cross_probe.h` | —               | the only shared record; plain C                                                                                                                   |

## Coverage and current result

Measured on Linux x86-64, GCC 16.2.1 / Clang 23.1.5, with both libstdc++ and libc++ (27 combinations):

| host         | runtime      | provider     |
| ------------ | ------------ | ------------ |
| gcc          | gcc          | gcc          |
| ...          | ...          | ...          |
| clang-libcxx | clang-libcxx | clang-libcxx |

All 27 `(host, runtime, provider)` combinations pass with 44 checks each, and all 9 `(C consumer, provider)` combinations pass. The important rows are the mixed ones:

- a GCC-built host driving a libc++-built `libabix-runtime`;
- a libc++-built host driving a libstdc++-built `libabix-runtime`;
- a libc++-built provider's inline `Domain`/allocator calls landing in a libstdc++-built runtime, and the reverse.

This establishes that the current C ABI surface (runtime, `abix_domain_api`, allocator, owner/lease, manifest, raw adapter, struct return) is compatible across GCC and Clang with either standard library. It also means the inline `Domain` layout is identical enough for the exercised paths on these toolchains. It does **not** turn `Domain` into a C ABI guarantee: a pass is an empirical result for this platform and these compilers, not a contract.

## Explicitly out of scope

- Windows. MSVC and MinGW are not one C ABI (calling conventions, name decoration, `long double`, aggregate return), so "cross-compiler" there needs its own matrix and a clang-cl/MSVC-compatible subset.
- `ModuleControl` / `ModuleTable` and the lease state machine. They are host-local objects and are not exchanged with a provider; the libc++ dimension therefore does not exercise `std::mutex` across images.
- The typed `Interface` proxy templates beyond the raw adapter call, the `.abix` wire format/CLE, exceptions and RTTI (both disabled in this build).

## Next

The matrix is the baseline, not the fix. The remaining cross-image C++ boundary is `rcu::Domain`: `abix_runtime_domain()` returns `void*`, but the header casts it to `Domain*` and runs inline methods against the library's object. The current matrix pins `sizeof`/`alignof(Domain)` and `sizeof(LockGuard)` and they match across GCC/Clang/libstdc++/libc++.

`abix_domain_api` now exists as the opt-in C table (`ABIX_PORTABLE_DOMAIN`). Measured on this host, the raw table bracket is 5.49 ns versus 4.73 ns inline, but routing the complete `Function::call` path through it moves `BM_ABIX_Call` from 5.11 ns to 9.05 ns (+77%). The per-call cache lookup and the two indirect calls cost more than the bracket alone, so the option stays off by default. The next step is either to cache the table/handle in the call handle (and re-measure) or to keep the inline path and extend the layout probe to every field.
