set(TEST_PROJ_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(TEST_INC_DIR ${SKL_ABIX_INC_DIR} ${TEST_PROJ_DIR} ${TEST_PROJ_DIR}/common)

# The root CMakeLists.txt builds only ABIX itself. Everything in this directory
# is test or test-support build and lives in its own subdirectory:
#
#   ../dlls/          module variants the suite and benchmarks load
#   cross_compiler/   cross-compiler acceptance fixture (BUILD_TESTING=OFF)
#   freestanding/     C-profile compile probe and linked smoke
#   new_bridge/       C-profile operator new/delete bridge probe
include_directories(${SKL_ABIX_PROJ_DIR})

if((BUILD_TESTING OR BUILD_BENCHMARKS) AND NOT ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_subdirectory(${SKL_ABIX_PROJ_DIR}/dlls ${CMAKE_CURRENT_BINARY_DIR}/dlls)
endif()
if(ABIX_BUILD_CROSS_COMPILER_FIXTURE)
    add_subdirectory(cross_compiler)
endif()
if(ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_subdirectory(freestanding)
endif()
if(TARGET abix-new-bridge AND BUILD_TESTING AND ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_subdirectory(new_bridge)
endif()

# ---------------------------------------------------------------------------
# Catch2 behaviour suite. The C profile and builds without Catch2 skip it; the
# C-profile probes above still run.
# ---------------------------------------------------------------------------
if(BUILD_TESTING AND ABIX_Catch2_FOUND AND NOT ABIX_RUNTIME_PROFILE STREQUAL "c")

    # Configure one Catch2 executable. Windows plugins are built into bin next to
    # the executables that load them; non-Windows plugins stay in lib and are found
    # through dll_path().
    function(abi_configure_test_target name)
        target_include_directories(${name} PRIVATE ${TEST_INC_DIR})
        target_link_libraries(${name} PRIVATE Catch2::Catch2WithMain MICS::MICS libabix-runtime)
        set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
        if(NOT (ARGC GREATER 1 AND ARGV1 STREQUAL "NO_RUNTIME_FLAGS"))
            abix_apply_runtime_contract(${name})
        endif()
        if(TARGET abix_test_plugins)
            add_dependencies(${name} abix_test_plugins)
        endif()
        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin"
           AND (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo"))
            add_custom_command(
                TARGET ${name}
                POST_BUILD
                COMMAND dsymutil $<TARGET_FILE:${name}> -o ${CMAKE_BINARY_DIR}/bin/${name}.dSYM
                COMMENT "Generate dSYM file for ${name} on macOS")
        endif()
        catch_discover_tests(${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endfunction()

    # ---------------------------------------------------------------------------
    # Independent consumption checks.
    #
    # These executables deliberately link only one composable target. If the target
    # or its headers pull in libabix-runtime, the link fails; check_no_runtime.py
    # then adds the explicit ldd/otool assertion from the release checklist.
    # ---------------------------------------------------------------------------
    add_library(abix_loader_link_plugin SHARED loader/link_only_plugin.cpp)
    target_compile_features(abix_loader_link_plugin PRIVATE cxx_std_17)
    set_target_properties(
        abix_loader_link_plugin
        PROPERTIES
            PREFIX
            ""
            OUTPUT_NAME
            abix_loader_link_plugin
            RUNTIME_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/bin
            LIBRARY_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/lib
            ARCHIVE_OUTPUT_DIRECTORY
            ${CMAKE_BINARY_DIR}/lib)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_options(abix_loader_link_plugin PRIVATE -Wl,--no-undefined)
    endif()

    add_executable(abix_loader_link_test loader/link_only_test.cpp)
    target_link_libraries(abix_loader_link_test PRIVATE ABIX::loader)
    set_target_properties(abix_loader_link_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_loader_link_test)
    add_test(NAME abix-loader-link-only COMMAND abix_loader_link_test $<TARGET_FILE:abix_loader_link_plugin>)

    add_executable(abix_contract_link_test contract/link_only_test.cpp)
    target_link_libraries(abix_contract_link_test PRIVATE ABIX::contract)
    set_target_properties(abix_contract_link_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_contract_link_test)
    add_test(NAME abix-contract-link-only COMMAND abix_contract_link_test)

    add_executable(abix_lifetime_link_test lifetime/link_only_test.cpp)
    target_link_libraries(abix_lifetime_link_test PRIVATE ABIX::lifetime)
    set_target_properties(abix_lifetime_link_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_lifetime_link_test)
    add_test(NAME abix-lifetime-link-only COMMAND abix_lifetime_link_test)

    add_executable(abix_wasm_test wasm/wasm_test.cpp)
    target_link_libraries(abix_wasm_test PRIVATE ABIX::wasm)
    set_target_properties(abix_wasm_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_wasm_test)
    add_test(NAME abix-wasm-codec COMMAND abix_wasm_test)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(
            NAME abix-wasm-vectors COMMAND ${Python3_EXECUTABLE} ${TEST_PROJ_DIR}/wasm/check_vectors.py --out-dir
                                           ${CMAKE_CURRENT_BINARY_DIR}/tmp/wasm-vectors)
        add_test(
            NAME abix-composable-no-runtime
            COMMAND
                ${Python3_EXECUTABLE}
                ${TEST_PROJ_DIR}/loader/check_no_runtime.py
                --binary
                $<TARGET_FILE:abix_loader_link_test>
                --binary
                $<TARGET_FILE:abix_contract_link_test>
                --binary
                $<TARGET_FILE:abix_lifetime_link_test>
                --binary
                $<TARGET_FILE:abix_wasm_test>)
    endif()

    # ---------------------------------------------------------------------------
    # Default test suite: every test that shares the production compile contract.
    #
    # One binary means one registration per test case. The old layout built a
    # standalone executable per source file and then compiled a second `test_all`
    # unity binary over a subset, so those cases ran twice and the rest had a
    # dedicated process each.
    # ---------------------------------------------------------------------------
    set(ABIX_TEST_SOURCES
        # core primitives
        core/atomic_test.cpp
        core/mem_test.cpp
        # ABI model, metadata and binary format
        model/binary_image_test.cpp
        model/bootstrap_test.cpp
        model/builtin_types_test.cpp
        model/closed_test.cpp
        model/compatibility_test.cpp
        model/hash_test.cpp
        model/map_test.cpp
        model/type_registry_test.cpp
        model/fnsig_test.cpp
        model/mics_test.cpp
        # dynamic library lifecycle
        dll/basic_test.cpp
        dll/callback_test.cpp
        dll/concurrency_test.cpp
        dll/guarded_call_test.cpp
        dll/edge_test.cpp
        dll/lookup_test.cpp
        dll/raw_test.cpp
        dll/options_test.cpp
        dll/reload_test.cpp
        dll/resource_test.cpp
        dll/unicode_path_test.cpp
        dll/version_test.cpp
        # composable loader and contract layers
        loader/module_test.cpp
        contract/view_test.cpp
        lifetime/lifetime_test.cpp
        # interface, lease and owner contracts
        interface/capacity_test.cpp
        interface/interface_dispatch_test.cpp
        interface/interface_dll_test.cpp
        interface/legacy_query_test.cpp
        interface/interface_abi_test.cpp
        interface/interface_module_test.cpp
        interface/lease_abi_test.cpp
        interface/lease_pin_test.cpp
        interface/module_table_test.cpp
        interface/owner_abi_test.cpp
        interface/owner_dll_test.cpp
        # RCU, reclamation and runtime state
        rcu/pool_test.cpp
        rcu/rcu_dso_state_test.cpp
        rcu/rcu_enter_race_test.cpp
        rcu/rcu_reclaim_test.cpp
        # error identity and propagation
        error/error_code_test.cpp
        error/error_flow_test.cpp
        error/error_test.cpp
        # logging and STD contract
        logging/logging_test.cpp
        std/std_contract_test.cpp)

    # The optional EPCD compatibility fixture needs an external header tree.
    find_path(
        SKL_ABIX_EPCD_INCLUDE_DIR
        NAMES SKL/EPCD/Core/ErrorCode.h
        HINTS ENV EPCD_INCLUDE_DIR "${PROJECT_SOURCE_DIR}/../EPCD/include")
    if(SKL_ABIX_EPCD_INCLUDE_DIR)
        list(APPEND ABIX_TEST_SOURCES error/epcd_compat_test.cpp)
    else()
        message(STATUS "EPCD headers not found; skipping the optional EPCD compatibility fixture")
    endif()

    add_executable(test_all ${ABIX_TEST_SOURCES})
    abi_configure_test_target(test_all)
    target_link_libraries(test_all PRIVATE abix-interface-abi)
    # The deterministic RT-02 regression uses the enter hook; enabling it for the
    # suite only adds a null check on the read path, which is irrelevant to tests.
    target_compile_definitions(test_all PRIVATE SKL_ABIX_RCU_TEST_HOOKS=1)
    if(SKL_ABIX_EPCD_INCLUDE_DIR)
        target_include_directories(test_all PRIVATE ${SKL_ABIX_EPCD_INCLUDE_DIR})
    endif()

    # ---------------------------------------------------------------------------
    # Compile-time variants. These cannot share the default binary because the
    # macro changes a header-visible policy, not just a runtime value.
    # ---------------------------------------------------------------------------
    add_executable(rcu_stats_test rcu/rcu_stats_test.cpp)
    abi_configure_test_target(rcu_stats_test)
    target_compile_definitions(rcu_stats_test PRIVATE SKL_ABIX_RCU_ENABLE_STATS=1)

    # A different reader-table size than libabix-runtime must be rejected by the
    # layout probe, not used to index the library's Domain.
    add_executable(rcu_layout_mismatch_test rcu/rcu_layout_mismatch_test.cpp)
    abi_configure_test_target(rcu_layout_mismatch_test)
    target_compile_definitions(rcu_layout_mismatch_test PRIVATE SKL_ABIX_RCU_MAX_READERS=1024)

    # The manifest's C spelling must stay valid C. This is a separate C target
    # because test_all is C++ and would not catch a C++-only construct in
    # CABI/Module.h.
    add_executable(module_abi_c_test interface/module_abi_c_test.c)
    target_include_directories(module_abi_c_test PRIVATE ${SKL_ABIX_INC_DIR})
    set_target_properties(
        module_abi_c_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin C_STANDARD 11 C_STANDARD_REQUIRED
                                     ON)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        # The umbrella is the C ABI contract; reject any C++-only construct that
        # slips into an included header.
        target_compile_options(module_abi_c_test PRIVATE -pedantic-errors)
    endif()
    add_test(NAME abix-module-abi-c COMMAND module_abi_c_test)

    # The Interface lifecycle C ABI must be usable from C11: catalog, control,
    # register/find, lease and unregister, with no C++ in the header.
    add_executable(interface_lifecycle_c_test interface/interface_abi_c_test.c)
    target_include_directories(interface_lifecycle_c_test PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(interface_lifecycle_c_test PRIVATE abix-interface-abi)
    set_target_properties(
        interface_lifecycle_c_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin C_STANDARD 11
                                              C_STANDARD_REQUIRED ON)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(interface_lifecycle_c_test PRIVATE -pedantic-errors -Werror)
    endif()
    add_test(NAME abix-interface-lifecycle-c COMMAND interface_lifecycle_c_test)

    # String encoding is a C ABI contract: the negative cases must be written in C,
    # because a C++ text<E> only proves the C++ wrapper.
    add_executable(string_encoding_c_test std/string_encoding_test.c)
    target_include_directories(string_encoding_c_test PRIVATE ${SKL_ABIX_INC_DIR})
    set_target_properties(
        string_encoding_c_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin C_STANDARD 11
                                          C_STANDARD_REQUIRED ON)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(string_encoding_c_test PRIVATE -pedantic-errors)
    endif()
    add_test(NAME abix-string-encoding-c COMMAND string_encoding_c_test)

    add_executable(string_typed_test std/string_typed_test.cpp)
    target_include_directories(string_typed_test PRIVATE ${SKL_ABIX_INC_DIR})
    set_target_properties(
        string_typed_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin CXX_STANDARD 17
                                     CXX_STANDARD_REQUIRED ON)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(string_typed_test PRIVATE -pedantic-errors)
    endif()
    add_test(NAME abix-string-typed COMMAND string_typed_test)

    add_executable(logging_single_thread_test logging/logging_single_thread_test.cpp)
    abi_configure_test_target(logging_single_thread_test)

    if(ABIX_ENABLE_QUILL_TEST)
        if(ABIX_QUILL_ROOT AND NOT TARGET quill::quill)
            add_subdirectory(${ABIX_QUILL_ROOT} ${CMAKE_BINARY_DIR}/quill EXCLUDE_FROM_ALL)
        endif()
        if(NOT TARGET quill::quill)
            find_package(quill CONFIG QUIET)
        endif()
        if(TARGET quill::quill)
            add_executable(logging_quill_test logging/logging_quill_test.cpp)
            abi_configure_test_target(logging_quill_test NO_RUNTIME_FLAGS)
            target_link_libraries(logging_quill_test PRIVATE quill::quill)
        else()
            message(WARNING "ABIX_ENABLE_QUILL_TEST=ON but quill::quill was not found; set ABIX_QUILL_ROOT")
        endif()
    endif()

    # ---------------------------------------------------------------------------
    # Process-wide allocator ABI. Each mode is a separate process because the table
    # is set-once and the first allocation seals the default path.
    # ---------------------------------------------------------------------------
    add_executable(abix_allocator_test allocator/allocator_test.cpp)
    target_include_directories(abix_allocator_test PRIVATE ${SKL_ABIX_INC_DIR} ${SKL_ABIX_PROJ_DIR})
    target_link_libraries(abix_allocator_test PRIVATE MICS::MICS libabix-runtime)
    set_target_properties(abix_allocator_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    abix_apply_runtime_contract(abix_allocator_test)
    add_dependencies(abix_allocator_test math_dll)
    add_test(NAME abix-allocator-default COMMAND abix_allocator_test default)
    add_test(NAME abix-allocator-persistent COMMAND abix_allocator_test persistent)
    add_test(NAME abix-allocator-split COMMAND abix_allocator_test split)
    add_test(NAME abix-allocator-late COMMAND abix_allocator_test late)
    add_test(NAME abix-allocator-invalid COMMAND abix_allocator_test invalid)
    add_test(NAME abix-allocator-mics COMMAND abix_allocator_test mics)

    # Opt-in process-wide operator new/delete bridge. Built only when the bridge
    # target exists; the probe installs its allocator before its first allocation.
    if(TARGET abix-new-bridge)
        add_executable(abix_new_bridge_test new_bridge/new_bridge_test.cpp)
        target_include_directories(abix_new_bridge_test PRIVATE ${SKL_ABIX_INC_DIR})
        target_link_libraries(abix_new_bridge_test PRIVATE abix-new-bridge)
        set_target_properties(abix_new_bridge_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
        abix_apply_runtime_contract(abix_new_bridge_test)
        add_test(NAME abix-new-bridge COMMAND abix_new_bridge_test)
    endif()

    # ---------------------------------------------------------------------------
    # ABIX-STD v0.4.0 cross-language conformance
    #
    # One native library is consumed by C, C++, Rust and Zig. Rust/Zig are
    # optional: the fixture reports a skip when the host lacks the compiler.
    # ---------------------------------------------------------------------------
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

        # The RCU reader publish/exit memory orders are easy to change by accident and
        # hard to catch with a stress test. This exhaustive TSO model runs in
        # milliseconds and also verifies that Domain.h still uses the orders it models.
        add_test(
            NAME abix-rcu-tso-check COMMAND ${Python3_EXECUTABLE} ${TEST_PROJ_DIR}/rcu/rcu_tso_check.py --header
                                            ${SKL_ABIX_INC_DIR}/SKL/ABIX/RCU/Domain.h)
        set_tests_properties(abix-rcu-tso-check PROPERTIES TIMEOUT 30)

        # Freeze the C ABI export list. The `ABIX::c` surface is small; a new
        # dynamic symbol is an ABI decision, not an implementation detail.
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            find_program(ABIX_NM_EXECUTABLE NAMES nm llvm-nm)
            if(ABIX_NM_EXECUTABLE)
                add_test(
                    NAME abix-c-api-symbols
                    COMMAND
                        ${Python3_EXECUTABLE}
                        ${TEST_PROJ_DIR}/c_api/check_symbols.py
                        --nm
                        ${ABIX_NM_EXECUTABLE}
                        --rcu
                        $<TARGET_FILE:abix-runtime-rcu>
                        --pool
                        $<TARGET_FILE:abix-runtime-pool>
                        --search
                        $<TARGET_FILE:abix-runtime-search>
                        --binary
                        $<TARGET_FILE:abix-binary>
                        --interface
                        $<TARGET_FILE:abix-interface-abi>)
            endif()
        endif()

        # `include/SKL/ABIX/CABI/` is the C11-only root. Every header must compile
        # on its own as C11; the compile is the gate, not a token grep.
        add_test(
            NAME abix-cabi-c11 COMMAND ${Python3_EXECUTABLE} ${TEST_PROJ_DIR}/c_api/check_c11.py --include-dir
                                       ${SKL_ABIX_INC_DIR} --cc ${CMAKE_C_COMPILER})
        set_tests_properties(abix-cabi-c11 PROPERTIES TIMEOUT 120)

        # The Interface contract records are C ABI; the polymorphic forwarding
        # layer is header-only and must stay that way.
        add_test(
            NAME abix-interface-inline-only
            COMMAND ${Python3_EXECUTABLE} ${TEST_PROJ_DIR}/interface/check_inline_only.py --include-dir
                    ${SKL_ABIX_INC_DIR})
        set_tests_properties(abix-interface-inline-only PROPERTIES TIMEOUT 30)

        # The installed lease/owner metadata is generated from these headers and
        # consumed by AMC; a stale ABI version makes the two sides disagree.
        add_test(
            NAME abix-metadata-lockstep
            COMMAND
                ${Python3_EXECUTABLE}
                ${TEST_PROJ_DIR}/interface/check_metadata.py
                --include-dir
                ${SKL_ABIX_INC_DIR}
                --cmake-dir
                ${SKL_ABIX_PROJ_DIR}/cmake
                --cc
                ${CMAKE_C_COMPILER})
        set_tests_properties(abix-metadata-lockstep PROPERTIES TIMEOUT 30)
    else()
        message(STATUS "Python 3 not found; skipping the ABIX-STD conformance fixture")
    endif()
endif()

# Acceptance gate for the C ABI boundary. This target owns its own nested
# build trees (one per toolchain) and may be run from any configuration.
find_program(ABIX_PYTHON_EXECUTABLE NAMES python3 python)
if(ABIX_PYTHON_EXECUTABLE)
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
