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

import skl.abix.error;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::dll::CallError;
using skl::abix::poly::InterfaceStatus;
using skl::abix::poly::ManifestStatus;
using skl::abix::poly::ModuleStatus;

using skl::abix::dll::to_string;

UTest case_2{"error.call_error_strings_are_stable", tag{"[error][dll]"}, [] {
                 expect(static_cast<bool>(std::string(to_string(CallError::NONE)) == "none"));
                 expect(static_cast<bool>(std::string(to_string(CallError::NOT_LOADED)) == "not_loaded"));
                 expect(static_cast<bool>(std::string(to_string(CallError::NOT_FOUND)) == "not_found"));
                 expect(static_cast<bool>(std::string(to_string(CallError::SIG_MISMATCH)) == "sig_mismatch"));
                 expect(static_cast<bool>(std::string(to_string(CallError::VERSION_MISMATCH)) == "version_mismatch"));
                 expect(static_cast<bool>(std::string(to_string(CallError::STALE_HANDLE)) == "stale_handle"));
                 expect(static_cast<bool>(std::string(to_string(CallError::TABLE_CHANGED)) == "table_changed"));
                 expect(static_cast<bool>(std::string(to_string(CallError::INVALID)) == "invalid"));
                 expect(static_cast<bool>(std::string(to_string(CallError::LOAD_FAILED)) == "load_failed"));
                 expect(static_cast<bool>(std::string(to_string(CallError::UNLOADING)) == "unloading"));
                 expect(static_cast<bool>(std::string(to_string(CallError::LOCK_TIMEOUT)) == "lock_timeout"));
                 expect(static_cast<bool>(std::string(to_string(static_cast<CallError>(255))) == "unknown"));
             }};

UTest case_1048{
    "error.status_strings_are_stable", tag{"[error][interface]"}, [] {
        expect(static_cast<bool>(std::string(to_string(InterfaceStatus::OK)) == "ok"));
        expect(
            static_cast<bool>(std::string(to_string(InterfaceStatus::INTERFACE_NOT_FOUND)) == "interface_not_found"));
        expect(static_cast<bool>(std::string(to_string(InterfaceStatus::SIGNATURE_MISMATCH)) == "signature_mismatch"));
        expect(static_cast<bool>(std::string(to_string(static_cast<InterfaceStatus>(255))) == "unknown"));

        expect(static_cast<bool>(std::string(to_string(ManifestStatus::OK)) == "ok"));
        expect(static_cast<bool>(std::string(to_string(ManifestStatus::INVALID_BINDING)) == "invalid_binding"));
        expect(static_cast<bool>(std::string(to_string(ManifestStatus::TOO_MANY_METHODS)) == "too_many_methods"));
        expect(static_cast<bool>(std::string(to_string(static_cast<ManifestStatus>(255))) == "unknown"));

        expect(static_cast<bool>(std::string(to_string(ModuleStatus::OK)) == "ok"));
        expect(static_cast<bool>(std::string(to_string(ModuleStatus::DUPLICATE_INTERFACE)) == "duplicate_interface"));
        expect(static_cast<bool>(std::string(to_string(ModuleStatus::BUSY)) == "busy"));
        expect(static_cast<bool>(std::string(to_string(static_cast<ModuleStatus>(255))) == "unknown"));
    }};
