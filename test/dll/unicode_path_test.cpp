#include "test_common.hpp"

#include <filesystem>
#include <string>
#include <system_error>

// The public loader contract is UTF-8 on every platform. On Windows the path has
// to be converted before LoadLibraryW; LoadLibraryA would interpret these bytes
// in the process ANSI code page and fail in a non-ASCII install directory. This
// regression copies the fixture to such a directory instead of relying on the
// build tree path, so a revert to the `A` API fails here.

namespace {
namespace fs = std::filesystem;

std::string u8_to_string(const char *text) { return text; }
#if defined(__cpp_char8_t)
std::string u8_to_string(const char8_t *text) { return std::string(reinterpret_cast<const char *>(text)); }
#endif

fs::path utf8_path(const std::string &text) { return fs::u8path(text); }

struct TempDirCleanup {
    fs::path path;
    ~TempDirCleanup() {
        std::error_code error;
        fs::remove_all(path, error);
    }
};
}   // namespace

TEST_CASE("DLL-UTF8.loads a module from a non-ASCII path", "[dll][unicode]") {
    const fs::path source = utf8_path(dll_path("math_dll"));
    REQUIRE(fs::exists(source));

    std::error_code error;
    const fs::path base = fs::temp_directory_path(error);
    REQUIRE_FALSE(error);

    // U+6D4B U+8BD5 = 测试, U+63D2 U+4EF6 = 插件. Spelled with escapes so the
    // source encoding does not matter to the compiler.
    const fs::path directory = base / utf8_path(u8_to_string(u8"abix-\u6d4b\u8bd5-\u63d2\u4ef6"));
    fs::remove_all(directory, error);
    REQUIRE(fs::create_directories(directory, error));
    REQUIRE_FALSE(error);
    TempDirCleanup cleanup{directory};

    // U+4E2D U+6587 = 中文.
    const fs::path target = directory / utf8_path(u8_to_string(u8"\u4e2d\u6587") + SKL_ABIX_DLL_SUFFIX);
    fs::copy_file(source, target, fs::copy_options::overwrite_existing, error);
    REQUIRE_FALSE(error);

    const auto utf8_native = target.u8string();
    const std::string utf8(utf8_native.begin(), utf8_native.end());
    REQUIRE_FALSE(utf8.empty());

    skl::abix::dll::Object lib;
    CAPTURE(utf8);
    REQUIRE(lib.load(utf8.c_str()));
    REQUIRE(lib.is_loaded());

    skl::abix::dll::Function<int(int, int)> add(lib, "add");
    REQUIRE(add.valid());
    REQUIRE(*add.call(2, 3) == 5);
}

TEST_CASE("DLL-UTF8.rejects an invalid UTF-8 path without crashing", "[dll][unicode][error]") {
    skl::abix::dll::Object lib;
    // 0xC3 must be followed by a continuation byte; '(' is not one. The loader
    // must fail closed instead of reinterpreting the bytes in the ANSI code page.
    CHECK_FALSE(lib.load("\xC3\x28"));
    CHECK_FALSE(lib.is_loaded());
}
