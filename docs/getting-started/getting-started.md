# Getting Started

<p align="center">
  <a href="getting-started_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [1. Requirements](#1-requirements)
- [2. Build](#2-build)
- [3. Describe an ABI](#3-describe-an-abi)
- [4. Inspect and query](#4-inspect-and-query)
- [5. Compare and verify](#5-compare-and-verify)
- [6. Generate](#6-generate)
- [7. Metadata Region and symbol server](#7-metadata-region-and-symbol-server)
- [8. AI agent integration](#8-ai-agent-integration)
- [Next steps](#next-steps)

</details>

This walkthrough builds ABIX, produces an `.abix` artifact from a small C++ ABI, and shows the core operations: inspect, query, diff, verify and generate.

> ABIX is under active development; commands shown here match the current CLI.

## 1. Requirements

> **Platform support:** Linux, macOS and Windows are supported; Windows builds use the MSYS2 UCRT64 toolchain (GCC or Clang). See [`../../CONTRIBUTING.md`](../../CONTRIBUTING.md#windows-msys2-ucrt64).

- C++17 or later
- CMake 3.20+
- LLVM / Clang tooling only if you also build AMC (its C++ frontend links `clang-cpp`)
- a native toolchain (gcc/clang, GNU or Ninja)

Optional but used by parts of the toolchain and tests:

- Lua 5.4 — builds the experimental Aue boundary layer in the AMC repository
- `readelf`, `strip`, `lldb`, `clang++` — used by integration tests

## 2. Build

```bash
git clone <repository>
cd ABIX
cmake -B build/Release -DCMAKE_BUILD_TYPE=Release -G Ninja -S .
cmake --build build/Release --parallel
```

ABIX builds the runtime headers, the `libabix-runtime-*` state-owner support libraries, and the tests. AMC is a separate repository; its artifacts land in the AMC build's `bin/` directory:

| Tool               | Purpose                                                                                         |
| ------------------ | ----------------------------------------------------------------------------------------------- |
| `amc`              | ABI toolchain driver (build / inspect / query / verify / generate / metadata / publish / fetch) |
| `amc-cpp`          | C++ frontend/backend provider (JSON-lines IPC)                                                  |
| `amc-rust`         | Rust frontend/backend provider (JSON-lines IPC); no Clang/LLVM dependency                       |
| `amc-dump`         | raw `.abix` dump (text / JSON)                                                                  |
| `amc-mcp`          | MCP server exposing ABIX tools to AI agents                                                     |
| `abix-conformance` | Aue L0/L1 differential runner in the standalone AMC build (when Lua is present)                 |

Run the test suite:

```bash
ctest --test-dir build/Release --output-on-failure
```

## 3. Describe an ABI

AMC is a separate repository: <https://github.com/Sukanle/AMC>. Build and install it there; the commands below assume `amc` is on `PATH`.

ABI extraction is driven by an `.abic.toml` configuration. A minimal example:

```toml
[package]
name = "math_api"
version = "1.0"

[[import]]
language = "cpp"
flags = ["-std=c++17"]
files = ["math_api.hpp"]
symbols = ["math::add", "math::Point"]

[[export]]
output = "build/math_api.abix"
```

```cpp
// math_api.hpp
namespace math {
struct Point { int x; int y; };
int add(int a, int b);
}
```

Build the metadata:

```bash
amc build -c math_api.abic.toml -B build
# -> build/build/math_api.abix
# -> build/build/math_api.abix.meta
```

See [`abic.md`](https://github.com/Sukanle/AMC/blob/main/docs/abic/abic.md) for the full configuration reference.

## 4. Inspect and query

```bash
# one-line summary
amc inspect build/build/math_api.abix

# a single type, with its physical layout
amc query build/build/math_api.abix --type math::Point --layout

# a function signature
amc query build/build/math_api.abix --function math::add --format json

# an LLM-friendly ABI context (dense, index-addressable)
amc context build/build/math_api.abix --format llm
```

Every consumer also accepts a compiled binary: the generated C++ header embeds the ABI as an `.abix.metadata` section, so `amc inspect libfoo.so` works without the sidecar `.abix`:

```bash
amc query libfoo.so --type math::Point --layout
```

## 5. Compare and verify

```bash
# compare two artifacts (source -> target)
amc diff v1.abix v2.abix

# exit 1 when incompatible
amc compatibility v1.abix v2.abix

# verify that current sources still match the frozen contract
amc verify -c math_api.abic.toml -B build

# editor-consumable diagnostics
amc verify v1.abix v2.abix --format diagnostics
```

`amc verify` treats any difference — including added types or functions — as drift, because widening the ABI surface must be an explicit decision.

## 6. Generate

```bash
# native C++17 projection (descriptors for runtime::TypeRegistry)
amc generate build/build/math_api.abix -l cpp -o generated.hpp

# Aue (Lua) boundary contract
amc generate build/build/math_api.abix -l lua -o aue_contract.hpp
```

## 7. Metadata Region and symbol server

```bash
# emit and verify the self-describing Metadata Region
amc metadata build/build/math_api.abix -o math_api.abixmeta
amc metadata --verify math_api.abixmeta

# scan the region embedded in a compiled binary
amc metadata --from-elf libfoo.so --format json

# local symbol server keyed by ELF GNU BuildID
amc publish libfoo.so --root ~/.abix/symbols
amc fetch libfoo.so -o libfoo.abixmeta
```

## 8. AI agent integration

```bash
# start the MCP server over stdio
amc-mcp build/build/math_api.abix

# or drive it from a script
python3 path/to/AMC/tests/cli/mcp_compat_test.py --host host.abix --plugin plugin.abix \
        --amc-mcp amc-mcp
```

See the AMC repository's [`MCP.md`](https://github.com/Sukanle/AMC/blob/main/docs/ai/MCP.md) for the tool catalogue.

## Next steps

- [`abix.md`](../abix/abix.md) — the `.abix` artifact format
- [`compatibility.md`](../architecture/compatibility.md) — ABI identity and compatibility
- [`amc.md`](https://github.com/Sukanle/AMC/blob/main/docs/amc/amc.md) — the AMC toolchain
- [`architecture.md`](../architecture/architecture.md) — how the pieces fit together
- [`design-notes.md`](../development/design-notes.md) — design principles and history
- [`bootstrap.md`](bootstrap.md) — bootstrap model and milestones
