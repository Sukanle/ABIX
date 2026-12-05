# Test-support module variants loaded by the behaviour suite and the
# benchmarks. This is not part of the ABIX library build.

function(abi_add_dll name)
    add_library(${name} SHARED ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp)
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
set(SKL_ABIX_HOTCACHE_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/hotcache_dll.cpp)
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
abi_add_dll(legacy_query_dll)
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
    legacy_query_dll
    owner_dll
    runtime_dso_a
    runtime_dso_b)
add_custom_target(abix_test_plugins)
foreach(plugin ${ABIX_TEST_PLUGIN_TARGETS})
    add_dependencies(abix_test_plugins ${plugin})
endforeach()
