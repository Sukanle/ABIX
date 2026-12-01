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
#ifndef SKL_ABIX_UTIL_OWNED_TEXT_H
#define SKL_ABIX_UTIL_OWNED_TEXT_H

#include <stddef.h>
#include <string.h>

#include "SKL/ABIX/Util/Mem.h"

namespace skl::abix {

// Small owned NUL-terminated string used by handles that must keep a caller's
// text alive (Function's resolved name, Object's module path). It allocates and
// releases through the process-wide allocator instead of the STL heap, so the
// same abix_allocator table owns every ABIX-internal allocation.
class OwnedText final {
public:
    OwnedText() noexcept = default;
    ~OwnedText() { clear(); }

    OwnedText(const OwnedText &) = delete;
    OwnedText &operator=(const OwnedText &) = delete;

    OwnedText(OwnedText &&other) noexcept
        : _data(other._data)
        , _size(other._size) {
        other._data = nullptr;
        other._size = 0;
    }

    OwnedText &operator=(OwnedText &&other) noexcept {
        if (this != &other) {
            clear();
            _data = other._data;
            _size = other._size;
            other._data = nullptr;
            other._size = 0;
        }
        return *this;
    }

    // Replaces the current text. Returns false when the allocation failed; the
    // object then holds an empty string, never a half-copied one.
    bool assign(const char *text) noexcept {
        clear();
        if (text == nullptr) return true;
        const size_t size = strlen(text);
        char *data = static_cast<char *>(mem::alloc(size + 1));
        if (data == nullptr) return false;
        memcpy(data, text, size + 1);
        _data = data;
        _size = size;
        return true;
    }

    void clear() noexcept {
        if (_data != nullptr) mem::dealloc(_data);
        _data = nullptr;
        _size = 0;
    }

    bool empty() const noexcept { return _size == 0; }
    size_t size() const noexcept { return _size; }
    const char *c_str() const noexcept { return _data != nullptr ? _data : ""; }

private:
    char *_data = nullptr;
    size_t _size = 0;
};

}   // namespace skl::abix

#endif   // SKL_ABIX_UTIL_OWNED_TEXT_H
