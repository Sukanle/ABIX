# abix.proxy

Stateless C++ projections for consumers:

- `DomainProxy` / `DomainGuard`: explicit RCU environment handles;
- `find_expected`: value-based `View` lookup, additive to the existing out-parameter `View::find`;
- re-exports of the stateless contract/runtime types used by those projections.

The package is a static module compiled by the consumer. It owns no state and contains no singleton; every stateful operation goes through the C ABI.

```cpp
import skl.abix.proxy;

auto handle = skl::abix::proxy::DomainProxy::process();
skl::abix::proxy::DomainGuard guard(handle);

auto index = skl::abix::proxy::find_expected(view, "add", sig, version);
if (index) use(*index);
```
