/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Register the EBR/RCU benchmark families before Google Benchmark's main runs.
//
// `workload_runner.cpp` owns every EBR benchmark body and registration helper;
// this translation unit only feeds it the detected topology. Keeping it separate
// lets `bench_all` stay a normal Google Benchmark executable (main comes from
// `benchmark::benchmark_main`) instead of the old profile-benchmark main that
// also had to pull in the fast-path and grace sources.

#include "workload_runner.hpp"

namespace {

struct EbrRegistrar {
    EbrRegistrar() {
        const CpuTopology topo = detect_cpu_topology();
        register_ebr_fast_path(topo);
        register_ebr_sync(topo);
#ifdef SKL_ABIX_DEVELOPMENT
        register_ebr_grace(topo);
#endif
        register_ebr_workload(topo);
    }
};

const EbrRegistrar g_ebr_registrar;

}   // namespace
