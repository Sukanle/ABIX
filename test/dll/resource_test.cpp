#include "test_common.hpp"

TEST_CASE("4.unique_resource_takeover", "[resource][prompt4]") {
    log_info(
        "Test 4: exclusive resource takeover across DLLs - both dll::UniquePtr / unique_ptr invoke the DLL release "
        "function");
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("resource_dll").c_str()));
    log_info("resource_dll loaded, preparing resource lifecycle tests");

    {
        auto alive = skl::abix::dll::Function<int()>(lib, "get_resource_alive");
        auto create = skl::abix::dll::Function<Resource *(int)>(lib, "create_resource");
        auto destroy = skl::abix::dll::Function<void(Resource *)>(lib, "destroy_resource");
        auto rid = skl::abix::dll::Function<int(Resource *)>(lib, "resource_id");
        auto rpay = skl::abix::dll::Function<int(Resource *, int)>(lib, "resource_payload");
        REQUIRE(create.valid());
        REQUIRE(destroy.valid());

        REQUIRE(*alive.call() == 0);
        log_info("initial alive resource count = %d", *alive.call());

        {
            skl::abix::dll::UniquePtr<Resource> h(*create.call(7), destroy.raw().fn);
            REQUIRE((bool)h);
            REQUIRE(*rid.call(h.get()) == 7);
            REQUIRE(*rpay.call(h.get(), 3) == 3);
            log_info("method A: dll::UniquePtr holds resource id=%d, payload[3]=%d", *rid.call(h.get()),
                *rpay.call(h.get(), 3));
        }
        REQUIRE(*alive.call() == 0);
        log_info("after leaving scope, the DLL destroy_resource was called and the alive count dropped to zero");

        {
            skl::abix::dll::FnDeleter<Resource> dl(destroy.raw().fn);
            ::std::unique_ptr<Resource, skl::abix::dll::FnDeleter<Resource>> up(*create.call(3), dl);
            REQUIRE(*rid.call(up.get()) == 3);
            log_info("method B: unique_ptr<Resource, dll::FnDeleter> holds resource id=%d", *rid.call(up.get()));
        }
        REQUIRE(*alive.call() == 0);
        log_info("unique_ptr called the DLL release function via dll::FnDeleter; the alive count dropped to zero");

        {
            skl::abix::dll::UniquePtr<Resource> h(*create.call(1), destroy.raw().fn);
            REQUIRE(lib.ref_count() >= 1);
            const skl::abix::Status status = lib.unload();
            REQUIRE_FALSE(status);
            REQUIRE(status == skl::abix::dll::CallError::stale_handle);
            REQUIRE(lib.is_loaded());
            log_info("ref-count token: unload() rejected while live handles exist (stale_handle)");
            h.reset();
        }
    }

    REQUIRE(lib.unload());
    REQUIRE(!lib.is_loaded());
    log_info("after all handles were destroyed, unload() succeeded and the module is unloaded");
}

TEST_CASE("5.dll::RefPtr_refcount", "[resource][prompt5]") {
    log_info(
        "Test 5: shared resource (dll::RefPtr non-atomic ref-count) - multiple handles share, released only on last "
        "destruction");
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("resource_dll").c_str()));

    auto alive = skl::abix::dll::Function<int()>(lib, "get_config_alive");
    auto area = skl::abix::dll::Function<int(Config *)>(lib, "config_area");
    auto create_shared =
        skl::abix::dll::Function<skl::abix::dll::RefPtr<Config>(int, int)>(lib, "create_shared_config");
    REQUIRE(create_shared.valid());

    {
        skl::abix::dll::RefPtr<Config> a = *create_shared.call(3, 4);
        REQUIRE(a.use_count() == 1);
        REQUIRE(*area.call(a.get()) == 12);
        log_info("first handle a created, ref-count=1, config_area=%d", *area.call(a.get()));

        skl::abix::dll::RefPtr<Config> b = a;
        REQUIRE(a.use_count() == 2);
        REQUIRE(b.use_count() == 2);
        log_info("after copying b=a ref-count=2");

        skl::abix::dll::RefPtr<Config> c = b;
        REQUIRE(a.use_count() == 3);
        log_info("after copying c=b ref-count=3");
        {
            skl::abix::dll::RefPtr<Config> d = c;
            REQUIRE(a.use_count() == 4);
            log_info("after copying d=c ref-count=4");
        }
        REQUIRE(a.use_count() == 3);
        REQUIRE(*area.call(a.get()) == 12);
        log_info("after d was destroyed ref-count=3, the shared resource is still alive");
    }
    REQUIRE(*alive.call() == 0);
    log_info(
        "all handles destroyed, ref-count dropped to zero, and the DLL release was called last (get_config_alive=0)");
}

TEST_CASE("11.char_string_copy", "[resource][prompt11][charcopy]") {
    log_info(
        "Test 11: character copy resource - strdup_copy allocates in the DLL, the host reads, then the DLL releases");
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("resource_dll").c_str()));

    auto strdup = skl::abix::dll::Function<char *(const char *, int *)>(lib, "strdup_copy");
    auto freed = skl::abix::dll::Function<void(char *)>(lib, "string_destroy");
    REQUIRE(strdup.valid());
    REQUIRE(freed.valid());
    log_info("resolved strdup_copy / string_destroy, starting the character copy test");

    const char *src = "Cross DLL character copy - hello mics table";
    int len = -1;
    char *dst = *strdup.call(src, &len);
    REQUIRE(dst != nullptr);
    REQUIRE(len == static_cast<int>(strlen(src)));
    REQUIRE(strcmp(dst, src) == 0);
    log_info("strdup_copy returned length=%d, content=[%s]", len, dst);

    REQUIRE(dst[len] == '\0');
    log_info(
        "verified the buffer ends with '\\0'; the host did not release it directly (string_destroy will be called)");

    CHECK(freed.call(dst).ok());
    log_info("string_destroy released the DLL-allocated buffer; no cross-CRT heap conflict");
}

TEST_CASE("12.socket_resource_lifecycle", "[resource][prompt12][socket]") {
    log_info(
        "Test 12: Socket resource - simulating network connection open/send/recv/close, verifying resource management "
        "and character transfer");
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(dll_path("resource_dll").c_str()));

    auto alive = skl::abix::dll::Function<int()>(lib, "socket_alive");
    auto open = skl::abix::dll::Function<Socket *(const char *, int)>(lib, "socket_open");
    auto close = skl::abix::dll::Function<void(Socket *)>(lib, "socket_close");
    auto isopen = skl::abix::dll::Function<int(const Socket *)>(lib, "socket_is_open");
    auto fd = skl::abix::dll::Function<int(const Socket *)>(lib, "socket_fd");
    auto send_ = skl::abix::dll::Function<int(Socket *, const char *)>(lib, "socket_send");
    auto recv_ = skl::abix::dll::Function<int(Socket *, char *, int)>(lib, "socket_recv");
    REQUIRE(open.valid());
    REQUIRE(close.valid());
    REQUIRE(send_.valid());
    REQUIRE(recv_.valid());

    REQUIRE(*alive.call() == 0);
    log_info("initial state: socket_alive=0 (no connections yet)");

    {
        skl::abix::dll::UniquePtr<Socket> s(*open.call("127.0.0.1", 8'080), close.raw().fn);
        REQUIRE((bool)s);
        REQUIRE(*isopen.call(s.get()) == 1);
        REQUIRE(*fd.call(s.get()) >= 0);
        REQUIRE(*alive.call() == 1);
        log_info("opened a Socket (fd=%d, http://127.0.0.1:8080), socket_alive=1", *fd.call(s.get()));

        const char *payload = "GET /api HTTP/1.1";
        int n = *send_.call(s.get(), payload);
        REQUIRE(n == static_cast<int>(strlen(payload)));
        log_info("socket_send sent [%s] successfully, returned byte count=%d", payload, n);

        char buf[128];
        memset(buf, 0, sizeof(buf));
        int got = *recv_.call(s.get(), buf, (int)sizeof(buf) - 1);
        REQUIRE(got == static_cast<int>(strlen(payload)));
        REQUIRE(strcmp(buf, payload) == 0);
        log_info("socket_recv read the receive buffer, got [%s] (byte count=%d)", buf, got);
    }
    REQUIRE(*alive.call() == 0);
    log_info("after leaving scope dll::UniquePtr automatically called socket_close, socket_alive=0");
    log_info("Socket resource lifecycle test complete: open -> send -> recv -> close all correct");
}

TEST_CASE("13.cross_crt_msvc_resource", "[cross][prompt13][msvc][resource]") {
#ifdef SKL_ABIX_WINDOWS
    log_info(
        "Test 13: cross-CRT/MSVC resource - MinGW host loads the MSVC(cl.exe)-compiled resource_dll, verifying the "
        "resource lifecycle");
    std::string variant = "./variants/msvc_x64/resource_dll/resource_dll.dll";
    if (!file_exists(variant)) {
        WARN("missing MSVC variant "
             << variant
             << " (please run tools/build_variants.py --with-msvc first), skip cross-CRT resource test");
        return;
    }
    skl::abix::dll::Object lib;
    REQUIRE(lib.load(variant.c_str()));
    log_info("loaded the MSVC-compiled resource_dll (cross-CRT resource lifecycle)");

    {
        auto strdup = skl::abix::dll::Function<char *(const char *, int *)>(lib, "strdup_copy");
        auto freed = skl::abix::dll::Function<void(char *)>(lib, "string_destroy");
        REQUIRE(strdup.valid());
        REQUIRE(freed.valid());
        int len;
        char *s = *strdup.call("Cross DLL character copy - hello mics table", &len);
        REQUIRE(s != nullptr);
        REQUIRE(strcmp(s, "Cross DLL character copy - hello mics table") == 0);
        log_info(" [MSVC] strdup_copy cross-CRT copy of [%s] (%d bytes) succeeded", s, len);
        CHECK(freed.call(s).ok());
        log_info(" [MSVC] string_destroy release succeeded, no heap conflict");
    }

    {
        auto alive = skl::abix::dll::Function<int()>(lib, "get_resource_alive");
        auto create = skl::abix::dll::Function<Resource *(int)>(lib, "create_resource");
        auto destroy = skl::abix::dll::Function<void(Resource *)>(lib, "destroy_resource");
        auto rid = skl::abix::dll::Function<int(Resource *)>(lib, "resource_id");
        REQUIRE(create.valid());
        REQUIRE(destroy.valid());
        REQUIRE(*alive.call() == 0);
        {
            skl::abix::dll::UniquePtr<Resource> h(*create.call(9), destroy.raw().fn);
            REQUIRE(*rid.call(h.get()) == 9);
            REQUIRE(*alive.call() == 1);
        }
        REQUIRE(*alive.call() == 0);
        log_info(" [MSVC] Resource created/released across CRT via dll::UniquePtr, alive count dropped to zero");
    }

    {
        auto alive = skl::abix::dll::Function<int()>(lib, "socket_alive");
        auto open = skl::abix::dll::Function<Socket *(const char *, int)>(lib, "socket_open");
        auto close = skl::abix::dll::Function<void(Socket *)>(lib, "socket_close");
        auto send_ = skl::abix::dll::Function<int(Socket *, const char *)>(lib, "socket_send");
        auto recv_ = skl::abix::dll::Function<int(Socket *, char *, int)>(lib, "socket_recv");
        REQUIRE(open.valid());
        {
            skl::abix::dll::UniquePtr<Socket> s(*open.call("10.0.0.1", 443), close.raw().fn);
            REQUIRE(*alive.call() == 1);
            (void)*send_.call(s.get(), "PING");
            char buf[16];
            memset(buf, 0, sizeof(buf));
            int got = *recv_.call(s.get(), buf, (int)sizeof(buf) - 1);
            REQUIRE(got == static_cast<int>(strlen("PING")));
            REQUIRE(strcmp(buf, "PING") == 0);
        }
        REQUIRE(*alive.call() == 0);
        log_info(" [MSVC] Socket open->send->recv->close across CRT, alive count dropped to zero");
    }

    {
        auto alive = skl::abix::dll::Function<int()>(lib, "get_config_alive");
        auto create = skl::abix::dll::Function<skl::abix::dll::RefPtr<Config>(int, int)>(lib, "create_shared_config");
        auto area = skl::abix::dll::Function<int(Config *)>(lib, "config_area");
        REQUIRE(create.valid());
        {
            skl::abix::dll::RefPtr<Config> a = *create.call(5, 2);
            REQUIRE(*area.call(a.get()) == 10);
            skl::abix::dll::RefPtr<Config> b = a;
            REQUIRE(a.use_count() == 2);
        }
        REQUIRE(*alive.call() == 0);
        log_info(" [MSVC] dll::RefPtr ref-count dropped to zero across CRT and released correctly");
    }
    log_info("MinGW host loaded the MSVC resource_dll; all resource lifecycles are correct across CRT");
#else
    log_info("Operation System is not Windows, skip cross-CRT msvc resource test on this platform");
#endif
}
