# metadata

A C++23 module library: `import metadata;`.

```toml
[dependencies]
metadata = "0.1.0"
```

```cpp
import std;
import metadata;

int main() {
    std::println("{}", metadata::hello("mcpp"));
}
```

`mcpp test` runs its tests.

## Lazy descriptor view

`metadata::ModuleView` / `view(module)` exposes the descriptor arrays as `std::span` ranges (`types`, `fields`, `functions`, `parameters`, `symbols`, canonical types/layouts). It is a non-owning, zero-copy view for query/dump paths; it never materialises the table.
