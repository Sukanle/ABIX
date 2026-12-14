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

#ifdef _WIN32
#  include <windows.h>
#  undef ERROR
#else
#  include <dlfcn.h>
#endif

export module skl.abix.loader:module;
import std.compat;
import skl.abix.error;
import :allocator;
import :options;
import skl.abix.utils.core;

namespace skl::abix::loader::detail {

#ifdef _WIN32
using NativeHandle = HMODULE;
#else
using NativeHandle = void *;
#endif

inline char *duplicate_path(const char *path, const skl::abix::loader::AllocatorOps &allocator) noexcept {
    if (path == nullptr) return nullptr;
    const size_t length = strlen(path) + 1;
    auto *copy = static_cast<char *>(allocator.alloc(length, alignof(char), allocator.ctx));
    if (copy == nullptr) return nullptr;
    memcpy(copy, path, length);
    return copy;
}

#ifdef _WIN32
inline NativeHandle os_open(const char *path, const skl::abix::loader::Options &options,
    const skl::abix::loader::AllocatorOps &allocator) noexcept {
    // The public path contract is UTF-8. LoadLibraryA reinterprets those bytes in
    // the process ANSI code page, so a non-ASCII install directory fails to load.
    // Convert explicitly and fail closed: an invalid UTF-8 path must not fall
    // back to the ACP and load a different file.
    const int path_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    if (path_len == 0) {
        skl::abix::utils::log(skl::abix::utils::LogLevel::ERROR,
            "LoadLibraryW: '%s' is not valid UTF-8 (GetLastError()=%lu)", path,
            static_cast<unsigned long>(GetLastError()));
        return nullptr;
    }

    wchar_t stack_buffer[512];
    constexpr int stack_capacity = static_cast<int>(sizeof(stack_buffer) / sizeof(stack_buffer[0]));
    wchar_t *wide = stack_buffer;
    bool temporary = false;
    if (path_len > stack_capacity) {
        wide = static_cast<wchar_t *>(
            allocator.alloc(static_cast<size_t>(path_len) * sizeof(wchar_t), alignof(wchar_t), allocator.ctx));
        if (wide == nullptr) {
            skl::abix::utils::log(
                skl::abix::utils::LogLevel::ERROR, "LoadLibraryW: out of memory converting '%s'", path);
            return nullptr;
        }
        temporary = true;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, path_len) == 0) {
        const DWORD error = GetLastError();
        if (temporary) allocator.free(wide, allocator.ctx);
        skl::abix::utils::log(skl::abix::utils::LogLevel::ERROR,
            "LoadLibraryW: UTF-8 conversion of '%s' failed (GetLastError()=%lu)", path,
            static_cast<unsigned long>(error));
        return nullptr;
    }
    // Search the loaded DLL's own directory for its dependencies. ABIX builds
    // plugins and their shared modules beside each other in the output tree,
    // and the standard search only looks at the executable's directory.
    HMODULE module = LoadLibraryExW(wide, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (temporary) allocator.free(wide, allocator.ctx);
    if (module == nullptr) {
        skl::abix::utils::log(skl::abix::utils::LogLevel::ERROR, "LoadLibraryW('%s') failed (GetLastError()=%lu)", path,
            static_cast<unsigned long>(GetLastError()));
        return nullptr;
    }
    if (options.nodelete) {
        // Pin the module for the life of the process. FreeLibrary still drops the
        // reference, but the address space stays mapped; this is the Windows
        // equivalent of RTLD_NODELETE.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                reinterpret_cast<LPCWSTR>(module), &pinned)) {
            skl::abix::utils::log(skl::abix::utils::LogLevel::ERROR,
                "GetModuleHandleExW(PIN, '%s') failed (GetLastError()=%lu)", path,
                static_cast<unsigned long>(GetLastError()));
            FreeLibrary(module);
            return nullptr;
        }
    }
    return module;
}
#else
inline NativeHandle os_open(
    const char *path, const Options &options, const skl::abix::loader::AllocatorOps &) noexcept {
    int flags = options.lazy ? RTLD_LAZY : RTLD_NOW;
    flags |= options.global ? RTLD_GLOBAL : RTLD_LOCAL;
#  if defined(RTLD_NODELETE)
    if (options.nodelete) flags |= RTLD_NODELETE;
#  endif
    NativeHandle module = dlopen(path, flags);
    if (module == nullptr) {
        const char *error = dlerror();
        skl::abix::utils::log(skl::abix::utils::LogLevel::ERROR, "dlopen('%s') failed: %s", path,
            error != nullptr ? error : "unknown error");
    }
    return module;
}
#endif

inline void *os_symbol(NativeHandle module, const char *name) noexcept {
    if (module == nullptr || name == nullptr) return nullptr;
#ifdef _WIN32
    return reinterpret_cast<void *>(GetProcAddress(module, name));
#else
    return dlsym(module, name);
#endif
}

inline void os_close(NativeHandle module) noexcept {
    if (module == nullptr) return;
#ifdef _WIN32
    FreeLibrary(module);
#else
    dlclose(module);
#endif
}

}   // namespace skl::abix::loader::detail

export namespace skl::abix::loader {

using NativeHandle = detail::NativeHandle;

// Platform-level native module handles. `Module` is the preferred RAII front
// end; these entry points exist for callers that already own a control block
// and must resolve or unload a handle directly.
inline NativeHandle open_native(
    const char *path, Options options = {}, AllocatorOps allocator = default_allocator()) noexcept {
    return detail::os_open(path, options, allocator);
}

inline void *symbol_native(NativeHandle module, const char *name) noexcept { return detail::os_symbol(module, name); }

inline void close_native(NativeHandle module) noexcept { detail::os_close(module); }

}   // namespace skl::abix::loader


export namespace skl::abix::loader {

#ifdef _WIN32
using NativeHandle = HMODULE;
#else
using NativeHandle = void *;
#endif

// An OS module handle plus its diagnostic path.
//
// This is the boost::dll-equivalent layer: it loads, resolves and closes a
// module but does not promise reload safety and does not know about ABIX
// tables, RCU or the process-wide allocator. A caller that needs those
// properties builds them on top (`contract::View`, `dll::Object`).
//
// Lifetime: `close()` (or the destructor) releases this module's OS reference.
// After it, `symbol()` returns nullptr and `native()` returns nullptr. The
// module is movable; a moved-from object is closed/empty.
class Module {
public:
    Module() noexcept = default;
    Module(const Module &) = delete;
    Module &operator=(const Module &) = delete;

    Module(Module &&other) noexcept
        : _handle(other._handle)
        , _path(other._path)
        , _allocator(other._allocator) {
        other._handle = nullptr;
        other._path = nullptr;
        other._allocator = AllocatorOps{};
    }

    Module &operator=(Module &&other) noexcept {
        if (this == &other) return *this;
        (void)close();
        _handle = other._handle;
        _path = other._path;
        _allocator = other._allocator;
        other._handle = nullptr;
        other._path = nullptr;
        other._allocator = AllocatorOps{};
        return *this;
    }

    ~Module() { (void)close(); }

    // Loads `path`. `options` maps onto the platform loader flags; `allocator`
    // owns the diagnostic path copy and the Windows conversion buffer.
    static StatusOr<Module> open(
        const char *path, Options options = {}, AllocatorOps allocator = default_allocator()) noexcept {
        if (path == nullptr || path[0] == '\0' || !valid_allocator(allocator)) {
            return StatusOr<Module>::failure(to_error_code(dll::CallError::INVALID));
        }
        NativeHandle handle = detail::os_open(path, options, allocator);
        if (handle == nullptr) return StatusOr<Module>::failure(to_error_code(dll::CallError::LOAD_FAILED));

        Module module;
        module._handle = handle;
        module._allocator = allocator;
        module._path = detail::duplicate_path(path, allocator);
        if (module._path == nullptr) {
            detail::os_close(handle);
            module._handle = nullptr;
            return StatusOr<Module>::failure(to_error_code(dll::CallError::LOAD_FAILED));
        }
        return StatusOr<Module>(static_cast<Module &&>(module));
    }

    // Untyped symbol lookup. Valid only while this module is open.
    void *symbol(const char *name) const noexcept { return detail::os_symbol(_handle, name); }

    // Releases this module's OS reference. Returns `not_loaded` when called on
    // an empty or already-closed module; the destructor ignores that result.
    Status close() noexcept {
        if (_handle == nullptr) return dll::CallError::NOT_LOADED;
        detail::os_close(_handle);
        _handle = nullptr;
        release_path();
        return Status{};
    }

    bool is_open() const noexcept { return _handle != nullptr; }
    explicit operator bool() const noexcept { return is_open(); }

    // The path passed to `open`, copied with the loader allocator. Returns
    // nullptr for an empty/moved-from module.
    const char *path() const noexcept { return _path; }

    NativeHandle native() const noexcept { return _handle; }

private:
    void release_path() noexcept {
        if (_path == nullptr) return;
        _allocator.free(_path, _allocator.ctx);
        _path = nullptr;
    }

    NativeHandle _handle = nullptr;
    char *_path = nullptr;
    AllocatorOps _allocator{};
};

}   // namespace skl::abix::loader
