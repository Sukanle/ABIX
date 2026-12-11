# abix.proxy

The stateless C++ projection layer. Everything here is compiled by the consumer's toolchain and owns no process-wide state; stateful operations go through the C ABI.

## Contents

- `contract::View` / `NullContract` / `LookupResult` (moved from `abix.contract`)
- `poly::InterfaceId` / `InterfaceCatalog` / `InterfaceRef` / `InterfaceProxy` (moved from `abix.interface`)
- `DomainProxy` / `DomainGuard` for the explicit RCU environment
- `find_expected`, a value-based `View` lookup

`abix.interface` re-exports this module for compatibility. The old `abix.contract` package has been removed; its tests now live in `packages/proxy/tests`.

```cpp
import skl.abix.proxy;

auto handle = skl::abix::proxy::DomainProxy::process();
skl::abix::proxy::DomainGuard guard(handle);

auto index = skl::abix::proxy::find_expected(view, "add", sig, version);
if (index) use(*index);
```

The out-parameter `View::find` remains the ABI-stable hot path; `find_expected` is additive. No header-only variant is provided.
