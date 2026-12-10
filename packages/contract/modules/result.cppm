export module skl.abix.contract.result;
import std.compat;
import skl.abix.runtime;

export {
    namespace skl::abix::contract {

    // The lookup result is owned by the runtime layer; the contract layer keeps the
    // historical spelling as an alias.
    using LookupResult = ::skl::abix::runtime::LookupResult;

    }   // namespace skl::abix::contract
}
