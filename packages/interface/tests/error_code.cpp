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

module;
#include <stddef.h>
#include "SKL/ABIX/Macros.h"

export module skl.abix.test.interface_tests_error_code;

import std.compat;

import skl.abix.error;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;
using mcpplibs::mtest::operator""_test;

using skl::abix::ABIX_MODULE_ID;
using skl::abix::CALL_DOMAIN;
using skl::abix::INTERFACE_DOMAIN;
using skl::abix::INVALID_DOMAIN;
using skl::abix::LIFECYCLE_DOMAIN;
using skl::abix::MANIFEST_DOMAIN;
using skl::abix::MODULE_DOMAIN;
using skl::abix::OWNER_SKL;

using skl::abix::ErrorCode;
using skl::abix::Status;
using skl::abix::StatusOr;
using skl::abix::dll::CallError;
using skl::abix::poly::InterfaceStatus;
using skl::abix::poly::ManifestStatus;
using skl::abix::poly::ModuleStatus;

using skl::abix::domain_local;
using skl::abix::domain_module;
using skl::abix::domain_owner;
using skl::abix::is_skl_domain;
using skl::abix::make_skl_domain;
using skl::abix::success;
using skl::abix::to_error_code;

UTest case_3{"error_code.layout_is_frozen", tag{"[error][abi]"}, [] {
                 static_assert(sizeof(ErrorCode) == 16, "ErrorCode must stay 16 bytes");
                 static_assert(alignof(ErrorCode) == 8, "ErrorCode must stay 8-byte aligned");
                 static_assert(offsetof(ErrorCode, domain) == 0, "domain offset changed");
                 static_assert(offsetof(ErrorCode, value) == 8, "value offset changed");
                 static_assert(offsetof(ErrorCode, reserved) == 12, "reserved offset changed");
                 static_assert(std::is_standard_layout<ErrorCode>::value, "ErrorCode must stay standard-layout");
                 static_assert(std::is_trivial<ErrorCode>::value, "ErrorCode must stay trivial");
                 static_assert(std::is_trivially_copyable<ErrorCode>::value, "ErrorCode must stay trivially copyable");
                 static_assert(std::is_aggregate<ErrorCode>::value, "ErrorCode must stay an aggregate");

                 expect(static_cast<bool>(sizeof(ErrorCode) == 16));
                 expect(static_cast<bool>(alignof(ErrorCode) == 8));
                 expect(static_cast<bool>(offsetof(ErrorCode, domain) == 0));
                 expect(static_cast<bool>(offsetof(ErrorCode, value) == 8));
                 expect(static_cast<bool>(offsetof(ErrorCode, reserved) == 12));
             }};

UTest case_1088{"error_code.success_is_canonical", tag{"[error][abi]"}, [] {
                    const ErrorCode ok = success();
                    expect(static_cast<bool>(ok.domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(ok.value == 0));
                    expect(static_cast<bool>(ok.reserved == 0));
                    expect(static_cast<bool>(is_success(ok)));
                    expect(static_cast<bool>(is_canonical(ok)));
                }};

UTest case_1373{"error_code.canonical_rules", tag{"[error][abi]"}, [] {
                    "a zero value with a domain is a success but not canonical"_test = [&] {
                        const ErrorCode code{CALL_DOMAIN, 0, 0};
                        expect(static_cast<bool>(is_success(code)));
                        expect(static_cast<bool>(!is_canonical(code)));
                    };

                    "a named failure is canonical"_test = [&] {
                        const ErrorCode code{CALL_DOMAIN, 1, 0};
                        expect(static_cast<bool>(!is_success(code)));
                        expect(static_cast<bool>(is_canonical(code)));
                    };

                    "a failure without a domain is not canonical"_test = [&] {
                        const ErrorCode code{INVALID_DOMAIN, 1, 0};
                        expect(static_cast<bool>(!is_success(code)));
                        expect(static_cast<bool>(!is_canonical(code)));
                    };

                    "a non-zero reserved field is not canonical"_test = [&] {
                        expect(static_cast<bool>(!is_canonical(ErrorCode{CALL_DOMAIN, 1, 1})));
                        expect(static_cast<bool>(!is_canonical(ErrorCode{INVALID_DOMAIN, 0, 1})));
                    };
                }};

UTest case_2216{"error_code.domain_allocation_is_stable", tag{"[error][abi]"}, [] {
                    expect(static_cast<bool>(ABIX_MODULE_ID == 0X002));
                    expect(static_cast<bool>(CALL_DOMAIN == 0X1002000000000001ULL));
                    expect(static_cast<bool>(INTERFACE_DOMAIN == 0X1002000000000002ULL));
                    expect(static_cast<bool>(MODULE_DOMAIN == 0X1002000000000003ULL));
                    expect(static_cast<bool>(MANIFEST_DOMAIN == 0X1002000000000004ULL));
                    expect(static_cast<bool>(LIFECYCLE_DOMAIN == 0X1002000000000005ULL));

                    expect(static_cast<bool>(domain_owner(CALL_DOMAIN) == OWNER_SKL));
                    expect(static_cast<bool>(domain_module(CALL_DOMAIN) == ABIX_MODULE_ID));
                    expect(static_cast<bool>(domain_local(CALL_DOMAIN) == 1));
                    expect(static_cast<bool>(domain_local(LIFECYCLE_DOMAIN) == 5));
                    expect(static_cast<bool>(is_skl_domain(CALL_DOMAIN)));
                    expect(static_cast<bool>(!is_skl_domain(INVALID_DOMAIN)));

                    // WCAS already owns module 0x001; ABIX must never collide with it.
                    expect(static_cast<bool>(make_skl_domain(0X001, 1) != CALL_DOMAIN));
                }};

UTest case_3026{"error_code.maps_call_error", tag{"[error][abi]"}, [] {
                    const ErrorCode ok = to_error_code(CallError::NONE);
                    expect(static_cast<bool>(ok.domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(ok.value == 0));
                    expect(static_cast<bool>(ok.reserved == 0));
                    expect(static_cast<bool>(is_success(ok)));
                    expect(static_cast<bool>(is_canonical(ok)));

                    const ErrorCode failure = to_error_code(CallError::NOT_FOUND);
                    expect(static_cast<bool>(failure.domain == CALL_DOMAIN));
                    expect(static_cast<bool>(failure.value == static_cast<int32_t>(CallError::NOT_FOUND)));
                    expect(static_cast<bool>(failure.reserved == 0));
                    expect(static_cast<bool>(!is_success(failure)));
                    expect(static_cast<bool>(is_canonical(failure)));

                    const ErrorCode unknown = to_error_code(static_cast<CallError>(250));
                    expect(static_cast<bool>(unknown.domain == CALL_DOMAIN));
                    expect(static_cast<bool>(unknown.value == 250));
                    expect(static_cast<bool>(!is_success(unknown)));
                    expect(static_cast<bool>(is_canonical(unknown)));
                }};

UTest case_3864{"error_code.maps_interface_status", tag{"[error][abi]"}, [] {
                    const ErrorCode ok = to_error_code(InterfaceStatus::OK);
                    expect(static_cast<bool>(ok.domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(ok.value == 0));
                    expect(static_cast<bool>(is_success(ok)));
                    expect(static_cast<bool>(is_canonical(ok)));

                    const ErrorCode failure = to_error_code(InterfaceStatus::SIGNATURE_MISMATCH);
                    expect(static_cast<bool>(failure.domain == INTERFACE_DOMAIN));
                    expect(
                        static_cast<bool>(failure.value == static_cast<int32_t>(InterfaceStatus::SIGNATURE_MISMATCH)));
                    expect(static_cast<bool>(is_canonical(failure)));

                    const ErrorCode unknown = to_error_code(static_cast<InterfaceStatus>(0XFFFFFFFFU));
                    expect(static_cast<bool>(unknown.domain == INTERFACE_DOMAIN));
                    expect(static_cast<bool>(unknown.value == -1));
                    expect(static_cast<bool>(!is_success(unknown)));
                    expect(static_cast<bool>(is_canonical(unknown)));
                    expect(static_cast<bool>(static_cast<uint32_t>(unknown.value) == 0XFFFFFFFFU));

                    const ErrorCode high_bit = to_error_code(static_cast<InterfaceStatus>(0X80000000U));
                    expect(static_cast<bool>(high_bit.value == std::numeric_limits<int32_t>::min()));
                    expect(static_cast<bool>(static_cast<uint32_t>(high_bit.value) == 0X80000000U));
                    expect(static_cast<bool>(is_canonical(high_bit)));
                }};

UTest case_4996{"error_code.maps_module_status", tag{"[error][abi]"}, [] {
                    const ErrorCode ok = to_error_code(ModuleStatus::OK);
                    expect(static_cast<bool>(ok.domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(ok.value == 0));
                    expect(static_cast<bool>(is_canonical(ok)));

                    const ErrorCode failure = to_error_code(ModuleStatus::BUSY);
                    expect(static_cast<bool>(failure.domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(failure.value == static_cast<int32_t>(ModuleStatus::BUSY)));
                    expect(static_cast<bool>(!is_success(failure)));
                    expect(static_cast<bool>(is_canonical(failure)));

                    const ErrorCode unknown = to_error_code(static_cast<ModuleStatus>(250));
                    expect(static_cast<bool>(unknown.domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(unknown.value == 250));
                    expect(static_cast<bool>(is_canonical(unknown)));
                }};

UTest case_5722{"error_code.maps_manifest_status", tag{"[error][abi]"}, [] {
                    const ErrorCode ok = to_error_code(ManifestStatus::OK);
                    expect(static_cast<bool>(ok.domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(ok.value == 0));
                    expect(static_cast<bool>(is_canonical(ok)));

                    const ErrorCode failure = to_error_code(ManifestStatus::INVALID_BINDING);
                    expect(static_cast<bool>(failure.domain == MANIFEST_DOMAIN));
                    expect(static_cast<bool>(failure.value == static_cast<int32_t>(ManifestStatus::INVALID_BINDING)));
                    expect(static_cast<bool>(!is_success(failure)));
                    expect(static_cast<bool>(is_canonical(failure)));

                    const ErrorCode unknown = to_error_code(static_cast<ManifestStatus>(250));
                    expect(static_cast<bool>(unknown.domain == MANIFEST_DOMAIN));
                    expect(static_cast<bool>(unknown.value == 250));
                    expect(static_cast<bool>(is_canonical(unknown)));
                }};

UTest case_6486{"error_code.status_and_result_facade", tag{"[error][status]"}, [] {
                    Status ok;
                    expect(static_cast<bool>(ok.ok()));
                    expect(static_cast<bool>(static_cast<bool>(ok)));
                    expect(static_cast<bool>(is_success(ok.error())));

                    Status failed{to_error_code(CallError::NOT_FOUND)};
                    expect(static_cast<bool>(!(failed.ok())));
                    expect(static_cast<bool>(failed.error().domain == CALL_DOMAIN));
                    expect(static_cast<bool>(failed.error().value == static_cast<int32_t>(CallError::NOT_FOUND)));

                    StatusOr<int> empty;
                    expect(static_cast<bool>(empty.ok()));
                    expect(static_cast<bool>(*empty == 0));

                    StatusOr<int> value{7};
                    expect(static_cast<bool>(value.ok()));
                    expect(static_cast<bool>(*value == 7));

                    const StatusOr<int> failure = StatusOr<int>::failure(to_error_code(CallError::INVALID));
                    expect(static_cast<bool>(!(failure.ok())));
                    expect(static_cast<bool>(failure.status().error().domain == CALL_DOMAIN));
                    expect(static_cast<bool>(*failure == 0));   // the payload is not published as valid
                }};
