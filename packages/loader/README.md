# loader

A C++23 module library: `import loader;`.

```toml
[dependencies]
loader = "0.1.0"
```

```cpp
import std;
import loader;

int main() {
    std::println("{}", loader::hello("mcpp"));
}
```

`mcpp test` runs its tests.
