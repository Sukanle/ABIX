/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

import std.compat;

import skl.abix.dll;
import skl.abix.error;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;
using abix::test::file_exists;

using skl::abix::Status;
using skl::abix::dll::CallError;
using skl::abix::dll::FnDeleter;
using skl::abix::dll::Function;
using skl::abix::dll::Object;
using skl::abix::dll::RefPtr;
using skl::abix::dll::UniquePtr;

UTest case_1{"4.unique_resource_takeover", tag{"[resource][prompt4]"}, [] {
                 Object lib;
                 expect(fatal(static_cast<bool>(lib.load(dll_path("resource_dll").c_str()))));

                 {
                     auto alive = Function<int()>(lib, "get_resource_alive");
                     auto create = Function<Resource *(int)>(lib, "create_resource");
                     auto destroy = Function<void(Resource *)>(lib, "destroy_resource");
                     auto rid = Function<int(Resource *)>(lib, "resource_id");
                     auto rpay = Function<int(Resource *, int)>(lib, "resource_payload");
                     expect(fatal(static_cast<bool>(create.valid())));
                     expect(fatal(static_cast<bool>(destroy.valid())));

                     expect(fatal(static_cast<bool>(*alive.call() == 0)));

                     {
                         UniquePtr<Resource> h(*create.call(7), destroy.raw().fn);
                         expect(fatal(static_cast<bool>((bool)h)));
                         expect(fatal(static_cast<bool>(*rid.call(h.get()) == 7)));
                         expect(fatal(static_cast<bool>(*rpay.call(h.get(), 3) == 3)));
                     }
                     expect(fatal(static_cast<bool>(*alive.call() == 0)));

                     {
                         FnDeleter<Resource> dl(destroy.raw().fn);
                         std::unique_ptr<Resource, FnDeleter<Resource>> up(*create.call(3), dl);
                         expect(fatal(static_cast<bool>(*rid.call(up.get()) == 3)));
                     }
                     expect(fatal(static_cast<bool>(*alive.call() == 0)));

                     {
                         UniquePtr<Resource> h(*create.call(1), destroy.raw().fn);
                         expect(fatal(static_cast<bool>(lib.ref_count() >= 1)));
                         const Status status = lib.unload();
                         expect(fatal(static_cast<bool>(!(status))));
                         expect(fatal(static_cast<bool>(status == CallError::STALE_HANDLE)));
                         expect(fatal(static_cast<bool>(lib.is_loaded())));

                         h.reset();
                     }
                 }

                 expect(fatal(static_cast<bool>(lib.unload())));
                 expect(fatal(static_cast<bool>(!lib.is_loaded())));
             }};

UTest case_2678{"5.dll::RefPtr_refcount", tag{"[resource][prompt5]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("resource_dll").c_str()))));

                    auto alive = Function<int()>(lib, "get_config_alive");
                    auto area = Function<int(Config *)>(lib, "config_area");
                    auto create_shared = Function<RefPtr<Config>(int, int)>(lib, "create_shared_config");
                    expect(fatal(static_cast<bool>(create_shared.valid())));

                    {
                        RefPtr<Config> a = *create_shared.call(3, 4);
                        expect(fatal(static_cast<bool>(a.use_count() == 1)));
                        expect(fatal(static_cast<bool>(*area.call(a.get()) == 12)));

                        RefPtr<Config> b = a;
                        expect(fatal(static_cast<bool>(a.use_count() == 2)));
                        expect(fatal(static_cast<bool>(b.use_count() == 2)));

                        RefPtr<Config> c = b;
                        expect(fatal(static_cast<bool>(a.use_count() == 3)));

                        {
                            RefPtr<Config> d = c;
                            expect(fatal(static_cast<bool>(a.use_count() == 4)));
                        }
                        expect(fatal(static_cast<bool>(a.use_count() == 3)));
                        expect(fatal(static_cast<bool>(*area.call(a.get()) == 12)));
                    }
                    expect(fatal(static_cast<bool>(*alive.call() == 0)));
                }};

UTest case_4375{"11.char_string_copy", tag{"[resource][prompt11][charcopy]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("resource_dll").c_str()))));

                    auto strdup = Function<char *(const char *, int *)>(lib, "strdup_copy");
                    auto freed = Function<void(char *)>(lib, "string_destroy");
                    expect(fatal(static_cast<bool>(strdup.valid())));
                    expect(fatal(static_cast<bool>(freed.valid())));

                    const char *src = "Cross DLL character copy - hello mics table";
                    int len = -1;
                    char *dst = *strdup.call(src, &len);
                    expect(fatal(static_cast<bool>(dst != nullptr)));
                    expect(fatal(static_cast<bool>(len == static_cast<int>(strlen(src)))));
                    expect(fatal(static_cast<bool>(strcmp(dst, src) == 0)));

                    expect(fatal(static_cast<bool>(dst[len] == '\0')));

                    expect(static_cast<bool>(freed.call(dst).ok()));
                }};

UTest case_5598{"12.socket_resource_lifecycle", tag{"[resource][prompt12][socket]"}, [] {
                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(dll_path("resource_dll").c_str()))));

                    auto alive = Function<int()>(lib, "socket_alive");
                    auto open = Function<Socket *(const char *, int)>(lib, "socket_open");
                    auto close = Function<void(Socket *)>(lib, "socket_close");
                    auto isopen = Function<int(const Socket *)>(lib, "socket_is_open");
                    auto fd = Function<int(const Socket *)>(lib, "socket_fd");
                    auto send_ = Function<int(Socket *, const char *)>(lib, "socket_send");
                    auto recv_ = Function<int(Socket *, char *, int)>(lib, "socket_recv");
                    expect(fatal(static_cast<bool>(open.valid())));
                    expect(fatal(static_cast<bool>(close.valid())));
                    expect(fatal(static_cast<bool>(send_.valid())));
                    expect(fatal(static_cast<bool>(recv_.valid())));

                    expect(fatal(static_cast<bool>(*alive.call() == 0)));

                    {
                        UniquePtr<Socket> s(*open.call("127.0.0.1", 8'080), close.raw().fn);
                        expect(fatal(static_cast<bool>((bool)s)));
                        expect(fatal(static_cast<bool>(*isopen.call(s.get()) == 1)));
                        expect(fatal(static_cast<bool>(*fd.call(s.get()) >= 0)));
                        expect(fatal(static_cast<bool>(*alive.call() == 1)));

                        const char *payload = "GET /api HTTP/1.1";
                        int n = *send_.call(s.get(), payload);
                        expect(fatal(static_cast<bool>(n == static_cast<int>(strlen(payload)))));

                        char buf[128];
                        memset(buf, 0, sizeof(buf));
                        int got = *recv_.call(s.get(), buf, (int)sizeof(buf) - 1);
                        expect(fatal(static_cast<bool>(got == static_cast<int>(strlen(payload)))));
                        expect(fatal(static_cast<bool>(strcmp(buf, payload) == 0)));
                    }
                    expect(fatal(static_cast<bool>(*alive.call() == 0)));
                }};

UTest case_7906{
    "13.cross_crt_msvc_resource", tag{"[cross][prompt13][msvc][resource]"}, [] {
#ifdef _WIN32
        std::string variant = "./variants/msvc_x64/resource_dll/resource_dll.dll";
        if (!file_exists(variant)) {
            (void)0 /* WARN: "missing MSVC variant "
                 << variant
                 << " (please run tools/build_variants.py --with-msvc first), skip cross-CRT resource test" */
                ;
            return;
        }
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(variant.c_str()))));

        {
            auto strdup = Function<char *(const char *, int *)>(lib, "strdup_copy");
            auto freed = Function<void(char *)>(lib, "string_destroy");
            expect(fatal(static_cast<bool>(strdup.valid())));
            expect(fatal(static_cast<bool>(freed.valid())));
            int len;
            char *s = *strdup.call("Cross DLL character copy - hello mics table", &len);
            expect(fatal(static_cast<bool>(s != nullptr)));
            expect(fatal(static_cast<bool>(strcmp(s, "Cross DLL character copy - hello mics table") == 0)));

            expect(static_cast<bool>(freed.call(s).ok()));
        }

        {
            auto alive = Function<int()>(lib, "get_resource_alive");
            auto create = Function<Resource *(int)>(lib, "create_resource");
            auto destroy = Function<void(Resource *)>(lib, "destroy_resource");
            auto rid = Function<int(Resource *)>(lib, "resource_id");
            expect(fatal(static_cast<bool>(create.valid())));
            expect(fatal(static_cast<bool>(destroy.valid())));
            expect(fatal(static_cast<bool>(*alive.call() == 0)));
            {
                UniquePtr<Resource> h(*create.call(9), destroy.raw().fn);
                expect(fatal(static_cast<bool>(*rid.call(h.get()) == 9)));
                expect(fatal(static_cast<bool>(*alive.call() == 1)));
            }
            expect(fatal(static_cast<bool>(*alive.call() == 0)));
        }

        {
            auto alive = Function<int()>(lib, "socket_alive");
            auto open = Function<Socket *(const char *, int)>(lib, "socket_open");
            auto close = Function<void(Socket *)>(lib, "socket_close");
            auto send_ = Function<int(Socket *, const char *)>(lib, "socket_send");
            auto recv_ = Function<int(Socket *, char *, int)>(lib, "socket_recv");
            expect(fatal(static_cast<bool>(open.valid())));
            {
                UniquePtr<Socket> s(*open.call("10.0.0.1", 443), close.raw().fn);
                expect(fatal(static_cast<bool>(*alive.call() == 1)));
                (void)*send_.call(s.get(), "PING");
                char buf[16];
                memset(buf, 0, sizeof(buf));
                int got = *recv_.call(s.get(), buf, (int)sizeof(buf) - 1);
                expect(fatal(static_cast<bool>(got == static_cast<int>(strlen("PING")))));
                expect(fatal(static_cast<bool>(strcmp(buf, "PING") == 0)));
            }
            expect(fatal(static_cast<bool>(*alive.call() == 0)));
        }

        {
            auto alive = Function<int()>(lib, "get_config_alive");
            auto create = Function<RefPtr<Config>(int, int)>(lib, "create_shared_config");
            auto area = Function<int(Config *)>(lib, "config_area");
            expect(fatal(static_cast<bool>(create.valid())));
            {
                RefPtr<Config> a = *create.call(5, 2);
                expect(fatal(static_cast<bool>(*area.call(a.get()) == 10)));
                RefPtr<Config> b = a;
                expect(fatal(static_cast<bool>(a.use_count() == 2)));
            }
            expect(fatal(static_cast<bool>(*alive.call() == 0)));
        }
#endif
    }};
