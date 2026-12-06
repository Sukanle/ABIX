# Cross-compiler C ABI acceptance fixture. Configured by
# test/cross_compiler/run_matrix.py with BUILD_TESTING=OFF.

if(ABIX_BUILD_CROSS_COMPILER_FIXTURE)
    set(_abix_cross_dir ${CMAKE_CURRENT_SOURCE_DIR})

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
