# runtime

A C++23 module library: `import runtime;`.

```toml
[dependencies]
runtime = "0.1.0"
```

```cpp
import std;
import runtime;

int main() {
    std::println("{}", runtime::hello("mcpp"));
}
```

`mcpp test` runs its tests.
