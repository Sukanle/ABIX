#include "SKL/ABIX/Util/Log.h"

#include <catch2/catch_test_macros.hpp>
#include <type_traits>

static_assert(std::is_same_v<skl::abix::util::LogState, skl::abix::util::ThreadSafeLogState>,
    "the convenience LogState is always thread-safe");

TEST_CASE("24.explicit_single_threaded_log_state", "[log][policy]") {
    using namespace skl::abix::util;

    static int calls = 0;
    SingleThreadedLogState state;

    set_log_level(state, LogLevel::Debug);
    set_log_record_sink(state, [](const LogRecord *) { ++calls; });

    log(state, LogLevel::Info, "single-threaded %d", 1);
    ABIX_LOG_INFO_TO(state, "single-threaded macro");
    REQUIRE(calls == 2);

    set_log_level(state, LogLevel::Off);
    log(state, LogLevel::Error, "suppressed");
    REQUIRE(calls == 2);
}
