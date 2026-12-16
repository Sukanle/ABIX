# abix.loader

A small C++23 OS-module loader. It is the runtime-independent layer behind `dll::Object`: it loads, resolves and closes a module but does not promise reload safety and does not touch the RCU allocator, hash index or ABIX tables.

```cpp
import skl.abix.loader;

auto module = skl::abix::loader::Module::open("libplugin.so");
if (module) {
    void *add = module->symbol("add");
    module->close();
}
```

`Module` is move-only and RAII: the destructor releases the OS reference. A moved-from module is closed/empty. `Options` carries the OS flags (`lazy` / `global` / `nodelete`); `AllocatorOps` can inject the allocation used for the diagnostic path copy and the Windows UTF-16 conversion buffer.

The C ABI projection is `abix.loader-capi` (`#include <SKL/ABIX/CABI/Loader.h>`). The C++ package deliberately depends on `abix.utils-core`, not `abix.utils`/`abix.state`, so a loader-only consumer does not link the process runtime.

For an image that is not a standard OS module, inject an `abix_loader_backend`; for an image without a platform symbol table, inject an `abix_symbol_resolver`. Both are registered through `abix_loader_registry_*`.
