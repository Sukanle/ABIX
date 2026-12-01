set(TEST_PROJ_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(TEST_INC_DIR ${SKL_ABIX_INC_DIR} ${TEST_PROJ_DIR})

function(abi_add_test name)
    add_executable(${name} ${TEST_PROJ_DIR}/${name}.cpp)
    target_include_directories(${name} PRIVATE ${TEST_INC_DIR})
    target_link_libraries(${name} PRIVATE Catch2::Catch2WithMain MICS::MICS libabix-runtime)
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    if(NOT (ARGC GREATER 1 AND ARGV1 STREQUAL "NO_RUNTIME_FLAGS"))
        abix_apply_runtime_contract(${name})
    endif()
    if(
        CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND
        (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL
                                                                                     "RelWithDebInfo"))
        add_custom_command(
            TARGET ${name}
            POST_BUILD
            COMMAND dsymutil $<TARGET_FILE:${name}> -o ${CMAKE_BINARY_DIR}/bin/${name}.dSYM
            COMMENT "Generate dSYM file for ${name} on macOS")
    endif()
    catch_discover_tests(${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endfunction()

abi_add_test(basic_test)
abi_add_test(resource_test)
abi_add_test(callback_test)
abi_add_test(version_test)
abi_add_test(lookup_test)
abi_add_test(reload_test)
abi_add_test(edge_test)
abi_add_test(error_test)
abi_add_test(error_code_test)
abi_add_test(error_flow_test)

# Optional EPCD compatibility test. ABIX never depends on EPCD at runtime; this
# target only checks that the shared error identity stays binarily compatible.
find_path(
    SKL_ABIX_EPCD_INCLUDE_DIR
    NAMES SKL/EPCD/Core/ErrorCode.h
    HINTS ENV EPCD_INCLUDE_DIR "${PROJECT_SOURCE_DIR}/../EPCD/include")
if(SKL_ABIX_EPCD_INCLUDE_DIR)
    abi_add_test(epcd_compat_test)
    target_include_directories(epcd_compat_test PRIVATE ${SKL_ABIX_EPCD_INCLUDE_DIR})
else()
    message(STATUS "EPCD headers not found; skipping optional epcd_compat_test")
endif()
abi_add_test(builtin_types_test)
abi_add_test(mics_test)
abi_add_test(closed_test)
abi_add_test(logging_test)
abi_add_test(logging_single_thread_test)
target_compile_definitions(logging_single_thread_test PRIVATE ABIX_LOG_THREAD_SAFE=0)

if(ABIX_ENABLE_QUILL_TEST)
    if(ABIX_QUILL_ROOT AND NOT TARGET quill::quill)
        add_subdirectory(${ABIX_QUILL_ROOT} ${CMAKE_BINARY_DIR}/quill EXCLUDE_FROM_ALL)
    endif()
    if(NOT TARGET quill::quill)
        find_package(quill CONFIG QUIET)
    endif()
    if(TARGET quill::quill)
        abi_add_test(logging_quill_test NO_RUNTIME_FLAGS)
        target_link_libraries(logging_quill_test PRIVATE quill::quill)
    else()
        message(WARNING "ABIX_ENABLE_QUILL_TEST=ON but quill::quill was not found; set ABIX_QUILL_ROOT")
    endif()
endif()

abi_add_test(rcu_reclaim_test)
# RT-02: the test-only enter hook forces a writer advance into the exact window
# between the epoch read and the thread-slot publish.
abi_add_test(rcu_enter_race_test)
target_compile_definitions(rcu_enter_race_test PRIVATE SKL_ABIX_RCU_TEST_HOOKS=1)
abi_add_test(rcu_dso_state_test)
# Advancement diagnostics are compiled out of the default build, so their wiring
# needs a translation unit that forces them on. This is the only target that does.
abi_add_test(rcu_stats_test)
target_compile_definitions(rcu_stats_test PRIVATE SKL_ABIX_RCU_ENABLE_STATS=1)
abi_add_test(concurrency_test)
abi_add_test(bootstrap_test)
abi_add_test(metadata_registry_test)
abi_add_test(interface_dispatch_test)
abi_add_test(interface_module_test)
abi_add_test(lease_abi_test)
abi_add_test(std_contract_test)
abi_add_test(owner_abi_test)
abi_add_test(interface_dll_test)
abi_add_test(owner_dll_test)
abi_add_test(hash_test)
abi_add_test(compatibility_test)
abi_add_test(map_test)
abi_add_test(atomic_test)
abi_add_test(binary_image_test)
abi_add_test(pool_test)

# --- Unity build: all tests in a single executable ---
add_executable(test_all ${TEST_PROJ_DIR}/test_all.cpp)
target_include_directories(test_all PRIVATE ${TEST_INC_DIR})
target_link_libraries(test_all PRIVATE Catch2::Catch2WithMain MICS::MICS libabix-runtime)
set_target_properties(test_all PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
abix_apply_runtime_contract(test_all)
foreach(
    plugin
    math_dll
    version_dll
    sigcheck_dll
    resource_dll
    callback_dll
    reload_dll_a
    reload_dll_b
    edge_dll
    edge_stdcall_dll
    hotcache_dll
    closed_dll
    closed_dll_v2
    interface_dll
    owner_dll
    runtime_dso_a
    runtime_dso_b)
    add_custom_command(
        TARGET test_all
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/plugins/${plugin} ${CMAKE_BINARY_DIR}/bin
        COMMENT "Stage plugin ${plugin} for test_all")
endforeach()
catch_discover_tests(test_all WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# --- ABIX-STD v0.4.0 cross-language conformance ---
# One native library is consumed by C, C++, Rust and Zig. Rust/Zig are
# optional: the fixture reports a skip when the host lacks the compiler.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    set(_abix_std_conformance_command
        ${Python3_EXECUTABLE} ${TEST_PROJ_DIR}/conformance/run_std_conformance.py --root ${SKL_ABIX_PROJ_DIR} --cxx
        ${CMAKE_CXX_COMPILER})
    if(CMAKE_C_COMPILER)
        list(APPEND _abix_std_conformance_command --cc ${CMAKE_C_COMPILER})
    endif()
    find_program(ABIX_CONFORMANCE_RUSTC_EXECUTABLE rustc)
    if(ABIX_CONFORMANCE_RUSTC_EXECUTABLE)
        list(APPEND _abix_std_conformance_command --rustc ${ABIX_CONFORMANCE_RUSTC_EXECUTABLE})
    endif()
    find_program(ABIX_CONFORMANCE_ZIG_EXECUTABLE zig)
    if(ABIX_CONFORMANCE_ZIG_EXECUTABLE)
        list(APPEND _abix_std_conformance_command --zig ${ABIX_CONFORMANCE_ZIG_EXECUTABLE})
    endif()
    add_test(NAME abix-std-conformance COMMAND ${_abix_std_conformance_command})
    set_tests_properties(abix-std-conformance PROPERTIES TIMEOUT 240)
    if(SKL_ABIX_KEEP_TEST_ARTIFACTS)
        set_tests_properties(abix-std-conformance PROPERTIES ENVIRONMENT "KEEP_ARTIFACTS=1")
    endif()
else()
    message(STATUS "Python 3 not found; skipping the ABIX-STD conformance fixture")
endif()
