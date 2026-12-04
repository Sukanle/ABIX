# AMC Workflow Reference

AMC is a separate repository: <https://github.com/Sukanle/AMC>. Verify the installed CLI with `amc --help` before relying on a flag.

## 1. Input: `.abic.toml`

Minimal shape:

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

Guidance:

- Expose a deliberate public surface, not every internal symbol.
- Keep `files` and `symbols` stable; a baseline is only useful if the input is reproducible.
- Use one artifact per target. ABI widths/formats are resolved for that target.
- For cross-language data, declare `[[adapt]]` / `[[view]]` / `[[instantiate]]` instead of exposing STL layouts.
- For interfaces, use `[[interface]]` / `[[implements]]` and let AMC generate `Traits`, adapters, and signatures.

## 2. Build

```bash
amc build -c math_api.abic.toml -B build
```

Typical outputs:

- `build/build/math_api.abix` — canonical artifact;
- `build/build/math_api.abix.meta` — metadata sidecar, depending on configuration.

If the frontend is `amc-cpp`, AMC needs LLVM/Clang tooling. `amc-rust` is a source-level provider for the Rust FFI subset and does not link Clang/LLVM. `amc-zig` is backend-only.

## 3. Inspect and query

```bash
amc inspect build/build/math_api.abix
amc query build/build/math_api.abix --type math::Point --layout
amc query build/build/math_api.abix --function math::add --format json
amc context build/build/math_api.abix --format llm
```

Every consumer also accepts a compiled binary with an embedded metadata region:

```bash
amc inspect libfoo.so
amc query libfoo.so --type math::Point --layout
```

This works because the generated C++ header embeds the ABI as an `.abix.metadata` section. It is not a substitute for the source artifact when names are stripped; use the archived `.abix`.

## 4. Diff and compatibility

```bash
amc diff v1.abix v2.abix
amc diff v1.abix v2.abix -o compatibility.abix
amc compatibility v1.abix v2.abix
amc-dump diff v1.abix v2.abix
amc-dump diff v1.abix v2.abix --json compatibility.json
```

Classification:

- `identical` — same TypeID and LayoutHash.
- `layout_compatible` — same effective layout.
- `map_compatible` — layout differs but a mapping exists.
- `incompatible` — no safe use without an adapter.

`amc diff` can record compatibility/map records into an artifact; `amc compatibility` returns a status (exit 1 when incompatible). `amc-dump diff` is the inspection counterpart.

## 5. Verify

```bash
amc verify -c math_api.abic.toml -B build
amc verify v1.abix v2.abix --format diagnostics
```

`amc verify` treats any difference as drift, including additions, because widening the ABI surface must be an explicit decision. Use `compatibility` for "is it safe to load?" and `verify` for "did the frozen contract change?".

## 6. Generate

```bash
amc generate build/build/math_api.abix -l cpp -o generated.hpp
amc generate build/build/math_api.abix -l rust -o gen/
amc generate build/build/math_api.abix -l zig  -o gen/
amc generate build/build/math_api.abix -l lua  -o aue_contract.hpp
```

- C++ projection can produce `constexpr` descriptors for `runtime::TypeRegistry`.
- Rust/Zig projections consume the same artifact; use the ABI-normalized primitive identity.
- Lua/Aue is a boundary contract for the experimental Aue layer.
- Generated bindings are target-specific; regenerate per target.

## 7. Metadata region and symbol server

```bash
amc metadata build/build/math_api.abix -o math_api.abixmeta
amc metadata --verify math_api.abixmeta
amc metadata --from-elf libfoo.so --format json
amc publish libfoo.so --root ~/.abix/symbols
amc fetch libfoo.so -o libfoo.abixmeta
```

Modes:

- Debug: readable names embedded in `.abix.names`; larger descriptors.
- RelWithDebInfo: no names in the descriptor; archive the `.abix`.
- Release: no names; archive the `.abix` if diagnosis is needed.

RelWithDebInfo and Release binaries are bit-identical; the difference is the archived artifact.

## 8. MCP / AI integration

```bash
amc-mcp build/build/math_api.abix
```

The MCP server exposes ABIX tools to an agent. It is an AMC component; ABIX itself does not require an MCP server. See the AMC MCP guide for the tool catalogue.

## 9. Troubleshooting

| Symptom                               | Check                                                                               |
| ------------------------------------- | ----------------------------------------------------------------------------------- |
| `amc: command not found`              | AMC is a separate install; build/install it from its repository                     |
| Frontend fails on C++                 | LLVM/Clang tooling and flags; `amc-cpp` availability                                |
| `verify` reports drift on additions   | This is intentional; widening the surface is a decision                             |
| Cross-language signature mismatch     | Regenerate both sides from the same artifact; do not hand-edit TypeIDs              |
| Metadata region not found in a binary | The binary was not built with the generated metadata header, or names were stripped |
| Old `.abix` unreadable                | Format/ABI boundary changed; regenerate artifacts and bindings                      |
| Platform-specific result differs      | One artifact per target; do not compare across targets                              |
