cmake_minimum_required(VERSION 3.20)

# Version system: include/SKL/ABIX/Util/Version.h owns the numeric triple and
# CMake reads it here, so PROJECT_VERSION, ABIX_VERSION in the installed
# package and the C/C++ macros cannot drift apart.
file(
    STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/SKL/ABIX/Util/Version.h" _abix_version_lines
    REGEX "^#define SKL_ABIX_VERSION_(MAJOR|MINOR|PATCH) "
)
foreach(_abix_version_part MAJOR MINOR PATCH)
    string(REGEX MATCH "#define SKL_ABIX_VERSION_${_abix_version_part} ([0-9]+)" _abix_version_match
           "${_abix_version_lines}")
    if(NOT _abix_version_match)
        message(FATAL_ERROR "SKL_ABIX_VERSION_${_abix_version_part} is missing from include/SKL/ABIX/Util/Version.h")
    endif()
    set(ABIX_VERSION_${_abix_version_part} "${CMAKE_MATCH_1}")
endforeach()
math(
    EXPR ABIX_VERSION_NUMBER
    "(${ABIX_VERSION_MAJOR} % 100) * 10000000 + (${ABIX_VERSION_MINOR} % 100) * 100000 + (${ABIX_VERSION_PATCH} % 100000)"
)

# The runtime shared libraries carry the runtime ABI breaking axis in their
# soname, so a consumer linked against ABI 0.2 is not silently handed 0.3.
# Internal ABI versions are packed triples after the 0.6.0 break; before 1.0.0
# the minor component is the breaking axis, so it is the SOVERSION. Keep this in
# lockstep with CABI/Runtime.h, which freezes the packed value with a static_assert.
file(
    STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/SKL/ABIX/CABI/Runtime.h" _abix_runtime_abi_lines
    REGEX "^#define ABIX_RUNTIME_ABI_VERSION_MINOR [0-9]+"
)
string(REGEX MATCH "ABIX_RUNTIME_ABI_VERSION_MINOR ([0-9]+)" _abix_runtime_abi_match "${_abix_runtime_abi_lines}")
set(ABIX_RUNTIME_ABI_SOVERSION "${CMAKE_MATCH_1}")
if(NOT ABIX_RUNTIME_ABI_SOVERSION)
    message(FATAL_ERROR "ABIX_RUNTIME_ABI_VERSION_MINOR is missing from CABI/Runtime.h")
endif()

project(AbiCrossDllTests VERSION ${ABIX_VERSION_MAJOR}.${ABIX_VERSION_MINOR}.${ABIX_VERSION_PATCH} LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# SKL low-level runtime profile
#
# SKL_RUNTIME_PROFILE is the single shared switch for the low-level SKL
# ecosystem (ABIX, EPCD, and future foundation libraries). A component may set
# it, but once set it is authoritative for every low-level component in the
# build: there is no per-library STL/non-STL mix.
#
#   stl : STL synchronization and other std facilities are allowed
#   c   : no std::mutex/condition_variable/containers; use pthread/SRWLOCK
#
# ABIX_RUNTIME_PROFILE=default|c remains accepted as a compatibility input and
# is mapped onto the shared profile. Application layers use their own profile
# variables and map them to SKL_RUNTIME_PROFILE when consuming SKL.
# ---------------------------------------------------------------------------
set(SKL_RUNTIME_PROFILE "" CACHE STRING "SKL low-level runtime profile shared by ABIX/EPCD: stl or c")
set_property(CACHE SKL_RUNTIME_PROFILE PROPERTY STRINGS stl c)

if(SKL_RUNTIME_PROFILE STREQUAL "")
    if(DEFINED ABIX_RUNTIME_PROFILE AND NOT "${ABIX_RUNTIME_PROFILE}" STREQUAL "")
        if(ABIX_RUNTIME_PROFILE STREQUAL "c")
            set(SKL_RUNTIME_PROFILE "c" CACHE STRING "" FORCE)
        else()
            set(SKL_RUNTIME_PROFILE "stl" CACHE STRING "" FORCE)
        endif()
    else()
        set(SKL_RUNTIME_PROFILE "stl" CACHE STRING "" FORCE)
    endif()
endif()

if(SKL_RUNTIME_PROFILE STREQUAL "default")
    set(SKL_RUNTIME_PROFILE "stl" CACHE STRING "" FORCE)
endif()
if(NOT SKL_RUNTIME_PROFILE STREQUAL "stl" AND NOT SKL_RUNTIME_PROFILE STREQUAL "c")
    message(FATAL_ERROR "SKL_RUNTIME_PROFILE must be 'stl' or 'c', got '${SKL_RUNTIME_PROFILE}'")
endif()

# ABIX_RUNTIME_PROFILE is derived, not independent. Force it so an older
# component that still reads ABIX_RUNTIME_PROFILE sees the shared decision.
if(SKL_RUNTIME_PROFILE STREQUAL "c")
    set(ABIX_RUNTIME_PROFILE "c" CACHE STRING "" FORCE)
else()
    set(ABIX_RUNTIME_PROFILE "default" CACHE STRING "" FORCE)
endif()

# RTTI and exception policy are low-level ecosystem decisions, just like the
# synchronization profile. ON means the facility is disabled. The existing
# ABIX_RUNTIME_NO_* options remain compatibility inputs and are mapped onto
# these shared values.
set(SKL_RUNTIME_NO_EXCEPTIONS "" CACHE STRING "SKL low-level runtime: ON disables C++ exceptions")
set(SKL_RUNTIME_NO_RTTI "" CACHE STRING "SKL low-level runtime: ON disables RTTI")
set_property(CACHE SKL_RUNTIME_NO_EXCEPTIONS PROPERTY STRINGS ON OFF)
set_property(CACHE SKL_RUNTIME_NO_RTTI PROPERTY STRINGS ON OFF)

if(SKL_RUNTIME_NO_EXCEPTIONS STREQUAL "")
    if(DEFINED ABIX_RUNTIME_NO_EXCEPTIONS AND NOT "${ABIX_RUNTIME_NO_EXCEPTIONS}" STREQUAL "")
        if(ABIX_RUNTIME_NO_EXCEPTIONS)
            set(SKL_RUNTIME_NO_EXCEPTIONS "ON" CACHE STRING "" FORCE)
        else()
            set(SKL_RUNTIME_NO_EXCEPTIONS "OFF" CACHE STRING "" FORCE)
        endif()
    else()
        set(SKL_RUNTIME_NO_EXCEPTIONS "ON" CACHE STRING "" FORCE)
    endif()
endif()
if(SKL_RUNTIME_NO_RTTI STREQUAL "")
    if(DEFINED ABIX_RUNTIME_NO_RTTI AND NOT "${ABIX_RUNTIME_NO_RTTI}" STREQUAL "")
        if(ABIX_RUNTIME_NO_RTTI)
            set(SKL_RUNTIME_NO_RTTI "ON" CACHE STRING "" FORCE)
        else()
            set(SKL_RUNTIME_NO_RTTI "OFF" CACHE STRING "" FORCE)
        endif()
    else()
        set(SKL_RUNTIME_NO_RTTI "ON" CACHE STRING "" FORCE)
    endif()
endif()
if(NOT SKL_RUNTIME_NO_EXCEPTIONS STREQUAL "ON" AND NOT SKL_RUNTIME_NO_EXCEPTIONS STREQUAL "OFF")
    message(FATAL_ERROR "SKL_RUNTIME_NO_EXCEPTIONS must be 'ON' or 'OFF'")
endif()
if(NOT SKL_RUNTIME_NO_RTTI STREQUAL "ON" AND NOT SKL_RUNTIME_NO_RTTI STREQUAL "OFF")
    message(FATAL_ERROR "SKL_RUNTIME_NO_RTTI must be 'ON' or 'OFF'")
endif()

if(SKL_RUNTIME_NO_EXCEPTIONS STREQUAL "ON")
    set(ABIX_RUNTIME_NO_EXCEPTIONS ON CACHE BOOL "" FORCE)
else()
    set(ABIX_RUNTIME_NO_EXCEPTIONS OFF CACHE BOOL "" FORCE)
endif()
if(SKL_RUNTIME_NO_RTTI STREQUAL "ON")
    set(ABIX_RUNTIME_NO_RTTI ON CACHE BOOL "" FORCE)
else()
    set(ABIX_RUNTIME_NO_RTTI OFF CACHE BOOL "" FORCE)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(ABIX_IS_TOP_LEVEL ON)
else()
    set(ABIX_IS_TOP_LEVEL OFF)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CheckCXXSourceCompiles)

# Detect the target's long-double ABI without running a target executable, so
# cross-compilation configures use the target compiler's <float.h> rather than
# the host's. The ABIX model maps LDBL_MANT_DIG to a canonical float format.
function(abix_probe_ldbl_mant_dig value out_var)
    set(cache_var "ABIX_LDBL_MANT_DIG_${value}")
    check_cxx_source_compiles(
        "
        #include <float.h>
        #if LDBL_MANT_DIG != ${value}
        #  error unexpected LDBL_MANT_DIG
        #endif
        int main() { return 0; }
        "
        ${cache_var})
    set(${out_var} "${${cache_var}}" PARENT_SCOPE)
endfunction()

set(ABIX_LDBL_MANT_DIG "unknown")
foreach(_abix_ldbl_value 53 64 106 113)
    abix_probe_ldbl_mant_dig(${_abix_ldbl_value} _abix_ldbl_match)
    if(_abix_ldbl_match)
        set(ABIX_LDBL_MANT_DIG "${_abix_ldbl_value}")
        break()
    endif()
endforeach()

if(ABIX_LDBL_MANT_DIG STREQUAL "53")
    set(ABIX_LONG_DOUBLE_FORMAT "IEEE binary64 (same as double)")
elseif(ABIX_LDBL_MANT_DIG STREQUAL "64")
    set(ABIX_LONG_DOUBLE_FORMAT "x87 80-bit extended")
elseif(ABIX_LDBL_MANT_DIG STREQUAL "106")
    set(ABIX_LONG_DOUBLE_FORMAT "PowerPC double-double")
elseif(ABIX_LDBL_MANT_DIG STREQUAL "113")
    set(ABIX_LONG_DOUBLE_FORMAT "IEEE binary128")
else()
    set(ABIX_LONG_DOUBLE_FORMAT "unknown")
endif()

message(STATUS "Target long double: ${ABIX_LONG_DOUBLE_FORMAT} (LDBL_MANT_DIG=${ABIX_LDBL_MANT_DIG})")

if(ABIX_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

if(ABIX_IS_TOP_LEVEL)
    set(_abix_default_tests ON)
    set(_abix_default_benchmarks ON)
    set(_abix_default_dll_variants ON)
    set(_abix_default_bundled_mics ON)
else()
    set(_abix_default_tests OFF)
    set(_abix_default_benchmarks OFF)
    set(_abix_default_dll_variants OFF)
    set(_abix_default_bundled_mics OFF)
endif()

option(BUILD_TESTING "Build tests" ${_abix_default_tests})
option(BUILD_BENCHMARKS "Build benchmarks" ${_abix_default_benchmarks})
option(SKL_ABIX_DEVELOPMENT "Enable development-only benchmarks (internal diagnostics)" OFF)
option(SKL_ABIX_RCU_ENABLE_STATS "Collect RCU advancement diagnostics (advance contention/timeout counters)" OFF)
option(
    SKL_ABIX_BUILD_DLL_VARIANTS
    "Build different DLL variants for different toolchains to simulate cross-compiler behavior"
    ${_abix_default_dll_variants})
option(ABIX_BUILD_RUNTIME_ONLY
       "Build and install only the header-only ABIX runtime; skip AMC, tests, benchmarks and DLLs" OFF)
option(ABIX_BUILD_CROSS_COMPILER_FIXTURE
       "Build the cross-compiler C ABI acceptance fixture (provider, host and C consumer)" OFF)
option(ABIX_PORTABLE_DOMAIN
       "Route rcu::LockGuard through the abix_domain_api C table instead of the inline Domain enter/exit" OFF)
option(ABIX_INSTALL "Generate ABIX install rules" ${ABIX_IS_TOP_LEVEL})
option(
    ABIX_BUILD_NEW_BRIDGE
    "Build the opt-in process-wide operator new/delete bridge (static/single-CRT freestanding applications only)" OFF)
option(ABIX_RUNTIME_NO_EXCEPTIONS "Build ABIX runtime targets without C++ exceptions" ON)
option(ABIX_RUNTIME_NO_RTTI "Build ABIX runtime targets without RTTI" ON)
set(ABIX_RUNTIME_PROFILE "default" CACHE STRING "Runtime synchronization profile: default (std) or c (pthread/SRWLOCK)")
set_property(CACHE ABIX_RUNTIME_PROFILE PROPERTY STRINGS default c)
option(ABIX_ENABLE_QUILL_TEST "Build the optional Quill logging integration test" OFF)
set(ABIX_QUILL_ROOT "" CACHE PATH "Quill source root for the optional logging integration test")
option(ABIX_INSTALL_BUNDLED_MICS "Install the bundled MICS package with ABIX" ${_abix_default_bundled_mics})
option(SKL_ABIX_KEEP_TEST_ARTIFACTS
       "Keep the test suites' temporary artifacts on disk for inspection (sets KEEP_ARTIFACTS=1)" OFF)

if(NOT ABIX_RUNTIME_PROFILE STREQUAL "default" AND NOT ABIX_RUNTIME_PROFILE STREQUAL "c")
    message(FATAL_ERROR "ABIX_RUNTIME_PROFILE must be 'default' or 'c', got '${ABIX_RUNTIME_PROFILE}'")
endif()
if(ABIX_RUNTIME_PROFILE STREQUAL "c")
    find_package(Threads REQUIRED)
    add_compile_definitions(SKL_ABIX_PROFILE_C=1)
    message(STATUS "ABIX runtime profile: c (no std::mutex / std::condition_variable / std::unordered_map)")
endif()

if(ABIX_BUILD_RUNTIME_ONLY)
    set(BUILD_TESTING OFF)
    set(BUILD_BENCHMARKS OFF)
    set(SKL_ABIX_BUILD_DLL_VARIANTS OFF)
endif()

if(ABIX_PORTABLE_DOMAIN)
    add_compile_definitions(ABIX_PORTABLE_DOMAIN=1)
    message(STATUS "rcu::LockGuard uses the abix_domain_api C table")
endif()

unset(_abix_default_tests)
unset(_abix_default_benchmarks)
unset(_abix_default_dll_variants)
unset(_abix_default_bundled_mics)

if(DEFINED SKL_ABIX_RCU_EPOCH_BATCH)
    add_definitions(-DSKL_ABIX_RCU_EPOCH_BATCH=${SKL_ABIX_RCU_EPOCH_BATCH})
    message(STATUS "Use user defined RCU epoch batch size: ${SKL_ABIX_RCU_EPOCH_BATCH}")
else()
    remove_definitions(-DSKL_ABIX_RCU_EPOCH_BATCH)
    message(STATUS "Use default RCU epoch batch size")
endif()

if(DEFINED SKL_ABIX_RCU_BATCH_PUBLISH)
    add_definitions(-DSKL_ABIX_RCU_BATCH_PUBLISH=${SKL_ABIX_RCU_BATCH_PUBLISH})
    message(STATUS "Use user defined RCU batch publish size: ${SKL_ABIX_RCU_BATCH_PUBLISH}")
else()
    remove_definitions(-DSKL_ABIX_RCU_BATCH_PUBLISH)
    message(STATUS "Use default RCU batch publish size")
endif()

if(DEFINED SKL_ABIX_RCU_CACHE_LINE_SIZE)
    add_definitions(-DSKL_ABIX_RCU_CACHE_LINE_SIZE=${SKL_ABIX_RCU_CACHE_LINE_SIZE})
    message(STATUS "Use user defined RCU cache line size: ${SKL_ABIX_RCU_CACHE_LINE_SIZE}")
else()
    remove_definitions(-DSKL_ABIX_RCU_CACHE_LINE_SIZE)
    message(STATUS "Use default RCU cache line size")
endif()

if(SKL_ABIX_RCU_ENABLE_STATS)
    add_definitions(-DSKL_ABIX_RCU_ENABLE_STATS=1)
    message(STATUS "RCU advancement diagnostics enabled")
else()
    remove_definitions(-DSKL_ABIX_RCU_ENABLE_STATS)
    message(STATUS "RCU advancement diagnostics disabled (default)")
endif()

if(SKL_ABIX_DEVELOPMENT)
    add_definitions(-DSKL_ABIX_DEVELOPMENT)
endif()

set(SKL_ABIX_PROJ_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(SKL_ABIX_INC_DIR ${SKL_ABIX_PROJ_DIR}/include)

# Build layout for ABIX's own library artifacts (shared, static and Windows
# import libraries): build/<config>/lib. Executables stay in build/<config>/bin.
# Loadable modules follow the platform loader: Windows DLLs and test/benchmark
# plugins go to bin next to the executables; non-Windows shared libraries stay in
# lib like the rest of the build artifacts. `dll_path()` searches both locations
# so the tests and benchmarks find plugins on every platform.
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ABIX's runtime is an explicit-control-flow layer: no exception landing pads
# and no RTTI metadata. Apply this only to ABIX runtime tests/plugins; AMC keeps
# the compiler defaults because it integrates LLVM/Clang/fmt/toml++ and uses
# try/catch.
function(abix_apply_runtime_contract target)
    if(ABIX_RUNTIME_NO_EXCEPTIONS)
        if(MSVC)
            # /EHs-c- disables C++ exception handling; keep the STL in the same
            # mode so its headers do not expect exception support.
            target_compile_options(${target} PRIVATE /EHs-c-)
            target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
        else()
            target_compile_options(${target} PRIVATE -fno-exceptions)
        endif()
    endif()
    if(ABIX_RUNTIME_NO_RTTI)
        if(MSVC)
            target_compile_options(${target} PRIVATE /GR-)
        else()
            target_compile_options(${target} PRIVATE -fno-rtti)
        endif()
    endif()
endfunction()

if(ABIX_IS_TOP_LEVEL)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        set(CMAKE_BUILD_TYPE Release)
    else()
        set(CMAKE_BUILD_TYPE Debug)
        set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
        if(NOT WIN32)
            set(SANITIZER "none"
                CACHE STRING "Choose sanitizer to enable (Debug build, not supported on Windows): asan, tsan or none")
            set_property(CACHE SANITIZER PROPERTY STRINGS "none" "asan" "tsan")
            if(SANITIZER STREQUAL "asan")
                add_compile_options(-fsanitize=address,undefined)
                add_link_options(-fsanitize=address,undefined)
            elseif(SANITIZER STREQUAL "tsan")
                add_compile_options(-fsanitize=thread,undefined)
                add_link_options(-fsanitize=thread,undefined)
            elseif(SANITIZER STREQUAL "none")
                add_compile_options(-fno-sanitize=address,thread)
            else()
                message(FATAL_ERROR "Unknown sanitizer: ${SANITIZER}")
            endif()
        endif()
    endif()

    if(MSVC)
        add_compile_options(/utf-8)
        add_compile_options(/permissive-)
        add_definitions(-DCRT_SECURE_NO_WARNINGS -DCRT_NONSTDC_NO_WARNINGS)
        add_compile_options(/W4)
    else()
        add_compile_options(-Wall -Wextra)
        # MinGW GCC needs this so inline functions exported with dllexport are still emitted. It is a GCC-only flag
        # (Clang rejects it), so restrict it to GNU on Windows.
        if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            add_compile_options(-fno-keep-inline-dllexport)
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# External dependencies (unified via cmake/ABIXDependencies.cmake)
# ---------------------------------------------------------------------------
include(cmake/ABIXDependencies.cmake)

# ---------------------------------------------------------------------------
# MICS (header-only submodule)
# ---------------------------------------------------------------------------
# Import MICS's own CMake target instead of hardcoding its include directories
# in every subproject. The target also carries HLMD, which MICS.h includes
# directly.
if(NOT TARGET MICS::MICS)
    if(ABIX_INSTALL AND ABIX_INSTALL_BUNDLED_MICS AND NOT DEFINED MICS_INSTALL)
        # ABIXTargets references MICS::MICS, so an installable ABIX package must
        # carry the bundled MICS package too. Do not force a parent project's
        # MICS_INSTALL choice.
        set(MICS_INSTALL ON CACHE BOOL "Install MICS's CMake package")
    endif()
    add_subdirectory(${SKL_ABIX_PROJ_DIR}/MICS ${CMAKE_CURRENT_BINARY_DIR}/MICS)
endif()

# A compile-only probe for the C profile. It includes the whole C++ umbrella
# with the same flags an embedded host uses, but does not link: this is the
# guard that keeps std::mutex / std::condition_variable / std::unordered_map /
# std::string from creeping back into the runtime headers.
if(ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_library(abix_freestanding_profile OBJECT test/freestanding/profile_compile.cpp)
    target_compile_features(abix_freestanding_profile PRIVATE cxx_std_17)
    target_include_directories(abix_freestanding_profile PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(abix_freestanding_profile PRIVATE MICS::MICS)
    target_compile_options(abix_freestanding_profile PRIVATE -ffreestanding -fno-exceptions -fno-rtti)
    if(NOT MSVC)
        target_compile_options(abix_freestanding_profile PRIVATE -nostdlib++)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    enable_testing()
endif()
if(BUILD_TESTING AND ABIX_Catch2_FOUND)
    include(Catch)
    set(SKL_ABIX_HAVE_TEST RunnerBuildsTests ON)
else()
    set(SKL_ABIX_HAVE_TEST RunnerBuildsTests OFF)
    message(STATUS "Tests disabled or Catch2 not found — skipping test runners")
endif()

# Runtime support libraries. The runtime is split by state ownership, not by
# source convenience: each real shared library below owns one kind of process
# state and exports its part of Runtime/RuntimeABI.h or its own C ABI.
#
#   abix-runtime-rcu          one epoch domain, reader registry, module ids
#   abix-runtime-pool         one hash-index slot-buffer recycle bin
#   abix-runtime-search       compiled hash-index build/lookup (stateless)
#   abix-binary               ELF/Mach-O/PE parsing (stateless)
#
# `libabix-runtime` is the aggregate INTERFACE target consumers link
# (`ABIX::runtime`); types and hot-path algorithms remain header-only.
function(abix_add_runtime_library name source export_name)
    add_library(${name} SHARED ${source})
    target_compile_features(${name} PUBLIC cxx_std_17)
    target_include_directories(
        ${name} PUBLIC $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(${name} PUBLIC MICS::MICS)
    if(ABIX_RUNTIME_PROFILE STREQUAL "c")
        target_link_libraries(${name} PUBLIC Threads::Threads)
    endif()
    target_compile_definitions(${name} PRIVATE ABIX_RUNTIME_BUILDING=1)
    if(SKL_RUNTIME_PROFILE STREQUAL "c")
        target_compile_definitions(${name} PUBLIC SKL_ABIX_PROFILE_C=1)
    endif()
    # Where the loadable runtime module is written. This is the one place where
    # Windows and ELF/Mach-O disagree:
    #   * non-Windows: the shared library is a LIBRARY artifact and the build
    #     tree carries a RUNPATH, so build/<config>/lib is enough.
    #   * Windows: the DLL is a RUNTIME artifact and there is no RUNPATH. The
    #     loader only searches the executable's directory and PATH, so the DLL
    #     must sit next to the executables/plugins in build/<config>/bin or
    #     every test fails with STATUS_DLL_NOT_FOUND.
    if(WIN32)
        set(_abix_runtime_module_dir ${CMAKE_BINARY_DIR}/bin)
    else()
        set(_abix_runtime_module_dir ${CMAKE_BINARY_DIR}/lib)
    endif()
    set_target_properties(
        ${name}
        PROPERTIES
            EXPORT_NAME
            ${export_name}
            LIBRARY_OUTPUT_DIRECTORY
            ${_abix_runtime_module_dir}
            RUNTIME_OUTPUT_DIRECTORY
            ${_abix_runtime_module_dir}
            # Import/static libraries are not loaded by the OS, so they stay in
            # lib on every platform.
            ARCHIVE_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/lib
            CXX_VISIBILITY_PRESET
            hidden
            VISIBILITY_INLINES_HIDDEN
            ON
            VERSION
            ${PROJECT_VERSION}
            SOVERSION
            ${ABIX_RUNTIME_ABI_SOVERSION})
    abix_apply_runtime_contract(${name})
endfunction()

abix_add_runtime_library(abix-runtime-rcu ${SKL_ABIX_PROJ_DIR}/src/SKL/ABIX/Runtime/Core.cpp runtime_rcu)
# The writer-side algorithm now lives in this library, so the shared domain must
# always record its counters: a consumer compiled with
# SKL_ABIX_RCU_ENABLE_STATS=1 reads them through the domain it shares with the
# library. The option still controls whether an inline consumer includes the
# diagnostic code; it no longer removes the counters from the process state.
target_compile_definitions(abix-runtime-rcu PRIVATE SKL_ABIX_RCU_ENABLE_STATS=1)
# The allocator table is part of the rcu library; only that TU exports it.
target_compile_definitions(abix-runtime-rcu PRIVATE ABIX_ALLOCATOR_BUILDING=1)
abix_add_runtime_library(abix-runtime-pool ${SKL_ABIX_PROJ_DIR}/src/SKL/ABIX/Runtime/Pool.cpp runtime_pool)
# The slot pool frees through the process-wide allocator implemented by the rcu
# library, so the pool carries an explicit link dependency instead of relying on
# the final executable to provide the symbol.
target_link_libraries(abix-runtime-pool PUBLIC abix-runtime-rcu)

# Hash-index build/lookup. It is a separate deployment unit because it owns no
# process state: it uses the pool for recycled slot buffers and the rcu library
# for the allocator, but its algorithms are stateless.
abix_add_runtime_library(abix-runtime-search ${SKL_ABIX_PROJ_DIR}/src/SKL/ABIX/Runtime/Search.cpp runtime_search)
target_link_libraries(abix-runtime-search PUBLIC abix-runtime-pool)

if(ABIX_RUNTIME_PROFILE STREQUAL "c")
    # A linked, runnable smoke for the profile: lease acquire/release + idle wait,
    # module table registration/reservation, and manifest validation. The
    # executable itself is linked with -nostdlib++.
    add_executable(abix_freestanding_smoke test/freestanding/profile_smoke.cpp)
    target_compile_features(abix_freestanding_smoke PRIVATE cxx_std_17)
    target_include_directories(abix_freestanding_smoke PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(abix_freestanding_smoke PRIVATE abix-runtime-rcu Threads::Threads)
    target_compile_options(
        abix_freestanding_smoke PRIVATE -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics)
    if(NOT MSVC)
        target_link_options(abix_freestanding_smoke PRIVATE -nostdlib++)
    endif()
    set_target_properties(abix_freestanding_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    if(BUILD_TESTING)
        add_test(NAME abix-freestanding-smoke COMMAND abix_freestanding_smoke)
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_custom_target(
            abix_freestanding_size
            COMMAND ${Python3_EXECUTABLE} ${SKL_ABIX_PROJ_DIR}/tools/freestanding_size.py --build-dir
                    ${CMAKE_BINARY_DIR}
            DEPENDS abix-runtime-rcu abix-runtime-pool abix_freestanding_smoke
            USES_TERMINAL)
    endif()
endif()

# Opt-in operator new/delete bridge. This is a STATIC library on purpose: a
# shared-library interposer would be process-wide on ELF and CRT-local on
# Windows, so allocation and deallocation could cross module heaps. Only a
# static/single-CRT application that owns the process may link it.
if(ABIX_BUILD_NEW_BRIDGE)
    add_library(abix-new-bridge STATIC ${SKL_ABIX_PROJ_DIR}/src/SKL/ABIX/Runtime/NewBridge.cpp)
    target_compile_features(abix-new-bridge PUBLIC cxx_std_17)
    target_include_directories(
        abix-new-bridge PUBLIC $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(abix-new-bridge PUBLIC abix-runtime-rcu MICS::MICS)
    set_target_properties(abix-new-bridge PROPERTIES EXPORT_NAME new_bridge)
    add_library(ABIX::new_bridge ALIAS abix-new-bridge)
    abix_apply_runtime_contract(abix-new-bridge)

    # The C-profile test subdirectory is skipped, so cover the bridge with the
    # same standalone probe linked as a freestanding executable here.
    if(BUILD_TESTING AND ABIX_RUNTIME_PROFILE STREQUAL "c")
        add_executable(abix_new_bridge_smoke ${SKL_ABIX_PROJ_DIR}/test/new_bridge/new_bridge_test.cpp)
        target_link_libraries(abix_new_bridge_smoke PRIVATE abix-new-bridge)
        target_compile_definitions(abix_new_bridge_smoke PRIVATE ABIX_NEW_BRIDGE_FREESTANDING=1)
        target_compile_options(
            abix_new_bridge_smoke PRIVATE -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics)
        if(NOT MSVC)
            target_link_options(abix_new_bridge_smoke PRIVATE -nostdlib++)
        endif()
        set_target_properties(abix_new_bridge_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
        add_test(NAME abix-new-bridge-smoke COMMAND abix_new_bridge_smoke)
    endif()
endif()

add_library(libabix-runtime INTERFACE)
target_compile_features(libabix-runtime INTERFACE cxx_std_17)
target_include_directories(
    libabix-runtime INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(libabix-runtime INTERFACE abix-runtime-rcu abix-runtime-pool abix-runtime-search)
if(SKL_RUNTIME_PROFILE STREQUAL "c")
    target_compile_definitions(libabix-runtime INTERFACE SKL_ABIX_PROFILE_C=1)
    target_link_libraries(libabix-runtime INTERFACE Threads::Threads)
endif()
set_target_properties(libabix-runtime PROPERTIES EXPORT_NAME runtime)
add_library(ABIX::runtime ALIAS libabix-runtime)

# Native container parsing. It owns no process state and links no runtime: the
# public `BinaryImage.h` keeps the C++ model and calls the versioned C ABI in
# this library for ELF / Mach-O / PE parsing.
function(abix_add_binary_library name source export_name)
    add_library(${name} SHARED ${source})
    target_compile_features(${name} PUBLIC cxx_std_17)
    target_include_directories(
        ${name} PUBLIC $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_link_libraries(${name} PUBLIC MICS::MICS)
    target_compile_definitions(${name} PRIVATE ABIX_BINARY_BUILDING=1)
    if(WIN32)
        set(_abix_binary_module_dir ${CMAKE_BINARY_DIR}/bin)
    else()
        set(_abix_binary_module_dir ${CMAKE_BINARY_DIR}/lib)
    endif()
    set_target_properties(
        ${name}
        PROPERTIES
            EXPORT_NAME
            ${export_name}
            LIBRARY_OUTPUT_DIRECTORY
            ${_abix_binary_module_dir}
            RUNTIME_OUTPUT_DIRECTORY
            ${_abix_binary_module_dir}
            ARCHIVE_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/lib
            CXX_VISIBILITY_PRESET
            hidden
            VISIBILITY_INLINES_HIDDEN
            ON
            VERSION
            ${PROJECT_VERSION}
            # 0.6.0 keeps the four support libraries on one breaking axis so a
            # runtime ABI bump also relinks the parser. The binary ABI version
            # macro still records the parser contract independently.
            SOVERSION
            ${ABIX_RUNTIME_ABI_SOVERSION})
    abix_apply_runtime_contract(${name})
endfunction()

abix_add_binary_library(abix-binary ${SKL_ABIX_PROJ_DIR}/src/SKL/ABIX/Binary/Binary.cpp binary)
target_link_libraries(libabix-runtime INTERFACE abix-binary)

# ---------------------------------------------------------------------------
# Composable header-only layers.
#
# `ABIX::loader` is the OS module layer: no RCU, no ABIX table, no MICS and no
# `libabix-runtime`. `ABIX::contract` adds the name+sig table view but neither
# the OS loader nor the runtime. `ABIX::dll` composes both with the lifetime
# stack and is the target behind `dll::Object` / `dll::Function`.
# ---------------------------------------------------------------------------
add_library(abix-loader INTERFACE)
target_compile_features(abix-loader INTERFACE cxx_std_17)
target_include_directories(
    abix-loader INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(abix-loader INTERFACE ${CMAKE_DL_LIBS})
set_target_properties(abix-loader PROPERTIES EXPORT_NAME loader)
add_library(ABIX::loader ALIAS abix-loader)

add_library(abix-contract INTERFACE)
target_compile_features(abix-contract INTERFACE cxx_std_17)
target_include_directories(
    abix-contract INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(abix-contract PROPERTIES EXPORT_NAME contract)
add_library(ABIX::contract ALIAS abix-contract)

add_library(abix-lifetime INTERFACE)
target_compile_features(abix-lifetime INTERFACE cxx_std_17)
target_include_directories(
    abix-lifetime INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(abix-lifetime PROPERTIES EXPORT_NAME lifetime)
add_library(ABIX::lifetime ALIAS abix-lifetime)

add_library(abix-wasm INTERFACE)
target_compile_features(abix-wasm INTERFACE c_std_11 cxx_std_17)
target_include_directories(
    abix-wasm INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(abix-wasm PROPERTIES EXPORT_NAME wasm)
add_library(ABIX::wasm ALIAS abix-wasm)

# Convenience target for Lifetime/Rcu.h, whose inline code calls into the
# process-wide RCU domain. The other lifetime headers do not need this.
add_library(abix-lifetime-rcu INTERFACE)
target_link_libraries(abix-lifetime-rcu INTERFACE abix-lifetime abix-runtime-rcu)
set_target_properties(abix-lifetime-rcu PROPERTIES EXPORT_NAME lifetime_rcu)
add_library(ABIX::lifetime_rcu ALIAS abix-lifetime-rcu)

add_library(abix-dll INTERFACE)
target_compile_features(abix-dll INTERFACE cxx_std_17)
target_include_directories(
    abix-dll INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(abix-dll INTERFACE abix-loader abix-contract abix-lifetime libabix-runtime MICS::MICS)
set_target_properties(abix-dll PROPERTIES EXPORT_NAME dll)
add_library(ABIX::dll ALIAS abix-dll)

# Aggregate target. It starts as the composed dll layer and receives the
# format/ABI/metadata/tools libraries below when those optional components are
# built.
add_library(abix INTERFACE)
target_link_libraries(abix INTERFACE abix-dll libabix-runtime)
set_target_properties(abix PROPERTIES EXPORT_NAME ABIX)
add_library(ABIX::ABIX ALIAS abix)

# C ABI consumer targets. `include/SKL/ABIX/CABI/` is the C11-only root:
#
#   ABIX::capi          core: runtime, allocator, owner/lease, module, STD
#   ABIX::capi_binary   + libabix-binary
#   ABIX::capi_search   + libabix-runtime-search
#   ABIX::capi_wasm     header-only WASM profile/codec/contract
#   ABIX::c             aggregate of the four
#
# C++ users keep linking `ABIX::runtime` / `ABIX::ABIX`.
function(abi_add_capi_target name export_name)
    add_library(${name} INTERFACE)
    target_compile_features(${name} INTERFACE c_std_11)
    target_include_directories(
        ${name} INTERFACE $<BUILD_INTERFACE:${SKL_ABIX_INC_DIR}> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    set_target_properties(${name} PROPERTIES EXPORT_NAME ${export_name})
endfunction()

abi_add_capi_target(abix-capi capi)
target_link_libraries(abix-capi INTERFACE abix-runtime-rcu abix-runtime-pool)
add_library(ABIX::capi ALIAS abix-capi)

abi_add_capi_target(abix-capi-binary capi_binary)
target_link_libraries(abix-capi-binary INTERFACE abix-binary)
add_library(ABIX::capi_binary ALIAS abix-capi-binary)

abi_add_capi_target(abix-capi-search capi_search)
target_link_libraries(abix-capi-search INTERFACE abix-runtime-search)
add_library(ABIX::capi_search ALIAS abix-capi-search)

abi_add_capi_target(abix-capi-wasm capi_wasm)
add_library(ABIX::capi_wasm ALIAS abix-capi-wasm)

add_library(abix-c INTERFACE)
target_link_libraries(abix-c INTERFACE abix-capi abix-capi-binary abix-capi-search abix-capi-wasm)
set_target_properties(abix-c PROPERTIES EXPORT_NAME c)
add_library(ABIX::c ALIAS abix-c)

function(abi_add_dll name)
    add_library(${name} SHARED ${SKL_ABIX_PROJ_DIR}/dlls/${name}.cpp)
    target_include_directories(${name} PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(${name} PRIVATE MICS::MICS libabix-runtime)
    # Windows loadable modules (DLLs) must sit next to the executable because the
    # loader has no RUNPATH; non-Windows shared libraries stay in lib. Import and
    # static libraries are not loaded by the OS, so they always stay in lib.
    if(WIN32)
        set(_abix_dll_runtime_dir ${CMAKE_BINARY_DIR}/bin)
        set(_abix_dll_library_dir ${CMAKE_BINARY_DIR}/bin)
    else()
        set(_abix_dll_runtime_dir ${CMAKE_BINARY_DIR}/bin)
        set(_abix_dll_library_dir ${CMAKE_BINARY_DIR}/lib)
    endif()
    set_target_properties(
        ${name}
        PROPERTIES
            PREFIX
            ""
            OUTPUT_NAME
            ${name}
            RUNTIME_OUTPUT_DIRECTORY
            ${_abix_dll_runtime_dir}
            LIBRARY_OUTPUT_DIRECTORY
            ${_abix_dll_library_dir}
            ARCHIVE_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/lib
            CXX_VISIBILITY_PRESET
            hidden
            VISIBILITY_INLINES_HIDDEN
            ON)
    abix_apply_runtime_contract(${name})
    if(NOT WIN32)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_link_options(${name} PRIVATE -Wl,--no-undefined)
        elseif(
            CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND
            (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL
                                                                                             "RelWithDebInfo"))
            add_custom_command(
                TARGET ${name}
                POST_BUILD
                COMMAND dsymutil $<TARGET_FILE:${name}> -o ${CMAKE_BINARY_DIR}/bin/${name}.dSYM
                COMMENT "Generate dSYM file for ${name} on macOS")
        endif()
    endif()
endfunction()

if(BUILD_TESTING)
    abi_add_dll(math_dll)
    abi_add_dll(version_dll)
    abi_add_dll(sigcheck_dll)
    abi_add_dll(resource_dll)
    if(WIN32)
        target_link_libraries(resource_dll PRIVATE ws2_32)
    endif()
    abi_add_dll(callback_dll)
    abi_add_dll(reload_dll_a)
    abi_add_dll(reload_dll_b)
    abi_add_dll(edge_dll)
    abi_add_dll(edge_stdcall_dll)
    abi_add_dll(raw_dll)
    abi_add_dll(raw_bad_table_dll)

    # `hotcache_dll.cpp` is generated (and gitignored), so a plain CMake
    # configure must be able to produce it without the tools/run_build.py
    # wrapper.
    set(SKL_ABIX_HOTCACHE_SOURCE ${SKL_ABIX_PROJ_DIR}/dlls/hotcache_dll.cpp)
    if(NOT EXISTS ${SKL_ABIX_HOTCACHE_SOURCE})
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(NOT Python3_Interpreter_FOUND)
            message(FATAL_ERROR "dlls/hotcache_dll.cpp is missing and Python 3 is required to generate it")
        endif()
        add_custom_command(
            OUTPUT ${SKL_ABIX_HOTCACHE_SOURCE}
            COMMAND ${Python3_EXECUTABLE} ${SKL_ABIX_PROJ_DIR}/tools/gen_hotcache_dll.py
            DEPENDS ${SKL_ABIX_PROJ_DIR}/tools/gen_hotcache_dll.py
            COMMENT "Generating dlls/hotcache_dll.cpp")
        set_source_files_properties(${SKL_ABIX_HOTCACHE_SOURCE} PROPERTIES GENERATED TRUE)
    endif()

    abi_add_dll(hotcache_dll)
    abi_add_dll(closed_dll)
    abi_add_dll(closed_dll_v2)
    abi_add_dll(interface_dll)
    abi_add_dll(owner_dll)
    # Two independently loaded, hidden-visibility DSOs used by
    # rcu_dso_state_test to prove the process-wide runtime state is shared.
    abi_add_dll(runtime_dso_a)
    abi_add_dll(runtime_dso_b)

    # Plugins build straight into bin. Keep a phony umbrella target so a test or
    # benchmark built on its own still pulls in the modules it loads; the target
    # has no command, so it adds no line to the build log.
    set(ABIX_TEST_PLUGIN_TARGETS
        math_dll
        version_dll
        sigcheck_dll
        resource_dll
        callback_dll
        reload_dll_a
        reload_dll_b
        edge_dll
        edge_stdcall_dll
        raw_dll
        raw_bad_table_dll
        hotcache_dll
        closed_dll
        closed_dll_v2
        interface_dll
        owner_dll
        runtime_dso_a
        runtime_dso_b)
    add_custom_target(abix_test_plugins)
    foreach(plugin ${ABIX_TEST_PLUGIN_TARGETS})
        add_dependencies(abix_test_plugins ${plugin})
    endforeach()
endif()

include_directories(${SKL_ABIX_PROJ_DIR})

# ---------------------------------------------------------------------------
# Cross-compiler C ABI acceptance fixture.
#
# The runner in test/cross_compiler/run_matrix.py configures this tree once per
# toolchain and then mixes host, runtime and provider from different builds.
# Keep these targets out of the normal test build: they are an acceptance gate,
# not part of the behaviour suite.
# ---------------------------------------------------------------------------
if(ABIX_BUILD_CROSS_COMPILER_FIXTURE)
    set(_abix_cross_dir ${SKL_ABIX_PROJ_DIR}/test/cross_compiler)

    add_library(abix_cross_provider SHARED ${_abix_cross_dir}/provider.cpp)
    target_include_directories(abix_cross_provider PRIVATE ${SKL_ABIX_INC_DIR} ${_abix_cross_dir})
    target_link_libraries(abix_cross_provider PRIVATE MICS::MICS libabix-runtime)
    set_target_properties(
        abix_cross_provider
        PROPERTIES
            PREFIX
            ""
            OUTPUT_NAME
            abix_cross_provider
            RUNTIME_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/bin
            LIBRARY_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/bin
            ARCHIVE_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/bin
            CXX_VISIBILITY_PRESET
            hidden
            VISIBILITY_INLINES_HIDDEN
            ON)
    abix_apply_runtime_contract(abix_cross_provider)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_options(abix_cross_provider PRIVATE -Wl,--no-undefined)
    endif()

    add_executable(abix_cross_host ${_abix_cross_dir}/host.cpp)
    target_include_directories(abix_cross_host PRIVATE ${SKL_ABIX_INC_DIR} ${_abix_cross_dir})
    target_link_libraries(abix_cross_host PRIVATE MICS::MICS libabix-runtime ${CMAKE_DL_LIBS})
    set_target_properties(abix_cross_host PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_cross_host)

    add_executable(abix_cross_c_consumer ${_abix_cross_dir}/c_consumer.c)
    target_include_directories(abix_cross_c_consumer PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(
        abix_cross_c_consumer PRIVATE abix-runtime-rcu abix-runtime-search abix-binary ${CMAKE_DL_LIBS})
    set_target_properties(
        abix_cross_c_consumer PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin C_STANDARD 11
                                         C_STANDARD_REQUIRED ON)
endif()

# The Catch2 suite uses std::chrono and the default synchronization profile; the
# C profile has its own linked smoke target instead.
if(BUILD_TESTING AND ABIX_Catch2_FOUND AND NOT ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_subdirectory(test)
endif()

if(BUILD_BENCHMARKS AND ABIX_benchmark_FOUND)
    add_subdirectory(bench)
endif()

# Expose compile_commands.json at the build root (the parent of the per-config build directory) for tooling such as
# clangd. A symlink is used where supported; on Windows (no SeCreateSymbolicLinkPrivilege by default) the file is
# refreshed as a copy at build time, because the compiler database is only produced during generation.
#
# The root entry is shared by every build tree under the build root (Release, tsan, ...), so only a tree that actually
# compiles the benchmarks and tests may claim it. Without that rule, configuring a benchmarks-off tree such as the TSAN
# build last would take the database away from the tree that has the bench/test translation units, and clangd would stop
# resolving those files even though a complete database exists next door. Each tree keeps its own database at
# <build>/<config>/compile_commands.json either way.
if(CMAKE_EXPORT_COMPILE_COMMANDS)
    set(_abix_db_covers_bench_and_test ON)
    if(NOT (BUILD_BENCHMARKS AND ABIX_benchmark_FOUND))
        set(_abix_db_covers_bench_and_test OFF)
    endif()
    if(NOT (BUILD_TESTING AND ABIX_Catch2_FOUND))
        set(_abix_db_covers_bench_and_test OFF)
    endif()
    if(_abix_db_covers_bench_and_test OR NOT EXISTS ${CMAKE_BINARY_DIR}/../compile_commands.json)
        if(WIN32)
            add_custom_target(
                abix-compile-commands
                ALL
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/compile_commands.json
                        ${CMAKE_BINARY_DIR}/../compile_commands.json
                COMMENT "Refreshing compile_commands.json at the build root")
        else()
            file(CREATE_LINK ${CMAKE_BINARY_DIR}/compile_commands.json ${CMAKE_BINARY_DIR}/../compile_commands.json
                 SYMBOLIC)
        endif()
    endif()
    unset(_abix_db_covers_bench_and_test)
endif()

# ---------------------------------------------------------------------------
# ABIX CMake package: find_package(ABIX CONFIG REQUIRED)
#
# The runtime target, public headers, license and package metadata are always
# installed. The package is runtime-only; AMC owns its artifact libraries and
# is built as a separate project.
# ---------------------------------------------------------------------------
if(ABIX_INSTALL)
    set(ABIX_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/ABIX")

    # The composable loader/contract layers are exported separately: a
    # loader-only or contract-only consumer must not load the runtime/dll
    # targets, whose interfaces reference MICS.
    install(
        TARGETS abix-loader abix-contract abix-lifetime abix-wasm
        EXPORT ABIXComposableTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    install(
        TARGETS
        abix-runtime-rcu
        abix-runtime-pool
        abix-runtime-search
        libabix-runtime
        abix-binary
        abix-dll
        abix
        abix-c
        abix-capi
        abix-capi-binary
        abix-capi-search
        abix-capi-wasm
        abix-lifetime-rcu
        EXPORT ABIXTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    if(TARGET abix-new-bridge)
        install(
            TARGETS abix-new-bridge
            EXPORT ABIXTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()

    # Keep the installed include tree in the same SKL/... layout as the source
    # tree, so both generated and handwritten headers resolve with one include root.
    install(DIRECTORY ${SKL_ABIX_INC_DIR}/SKL/ABIX DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/SKL)

    install(
        EXPORT ABIXComposableTargets
        FILE ABIXComposableTargets.cmake
        NAMESPACE ABIX::
        DESTINATION ${ABIX_CMAKE_INSTALL_DIR})
    install(EXPORT ABIXTargets FILE ABIXTargets.cmake NAMESPACE ABIX:: DESTINATION ${ABIX_CMAKE_INSTALL_DIR})

    configure_package_config_file(
        ${SKL_ABIX_PROJ_DIR}/cmake/ABIXConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/ABIXConfig.cmake
        INSTALL_DESTINATION ${ABIX_CMAKE_INSTALL_DIR}
        PATH_VARS CMAKE_INSTALL_INCLUDEDIR CMAKE_INSTALL_DATAROOTDIR)

    # v0.6.0 is the composable loader and MICS baseline boundary: a request
    # outside 0.6.x must fail even though the major version is unchanged.
    # SameMinorVersion accepts 0.6.x requests and rejects 0.5.x and 0.7.x.
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/ABIXConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion)

    install(
        FILES ${CMAKE_CURRENT_BINARY_DIR}/ABIXConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/ABIXConfigVersion.cmake
        DESTINATION ${ABIX_CMAKE_INSTALL_DIR})
    install(FILES ${SKL_ABIX_PROJ_DIR}/cmake/owner_handle.json DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/ABIX)
    install(FILES ${SKL_ABIX_PROJ_DIR}/cmake/lease_api.json DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/ABIX)
    install(
        FILES ${SKL_ABIX_PROJ_DIR}/LICENSE ${SKL_ABIX_PROJ_DIR}/THIRD_PARTY_NOTICES.md
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/ABIX)
endif()

find_program(ABIX_PYTHON_EXECUTABLE NAMES python3 python)
if(ABIX_PYTHON_EXECUTABLE)
    # Acceptance gate for the C ABI boundary. This target owns its own nested
    # build trees (one per toolchain) and may be run from any configuration.
    add_custom_target(
        abix-cross-compiler-matrix
        COMMAND ${ABIX_PYTHON_EXECUTABLE} ${SKL_ABIX_PROJ_DIR}/test/cross_compiler/run_matrix.py --root
                ${SKL_ABIX_PROJ_DIR}
        USES_TERMINAL
        COMMENT "Running the cross-compiler C ABI matrix")
endif()
if(BUILD_TESTING AND ABIX_PYTHON_EXECUTABLE)
    add_test(
        NAME abix-cmake-runtime-package-test
        COMMAND
            ${ABIX_PYTHON_EXECUTABLE}
            ${SKL_ABIX_PROJ_DIR}/test/cmake_runtime_package_test.py
            ${SKL_ABIX_PROJ_DIR}
            --cxx
            ${CMAKE_CXX_COMPILER}
            --cc
            ${CMAKE_C_COMPILER})
    set_tests_properties(abix-cmake-runtime-package-test PROPERTIES TIMEOUT 120)
    if(SKL_ABIX_KEEP_TEST_ARTIFACTS)
        set_tests_properties(abix-cmake-runtime-package-test PROPERTIES ENVIRONMENT "KEEP_ARTIFACTS=1")
    endif()
endif()
