# The C-profile build skips the Catch2 suite, so the new/delete bridge gets its
# own freestanding probe here. The parent test/CMakeLists.txt only adds this
# directory when the bridge target exists, BUILD_TESTING is on and the profile is C.

if(BUILD_TESTING AND ABIX_RUNTIME_PROFILE STREQUAL "c")
    add_executable(abix_new_bridge_smoke ${CMAKE_CURRENT_SOURCE_DIR}/new_bridge_test.cpp)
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
