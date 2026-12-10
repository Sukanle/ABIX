# DLL

A C++23 module library: `import DLL;`.

```toml
[dependencies]
DLL = "0.1.0"
```

```cpp
import std;
import DLL;

int main() {
    std::println("{}", DLL::hello("mcpp"));
}
```

`mcpp test` runs its tests.
