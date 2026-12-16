export module skl.abix.runtime.capi.types:lookup;
import std.compat;

export {
    namespace skl::abix::runtime {

    enum class LookupResult : uint8_t {
        OK = 0,
        NOT_FOUND = 1,
        SIG_MISMATCH = 2,
        VERSION_MISMATCH = 3,
        BAD_TABLE = 4,
    };

    }   // namespace skl::abix::runtime
}
