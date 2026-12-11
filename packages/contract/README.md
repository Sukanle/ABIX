# abix.contract

Compatibility facade for the stateless contract layer. The implementation now lives in `abix.proxy`: `View`, `NullContract`, `LookupResult`, the interface contract/catalog/ref/proxy types and the value-based `find_expected`.

```cpp
import skl.abix.contract;   // re-exports skl.abix.proxy
```

New code may import `skl.abix.proxy` directly. Keeping this package means existing consumers and the umbrella module keep the `skl.abix.contract` spelling.
