find_package(benchmark REQUIRED)
# Every bench target formats its output with fmt (see bench/common/bench_fmt.hpp).
find_package(fmt REQUIRED)

set(BENCH_PROJ_DIR ${CMAKE_CURRENT_SOURCE_DIR})
# `bench_common.hpp` includes `dlls/plugin_path.h`, so the repository root is on
# the bench include path (the test tree has the same include for its fixtures).
set(BENCH_INC_DIR ${SKL_ABIX_INC_DIR} ${BENCH_PROJ_DIR} ${BENCH_PROJ_DIR}/common ${SKL_ABIX_PROJ_DIR})

if(SKL_ABIX_DEVELOPMENT)
    add_compile_definitions(SKL_ABIX_DEVELOPMENT)
endif()

function(abi_finalize_bench name)
    target_include_directories(${name} PRIVATE ${BENCH_INC_DIR})
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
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
endfunction()

# ---------------------------------------------------------------------------
# One Google Benchmark executable for every micro/measurement family.
#
# The old layout built one executable per source file and a second `bench_all`
# unity target that textually included most of them, so every suite existed
# twice and the unity target's main came from the EBR profile harness. Here the
# sources are compiled once and `benchmark::benchmark_main` provides main;
# `ebr/register.cpp` registers the EBR families at static-initialisation time.
# ---------------------------------------------------------------------------
add_executable(
    bench_all
    core/allocator_bench.cpp
    core/atomic_bench.cpp
    core/call_bench.cpp
    core/falseSharing_bench.cpp
    core/lookup_bench.cpp
    core/refcount_bench.cpp
    core/reload_bench.cpp
    core/stress_bench.cpp
    core/text_bench.cpp
    abix/abix_lookup_cross_bench.cpp
    abix/abix_resolve_bench.cpp
    abix/hashindex_bench.cpp
    abix/interface_dispatch_bench.cpp
    abix/interface_lifecycle_bench.cpp
    abix/interface_vtable_bench.cpp
    ebr/register.cpp
    ebr/topology.cpp
    ebr/workload.cpp
    ebr/workload_runner.cpp)
target_link_libraries(bench_all PRIVATE benchmark::benchmark_main fmt::fmt MICS::MICS libabix-runtime)
target_compile_definitions(bench_all PRIVATE ALL_BENCHMARKS)
# GCC can speculatively devirtualise even through a noinline opaque accessor.
# The native virtual-call baseline needs a real vtable dispatch; applying this
# to the aggregate keeps that measurement honest.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(bench_all PRIVATE -fno-devirtualize)
endif()
abi_finalize_bench(bench_all)

# ---------------------------------------------------------------------------
# Standalone chrono probes. These have their own main and are deliberately not
# Google Benchmark programs, so they stay separate from bench_all.
# ---------------------------------------------------------------------------
add_executable(bench_hashindex_build abix/hashindex_build_bench.cpp)
target_link_libraries(bench_hashindex_build PRIVATE fmt::fmt MICS::MICS libabix-runtime)
abi_finalize_bench(bench_hashindex_build)

if(SKL_ABIX_DEVELOPMENT)
    add_executable(bench_rcu_probe probe/advance_probe.cpp)
    target_link_libraries(bench_rcu_probe PRIVATE fmt::fmt MICS::MICS libabix-runtime)
    target_compile_definitions(bench_rcu_probe PRIVATE SKL_ABIX_RCU_ENABLE_STATS=1)
    abi_finalize_bench(bench_rcu_probe)
endif()
