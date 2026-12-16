# rcu

A C++23 module library: `import rcu;`.

```toml
[dependencies]
rcu = "0.1.0"
```

```cpp
import std;
import rcu;

int main() {
    std::println("{}", rcu::hello("mcpp"));
}
```

`mcpp test` runs its tests.

`DomainProxy` holds an explicit runtime: `DomainProxy::process()` is the default, and `DomainProxy{runtime}` uses a handle from `abix_runtime_create()`.
