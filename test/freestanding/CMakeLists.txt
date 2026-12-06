# Freestanding C-profile probes: a compile-only guard plus a linked smoke.

# A compile-only probe for the C profile. It includes the whole C++ umbrella
# with the same flags an embedded host uses, but does not link: this is the
# guard that keeps std::mutex / std::condition_variable / std::unordered_map /
# std::string from creeping back into the runtime headers.
if(ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_library(abix_freestanding_profile OBJECT ${CMAKE_CURRENT_SOURCE_DIR}/profile_compile.cpp)
    target_compile_features(abix_freestanding_profile PRIVATE cxx_std_17)
    target_include_directories(abix_freestanding_profile PRIVATE ${SKL_ABIX_INC_DIR})
    target_link_libraries(abix_freestanding_profile PRIVATE MICS::MICS)
    target_compile_options(abix_freestanding_profile PRIVATE -ffreestanding -fno-exceptions -fno-rtti)
    if(NOT MSVC)
        target_compile_options(abix_freestanding_profile PRIVATE -nostdlib++)
    endif()

    # A linked, runnable smoke for the profile: lease acquire/release + idle wait,
    # module table registration/reservation, and manifest validation. The
    # executable itself is linked with -nostdlib++.
    add_executable(abix_freestanding_smoke ${CMAKE_CURRENT_SOURCE_DIR}/profile_smoke.cpp)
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
