#include "test_common.hpp"

#include <atomic>
#include <thread>

#if !defined(SKL_ABIX_WINDOWS)
#  include <dlfcn.h>
#endif

namespace {

skl::abix::dll::LoadOptions raw_options() {
    skl::abix::dll::LoadOptions options;
    options.mode = skl::abix::dll::LoadMode::raw;
    return options;
}

}   // namespace

TEST_CASE("raw.mode loads a table-less module and resolves C symbols", "[dll][raw]") {
    using namespace skl::abix;
    using dll::CallError;
    using dll::Function;
    using dll::LoadMode;
    using dll::Object;

    Object lib;
    REQUIRE(lib.load(dll_path("raw_dll").c_str(), raw_options()));
    CHECK(lib.is_loaded());
    CHECK(lib.load_mode() == LoadMode::raw);
    CHECK_FALSE(lib.is_degraded());
    CHECK(lib.get_table() == nullptr);

    // The contract path still requires a table, even though the symbol exists.
    Function<int(int, int)> contract;
    CHECK(contract.try_resolve(lib, "raw_add") == CallError::not_loaded);
    CHECK_FALSE(contract.valid());

    auto add = lib.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(add);
    REQUIRE(add->valid());
    int out = 0;
    CHECK(add->call(2, 3).ok());
    CHECK(*add->call(2, 3) == 5);
    CHECK(add->try_call(out, 4, 5) == CallError::none);
    CHECK(out == 9);

    rcu::LockGuard guard(rcu::Domain::instance());
    REQUIRE(guard.valid());
    CHECK(*add->call(guard, 7, 8) == 15);

    auto missing = lib.resolve_raw<int(int, int)>("does_not_exist");
    CHECK_FALSE(missing);
    CHECK(missing.status() == CallError::not_found);

    auto null_name = lib.resolve_raw<int(int, int)>(nullptr);
    CHECK_FALSE(null_name);
    CHECK(null_name.status() == CallError::invalid);
}

TEST_CASE("raw.resolve_raw is available on a contract image", "[dll][raw]") {
    using namespace skl::abix;
    using dll::Object;

    Object lib;
    REQUIRE(lib.load(dll_path("math_dll").c_str()));
    // Contract fixtures only export the fixed discovery getter (the table
    // entries themselves are not dynamic symbols). Raw resolution on a contract
    // image is still allowed; it is just an explicit unsafe entry point.
    auto getter = lib.resolve_raw<const skl::abix::runtime::Table *()>("abi_get_table");
    REQUIRE(getter);
    REQUIRE(getter->valid());
    const auto table = getter->call();
    REQUIRE(table);
    CHECK(*table != nullptr);
    CHECK((*table)->magic == SKL_ABIX_TABLE_MAGIC);
}

TEST_CASE("raw.reload inherits the mode and invalidates old handles", "[dll][raw]") {
    using namespace skl::abix;
    using dll::CallError;
    using dll::LoadMode;
    using dll::Object;

    const std::string path = dll_path("raw_dll");
    Object lib;
    REQUIRE(lib.load(path.c_str(), raw_options()));

    auto old = lib.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(old);

    REQUIRE(lib.reload(path.c_str()));
    CHECK(lib.load_mode() == LoadMode::raw);
    CHECK_FALSE(lib.is_degraded());
    CHECK(lib.get_table() == nullptr);
    CHECK_FALSE(old->valid());
    CHECK(old->call(1, 2).status() == CallError::table_changed);

    auto fresh = lib.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(fresh);
    CHECK(*fresh->call(3, 4) == 7);
}

TEST_CASE("raw.handle pins unload until it is released", "[dll][raw][lifetime]") {
    using namespace skl::abix;
    using dll::CallError;
    using dll::Object;

    Object lib;
    REQUIRE(lib.load(dll_path("raw_dll").c_str(), raw_options()));

    auto handle = lib.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(handle);
    CHECK(lib.unload() == CallError::stale_handle);
    CHECK(lib.is_loaded());
    CHECK(*handle->call(2, 3) == 5);

    handle = {};
    REQUIRE(lib.unload());
    CHECK_FALSE(lib.is_loaded());
}

TEST_CASE("raw.automatic falls back only when the table is absent", "[dll][raw]") {
    using namespace skl::abix;
    using dll::CallError;
    using dll::LoadMode;
    using dll::LoadOptions;
    using dll::Object;

    LoadOptions automatic;
    automatic.mode = LoadMode::automatic;

    Object fallback;
    REQUIRE(fallback.load(dll_path("raw_dll").c_str(), automatic));
    CHECK(fallback.load_mode() == LoadMode::raw);
    CHECK(fallback.is_degraded());
    CHECK(fallback.get_table() == nullptr);
    auto value = fallback.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(value);
    CHECK(*value->call(1, 2) == 3);

    Object contract;
    REQUIRE(contract.load(dll_path("math_dll").c_str(), automatic));
    CHECK(contract.load_mode() == LoadMode::contract);
    CHECK_FALSE(contract.is_degraded());
    CHECK(contract.get_table() != nullptr);

    // contract mode rejects a module without a table; automatic does not turn a
    // malformed table into raw, it fails closed.
    Object strict;
    CHECK_FALSE(strict.load(dll_path("raw_dll").c_str()));
    CHECK_FALSE(strict.is_loaded());

    Object malformed;
    CHECK_FALSE(malformed.load(dll_path("raw_bad_table_dll").c_str(), automatic));
    CHECK_FALSE(malformed.is_loaded());

    // raw skips the getter entirely, so the malformed module is still loadable.
    Object raw;
    REQUIRE(raw.load(dll_path("raw_bad_table_dll").c_str(), raw_options()));
    CHECK(raw.get_table() == nullptr);
    auto bad_value = raw.resolve_raw<int()>("raw_bad_value");
    REQUIRE(bad_value);
    CHECK(*bad_value->call() == 7);
}

TEST_CASE("raw.load options map to the platform loader", "[dll][raw][options]") {
    using namespace skl::abix;
    using dll::LoadOptions;
    using dll::Object;

    const std::string path = dll_path("raw_dll");
    LoadOptions options = raw_options();
    options.lazy = true;
    options.global = true;
    options.nodelete = true;

    Object lib;
    REQUIRE(lib.load(path.c_str(), options));
    REQUIRE(lib.reload(path.c_str()));
    CHECK(lib.load_mode() == dll::LoadMode::raw);

    int (*fn)(int, int) = nullptr;
    {
        auto handle = lib.resolve_raw<int(int, int)>("raw_add");
        REQUIRE(handle);
        fn = handle->raw().fn;
        CHECK(*handle->call(1, 2) == 3);
    }
    REQUIRE(lib.unload());

#if defined(SKL_ABIX_WINDOWS) || defined(RTLD_NODELETE)
    // nodelete promises the image stays mapped. Calling the escaped pointer is
    // still the explicit unsafe path, but the code must remain present.
    CHECK(fn != nullptr);
    CHECK(fn(2, 3) == 5);
#endif
}

TEST_CASE("raw.concurrent reads survive a reload", "[dll][raw][concurrency]") {
    using namespace skl::abix;
    using dll::CallError;
    using dll::Object;

    const std::string path = dll_path("raw_dll");
    Object lib;
    REQUIRE(lib.load(path.c_str(), raw_options()));

    auto handle = lib.resolve_raw<int(int, int)>("raw_add");
    REQUIRE(handle);

    std::atomic<bool> stop{false};
    std::atomic<int> calls{0};
    std::atomic<int> unexpected{0};
    std::thread reader([&]() {
        while (!stop.load(std::memory_order_acquire)) {
            const auto result = handle->call(1, 2);
            if (result.ok()) {
                if (*result == 3) calls.fetch_add(1, std::memory_order_relaxed);
            } else if (result.status() != CallError::table_changed && result.status() != CallError::not_loaded) {
                unexpected.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    // Let the reader observe the pre-reload image at least once; otherwise a
    // fast writer can invalidate the handle before the thread is scheduled.
    for (int spin = 0; spin < 100'000 && calls.load(std::memory_order_relaxed) == 0; ++spin)
        std::this_thread::yield();
    REQUIRE(calls.load() > 0);

    for (int i = 0; i < 5; ++i) {
        REQUIRE(lib.reload(path.c_str()));
        auto fresh = lib.resolve_raw<int(int, int)>("raw_add");
        REQUIRE(fresh);
        CHECK(*fresh->call(2, 2) == 4);
    }

    stop.store(true, std::memory_order_release);
    reader.join();
    CHECK(calls.load() > 0);
    CHECK(unexpected.load() == 0);

    // The reader's captured handle still pins the Control, so unload is refused
    // until every copy is gone.
    handle = {};
    REQUIRE(lib.unload());
}
