# ABIX Benchmark & Performance Analysis

<p align="center">
  <a href="benchmark_zh.md">中文</a> · English
</p>

<details>

<summary>Contents</summary>

- [1. Scope and Overview](#1-scope-and-overview)
- [2. What Is Measured](#2-what-is-measured)
- [3. Workload Semantics](#3-workload-semantics)
- [4. Measurement Environment and Reproduction](#4-measurement-environment-and-reproduction)
- [5. Representative Results (Cross-Platform)](#5-representative-results-cross-platform)
- [6. Where the Cross-Platform Differences Come From](#6-where-the-cross-platform-differences-come-from)
- [7. Analysis Method](#7-analysis-method)
- [8. Configuration Guidance](#8-configuration-guidance)
- [9. Limitations](#9-limitations)
- [10. Full Benchmark Suite](#10-full-benchmark-suite)
- [11. References](#11-references)

</details>

> This document records the benchmark scope, method, and conclusions that can be checked against the current source tree. Section 5 compares **Windows and Linux**, which run on **the same physical machine** (dual boot), so the differences come from the operating system, toolchain, and build only — not from hardware. Every throughput value is a platform-specific observation, not a cross-machine guarantee, and must not be quoted without its platform, compiler, and workload model.

Agent-efficiency benchmarking (TROI) is a separate concern and is documented in the AMC repository's [troi.md](https://github.com/Sukanle/AMC/blob/main/docs/ai/troi.md).

## 1. Scope and Overview

- ABIX targets **read-mostly** workloads: many readers execute short read-side critical sections while a small number of writers perform `retire()` and `synchronize()`.
- `bench_all` covers atomics, calls, lookup, plugin reload, EBR fast paths, grace periods, false sharing, and EBR workloads.
- `BM_EBR_SyncPhase` isolates synchronization cost. `BM_EBR_Workload/role_based` is the more representative N-readers/one-writer model.
- AMC extraction, `.abix` serialization, compatibility analysis, and generated metadata registration are build/control-plane operations. They are not included in these DLL-call or EBR hot-path measurements, and this document makes no latency claim for them.
- `synthetic_mixed` keeps total work fixed across thread counts and is suitable for scalability comparisons. `role_based` changes the writer operation count as readers are added; it models role separation, but is not a fixed-work scaling curve.
- **Measurement protocol**: the numbers here come from `tools/run_bench.py` — **one process per family** with `--benchmark_repetitions=5`, reported as mean ± sd. The EBR/RCU families share the process-wide `rcu::Domain`, and a family measured after the others reads several times slower (`BM_EBR_SyncPhase/1T` spans roughly 6 ns alone in a process to ~1 µs after a full run), so isolating each family in its own process is the only form that is comparable across platforms and commits.
- **The qualitative cross-platform result**: ABIX hot-path costs (atomic load/store/inc, the EBR bracket, `Domain` enter/exit, call overhead, false sharing) land within ±10% on both platforms and are decided by the chip and cache coherence; **plugin loading and reload** are decided by the operating system loader, where the same ABIX code is 3–21× faster on Linux than on Windows (section 5.4). Quoting either class without saying which one it is will mislead.

## 2. What Is Measured

### EBR / Micro-RCU

| Layer             | Benchmarks                                  | Purpose                                                          |
| ----------------- | ------------------------------------------- | ---------------------------------------------------------------- |
| Fast path         | `BM_EBR_EnterExit`, `BM_EBR_ProtectedLoad`  | Basic reader entry/exit and protected-load cost                  |
| Synchronization   | `BM_EBR_SyncPhase`                          | Contention and scaling of `synchronize()`                        |
| Reclamation       | `BM_EBR_GracePeriod`, `BM_EBR_ReclaimBatch` | Grace-period and reclamation costs                               |
| Role workload     | `BM_EBR_Workload/synthetic_mixed`           | Same complete schedule on every thread; fixed total work         |
| Role workload     | `BM_EBR_Workload/role_based`                | N readers plus one writer; target usage model                    |
| Microarchitecture | False-sharing and atomic-contention tests   | Evidence for shared writes, atomic RMW, and cache-line isolation |

### ABIX other paths

`bench_all` also contains call overhead, linear-vs-HashIndex lookup crossover, ABI resolve, reload, and DLL benchmarks. Regression baselines for the process-wide allocator (`BM_Allocator_*` / `BM_Mem_*`), reference counting (`BM_RefCount/*`), handle text (`BM_Text/*`), HashIndex hit/miss/hot rebuild (`BM_HashIndex_Lookup*`, `BM_HashIndex_Rebuild`), and EBR reader slots / thread churn (`BM_EBR_ReaderSlotClaimRelease`, `BM_EBR_ThreadChurn`) live in the same executable. Their metrics are different and should not be merged into one overall ranking; the two platforms are compared per category in section 5.

## 3. Workload Semantics

`workload_runner` defines `read_heavy`, `balanced`, and `write_heavy` schedules. `synthetic_mixed` uses 10,000,000 total operations for every tested thread count, comprising 9,000,000 reads, 900,000 retires, and 100,000 synchronizations:

```text
synthetic_mixed: 10,000,000 total ops at every thread count
read_heavy:      9,000,000 reads + 900,000 retires + 100,000 syncs
```

In `role_based`, only thread 0 performs retire/sync work and the other threads perform reads. A decreasing retire/sync count as the thread count increases is therefore expected behavior, not a benchmark failure. Use `synthetic_mixed` for fixed-work scaling and `role_based` for the real role split. Running `bench_all` directly prints a workload validation table first, and the `synthetic_mixed` block ends with `✓ All counts match — synthetic mixed is truly fixed-work.`, which is the self-check for that semantic.

## 4. Measurement Environment and Reproduction

### 4.1 Platforms

Both platforms are **the same physical machine** (dual boot), with identical CPU, memory, and mainboard:

| Item             | Windows 11                                                                    | CachyOS Linux                                    |
| ---------------- | ----------------------------------------------------------------------------- | ------------------------------------------------ |
| OS               | Windows 11 Pro `10.0.26300`                                                   | CachyOS (Arch-based), kernel `7.2.9-2-cachyos`   |
| CPU              | Intel Core i7-14700K (Raptor Lake-S)                                          | same                                             |
| Cores            | 8 P-core + 12 E-core, **hyper-threading off** → 20 logical / 20 physical      | same                                             |
| Max frequency    | P-core 5500 MHz / E-core 4300 MHz                                             | same                                             |
| Caches           | L2 28 MiB, L3 33 MiB                                                          | same                                             |
| Memory           | 64 GiB DDR5                                                                   | same                                             |
| Mainboard        | MSI PRO Z790-P WIFI (MS-7E06)                                                 | same                                             |
| NUMA             | 1 node                                                                        | same                                             |
| Compiler         | g++ 16.2.0 (MSYS2 UCRT64)                                                     | g++ 16.2.1                                       |
| Frequency policy | High-performance power plan                                                   | `intel_pstate`, governor `performance`, Turbo on |
| Benchmark        | Google Benchmark v1.9.5 (§5.1–5.9); v1.10.0 (§5.10–5.11)                      | same                                             |
| Build            | Release (`-O3 -DNDEBUG`), Ninja                                               | same                                             |
| ABIX options     | `SKL_ABIX_DEVELOPMENT=OFF`                                                    | same                                             |
| RCU layout       | `sizeof(rcu_domain)=192` (3 cache lines), `epoch alignas=64`, `epoch_batch=8` | same                                             |

Sections 5.1–5.6 come from the 2026-10-18 Windows/Linux dual-boot collection; the three affinity modes in section 5.7 were re-collected on Linux on 2026-11-29 (commit `834c5c4`, governor=`performance`, `--repetitions 5`, default `--benchmark_min_time=0.5s`, one process per family).

Both compared platforms are **x86-64**. ABIX's binary capability layer already covers AArch64 — ELF `EM_AARCH64`, Mach-O `CPU_TYPE_ARM64` and PE `0xaa64` all map to `Architecture::arm64`, and the `.abix` `arch` field includes aarch64 (see [`docs/abix/abix.md`](../abix/abix.md)). The AArch64 build and the full benchmark suite were verified to run end-to-end on an Apple Silicon laptop (**MacBook Air M4, 16 GB, fanless — no active cooling**), so **portability is confirmed**; but **this document reports no ARM performance numbers**:

> That machine's OS, memory size and thermal budget differ too far from the two x86-64 platforms compared in section 5 for its absolute throughput to have any reference value.

ARM data collection is follow-up work, planned as:

- (a) an AArch64 vs x86-64 throughput comparison on dedicated ARM and x86 Linux servers, where the ISA comparison actually holds;
- (b) a benchmark run on an **M4 Max 32 GB** platform.

Once measured, the "where the differences come from" table in section 6 has to be re-confirmed per architecture, in particular the allocator slope of `BM_EBR_ReclaimBatch` and the memory-order cost of the atomic paths.

### 4.2 Measurement preconditions

Confirm these three before quoting anything from section 5:

1. **Fixed frequency**: on Linux the governor must be `performance`. Otherwise Google Benchmark prints `***WARNING*** CPU scaling is enabled`, and short-run coefficients of variation reach 29–44%, which cannot establish any percentage claim. With a fixed frequency and `repetitions=5`, almost every entry below has sd under 1% of its mean.
2. **Hyper-threading off, load taken on physical cores**: 20 logical CPUs = 8 P-cores + 12 E-cores. `threads:32` and the 20T workload entries already fill or exceed the physical core count, and `threads:32` is oversubscription — read it as degradation only, not as a scalability ceiling.
3. **Explicit CPU affinity**: `tools/run_bench.py --pin` controls the child processes' CPU set:
   - `--pin auto` / `--pin p` (the default): restrict them to the 8 P-cores (identified by `cpufreq/cpuinfo_max_freq` on Linux and `EfficiencyClass` on Windows);
   - `--pin e`: restrict them to the 12 E-cores;
   - `--pin all` (same as `--pin off`): leave the scheduler alone (all 20 logical CPUs available);
   - `--pin <list>`: pin explicitly.
     > **Note that `--pin 0-20`, `--pin all` and `--pin off` are equivalent**: only CPUs 0–19 are online and the kernel ignores non-existent CPUs in the mask; do not pin to fewer cores than the thread count when comparing scalability.

### 4.3 Reproduction command

```bash
python tools/run_build.py                    # build (skip when reusing an existing Release build)

# Full run: one process per family, 5 repetitions, JSON per family under build/bench/
python tools/run_bench.py --repetitions 5

# One family, with and without P-core pinning
python tools/run_bench.py BM_EBR_SyncPhase --pin auto --repetitions 5
python tools/run_bench.py BM_EBR_SyncPhase --pin all  --repetitions 5

# The three affinity modes of section 5.7 (separate output dirs, so the JSONs do not overwrite each other)
python tools/run_bench.py --pin all --repetitions 5 --out build/bench/all   # C20
python tools/run_bench.py --pin p   --repetitions 5 --out build/bench/p     # P8 (CPUs 0-7)
python tools/run_bench.py --pin e   --repetitions 5 --out build/bench/e     # E12 (CPUs 8-19)
```

`run_bench.py` discovers families through `bench_all --benchmark_list_tests`; every Google Benchmark suite is linked into `bench_all`, so no standalone executable is run by default. Each family JSON carries a `context` block (`cpu_scaling_enabled`, `aslr_enabled`, `load_avg`, `mhz_per_cpu`, cache topology) that can be checked against the preconditions above.

### 4.4 Epoch Batch: B8 / B16, and B8 / B1

`SKL_ABIX_RCU_EPOCH_BATCH=8` and `SKL_ABIX_RCU_EPOCH_BATCH=16` builds both run the 20T role-based workloads. **That measurement was taken with CPU scaling enabled, and repeated short runs showed coefficients of variation of roughly 29–44%** — not enough to establish which is faster, or a fixed percentage gain. A fixed-frequency re-measurement is needed before making that claim.

`SKL_ABIX_RCU_EPOCH_BATCH=1` was measured separately, because it decides **how quickly a swapped-out module image is reclaimed** (Windows, Defender real-time protection off, warm page cache, the two builds interleaved, 5 rounds × 3 repetitions):

| Benchmark                                                               |    batch 8 |    batch 1 |                 |
| ----------------------------------------------------------------------- | ---------: | ---------: | --------------- |
| `BM_Reload_AlternatingPaths`                                            |    17.3 µs |    85.9 µs | **4.97×**       |
| `BM_Reload_SamePath`                                                    |    3.62 µs |    3.47 µs | unchanged       |
| `BM_Reload_LoadFreeA` (loader primitive; identical code in both builds) |    41.3 µs |    41.1 µs | identical       |
| `BM_EBR_Synchronize`                                                    |       7 ns |      15 ns | +8 ns per call  |
| `BM_EBR_TryCollect_Empty`                                               |      10 ns |      10 ns | unchanged       |
| `BM_EBR_ReclaimBatch/10000`                                             | 239–259 µs | 236–238 µs | same total work |

`BM_Reload_LoadFreeA` runs identical code in both builds, so the `AlternatingPaths` gap can only come from **unload timing**: with batch=8 the other module stays mapped and the next `LoadLibrary` is just a reference-count bump (8.6 µs/reload); with batch=1 it is unmapped, so every reload pays a full map (43 µs/reload ≈ that 41 µs primitive). `BM_EBR_GracePeriod/*` changes **shape, not cost**: with batch=8 only every 8th `synchronize()` advances the epoch, so the benchmark mostly measures `retire`; with batch=1 it measures the full in-place grace period (1M retired objects ≈ 1 ms). The total reclamation work is the same either way.

**Conclusion for the default**: epoch batch is a **module-unload-delay** policy, not just an amortization knob, so the default stays at 8. Index-slot array reclamation no longer depends on it: `Domain::retire_eager()` + `synchronize_eager()` reclaim that class on the next call (see "two reclamation latencies" in [ABIX API](../abix/api.md)), so a reload can reuse its predecessor's index buffer while the module keeps its batched delay.

## 5. Representative Results (Cross-Platform)

Sections 5.1–5.6 use the 5-repetition aggregate mean of `cpu_time` (ns/op unless noted), one process per family; section 5.7 uses `real_time` instead (see that section). The "ratio" column is Windows ÷ Linux, so **a value above 1 means Linux is faster**.

> **Collections.** Sections 5.1–5.6 are the 2026-10-18 Windows/Linux cross-platform baseline; section 5.7 is the three-mode (C20/P8/E12) refresh on Linux from 2026-11-29 (commit `834c5c4`), section 5.8 is the hot-path refresh after the reader fast-path change, section 5.10 is the Windows refresh at the same implementation point (2026-12-03, commit `5643504`), and section 5.11 separates the checked, bound and raw call variants on the Linux reference host (2026-12-04, commit `a3bccfd`). The 2026-11-29 reader fast-path fixes changed the RCU read side from acquire/release plus a growing reader list to a seq_cst handshake plus fixed slots, so `BM_EBR_EnterExit`, `BM_EBR_ProtectedLoad`, `BM_EBR_ReaderScalability`, `BM_ABIX_HandleRcuBracket`, `BM_ABIX_Call`, `BM_ABIX_Call_Stamped` and related reader/bracket numbers are not comparable with the old values in 5.1/5.2; use 5.7 for the pre-change baseline, 5.8 for the current Linux reader/bracket rows, and 5.10 for the current Windows rows.

### 5.1 EBR fast path, synchronization, and reclamation

| Benchmark                                              | Windows 11 | CachyOS Linux | Ratio |
| ------------------------------------------------------ | ---------: | ------------: | ----: |
| `BM_EBR_EnterExit` (1T)                                |      0.527 |         0.477 | 1.10× |
| `BM_EBR_ProtectedLoad`                                 |      0.569 |         0.473 | 1.20× |
| `BM_EBR_Synchronize`                                   |      6.390 |         6.692 | 0.95× |
| `BM_EBR_TryCollect_Empty`                              |      4.801 |         4.729 | 1.02× |
| `BM_EBR_ReaderScalability/threads:1`                   |      0.544 |         0.474 | 1.15× |
| `BM_EBR_ReaderScalability/threads:20`                  |      0.739 |         0.699 | 1.06× |
| `BM_EBR_ReaderScalability/threads:32` (oversubscribed) |      0.793 |         0.737 | 1.08× |
| `BM_EBR_GracePeriod/1000000`                           |    125,000 |       124,723 | 1.00× |
| `BM_EBR_ReclaimBatch/1`                                |     77.009 |        37.585 | 2.05× |
| `BM_EBR_ReclaimBatch/10000`                            |    322,323 |       163,129 | 1.98× |

`BM_EBR_SyncPhase` per thread count (ns/op):

| Threads       |    1T |     2T |      4T |      8T |       10T |       20T |
| ------------- | ----: | -----: | ------: | ------: | --------: | --------: |
| Windows 11    | 6.445 | 89.460 | 267.334 | 771.659 | 1,104.911 | 2,831.283 |
| CachyOS Linux | 6.410 | 71.771 | 245.918 | 848.761 |   979.485 | 3,135.634 |

Observations:

- **The 1T entry matches bare synchronization** (Linux 6.410 vs `BM_EBR_Synchronize` 6.692), which is the evidence that with one process per family the 1T `SyncPhase` carries almost no reader-slot overhead. 1T→20T grows by roughly **440× (Windows) to 489× (Linux)**, near-linear and slightly super-linear: the cost of `synchronize()` grows with the number of participating threads, not with the amount of work.
- The Linux per-step marginal cost (added time per extra thread) is 65 ns for 1T→2T, 87 ns/thread for 2T→4T, 151 ns/thread for 4T→8T, 65 ns/thread for 8T→10T, and **216 ns/thread for 10T→20T**. The last segment is the largest, consistent with threads landing on E-cores once the 8 P-cores are used up, and with extra cross-cluster cache-line migration.
- `BM_EBR_GracePeriod` settles at **0.125 ns per item** from 10K upward, identical on both platforms — that branch is ABIX's own linear traversal/reclamation cost with no platform calls in it. The non-monotonic 10/100 entries (fixed overhead dominates at small batches) do not change that conclusion.
- `BM_EBR_ReclaimBatch` costs per item: Linux settles at **16.3 ns/item** for batches ≥ 100, Windows oscillates between **24 and 32 ns/item**. Each item is one `new int(42)` plus a deferred `delete`, so the slope is essentially the platform allocator's path cost. **Linearity** is a property of ABIX (both platforms are linear); the **slope** is the platform's.

### 5.2 Atomics and call overhead

> This Windows/Linux collection predates the reader fast-path fixes in §5.7 and the later name `strcmp` in the call fast path. It is retained as historical platform data; use §5.8 for the current Linux x86-64 call cost (5.10 ns on C20/P8) and §5.10 for the current Windows rows.

| Benchmark                      | Windows 11 | CachyOS Linux | Ratio |
| ------------------------------ | ---------: | ------------: | ----: |
| `BM_Raw_Load_U32`              |      0.095 |         0.093 | 1.02× |
| `BM_StdAtomic_Load_U32`        |      0.186 |         0.186 | 1.00× |
| `BM_ABIX_Atomic_Load_U32`      |      0.191 |         0.186 | 1.03× |
| `BM_Raw_Inc_U32`               |      1.350 |         1.367 | 0.99× |
| `BM_StdAtomic_Inc_U32`         |      3.325 |         3.351 | 0.99× |
| `BM_ABIX_Atomic_Inc_U32`       |      3.391 |         3.354 | 1.01× |
| `BM_DirectCall`                |      0.093 |         0.093 | 1.00× |
| `BM_FunctionPointerCall`       |      0.092 |         0.093 | 0.99× |
| `BM_StdFunctionCall`           |      0.757 |         0.935 | 0.81× |
| `BM_ABIX_Call`                 |      2.763 |         3.069 | 0.90× |
| `BM_ABIX_Call_Raw`             |      1.551 |         1.121 | 1.38× |
| `BM_ABIX_Call_Stamped`         |      2.396 |         2.102 | 1.14× |
| `BM_ABIX_HandleRcuBracket`     |      1.641 |         1.676 | 0.98× |
| `BM_Domain_EnterExit_Instance` |      0.539 |         0.482 | 1.12× |

The atomic abstraction layer (`raw` / `std::atomic` / ABIX `util::atomic`) costs nothing extra, and all three land in the same band on both platforms; call-path costs are likewise consistent. The remaining differences (`StdFunctionCall`, `ABIX_Call`, `ABIX_Call_Raw`) are in the 0.2–0.4 ns range, i.e. compiler and code-layout variation, not a platform result.

Multi-threaded contention (16T, ns/op):

| Benchmark                            | Windows 11 | CachyOS Linux |
| ------------------------------------ | ---------: | ------------: |
| `BM_Atomic_Inc_Contention`           |    113.351 |       108.714 |
| `BM_Atomic_IncShared`                |     97.461 |       129.875 |
| `BM_Atomic_PerThread_Inc` (unpadded) |     88.675 |       113.228 |
| `BM_Atomic_Load_Contention`          |      0.193 |         0.211 |

`Inc_Contention` (contending on one variable) agrees on both platforms, while `IncShared` and `PerThread_Inc` are 28–34% slower on Linux at 8T/16T. This is **not yet resolved**; the two candidates are core placement (the Windows Thread Director tends to keep such threads on P-cores, while Linux does not distinguish P/E) and cross-core round trips on a shared cache line. Core placement alone cannot explain it: `IncShared` is already 34% slower at 8T, before the thread count exceeds the P-core count, while `PerThread_Inc` is level at 8T. Re-running the two families with `--pin auto` versus `--pin all` separates the two.

### 5.3 Lookup and resolution

| Benchmark                   |    Windows 11 | CachyOS Linux |         Ratio |
| --------------------------- | ------------: | ------------: | ------------: |
| `BM_FindIndex_Only`         |         7.010 |         4.929 |         1.42× |
| `BM_Resolve_WithEBR`        |         7.282 |         5.920 |         1.23× |
| `BM_Resolve_Linear`         |       206.055 |       203.585 |         1.01× |
| `BM_Resolve_Linear_80_20`   |       206.055 |       211.948 |         0.97× |
| `BM_Resolve_Linear_Random`  |       110.491 |       107.428 |         1.03× |
| `BM_Hash_Name_6ch` / `16ch` | 1.959 / 5.218 | 2.384 / 6.202 | 0.82× / 0.84× |
| `BM_HashIndex_Build/1K`     |       945.870 |       817.695 |         1.16× |
| `BM_HashIndex_Build/16K`    |    49,517.368 |    47,796.133 |         1.04× |

`BM_ABIX_LookupCross` (standalone executable), hash index versus linear scan:

| Distribution / table size | Windows hash | Windows linear | Linux hash | Linux linear |
| ------------------------- | -----------: | -------------: | ---------: | -----------: |
| uniform 16K               |       14.753 |      1,569.475 |     13.872 |    1,549.567 |
| uniform 1K                |        9.452 |        110.910 |      9.252 |      110.415 |
| uniform 64                |        7.917 |         22.810 |      7.883 |       22.161 |
| zipf 16K                  |        6.313 |         36.663 |      6.544 |       35.924 |
| zipf 64                   |        6.348 |         18.583 |      6.066 |       17.722 |

The ratios agree across platforms (uniform 16K about 106×/112×, zipf 16K about 5.8×/5.5×, uniform 64 about 2.9×/2.8×), with the same direction and order of magnitude: the HashIndex advantage concentrates in large uniform tables and narrows under a zipf distribution where the hot set is small.

**A protocol correction that matters**: `BM_FindIndex_Only` and `BM_Resolve_WithEBR` used to call `snprintf` every iteration to build the name, which polluted them by about 14 ns (the two benchmarks read nearly identical, about 21 ns). After pre-formatting they dropped to **7.0 / 7.3 ns** (Windows) and **4.9 / 5.9 ns** (Linux), which is what made the EBR bracket marginal cost visible at all. Historical numbers (about 21 ns, and about 218 ns for `BM_Resolve_Linear`) must not be used as lookup-cost baselines; the same 16K ratio (`BM_Resolve_Linear` ÷ `BM_FindIndex_Only`) moved from about 10× to **29× (Windows) / 41× (Linux)**. The cost of the EBR bracket should be quoted from **direct measurement** (`BM_ABIX_HandleRcuBracket` ≈ 1.6–1.7 ns standalone; `BM_ABIX_Resolve`'s `rcu_on − rcu_off` marginal is about 1.0 ns on Windows and about 0.6 ns on Linux), never back-derived from the `WithEBR` minus `FindIndex_Only` difference.

### 5.4 Reload and plugin loading (decided by the OS loader)

| Benchmark                                   | Windows 11 | CachyOS Linux |     Ratio |
| ------------------------------------------- | ---------: | ------------: | --------: |
| `BM_Reload_SamePath`                        |  3,652.350 |       172.089 | **21.2×** |
| `BM_Reload_SamePath_BoundedReclaim`         |  3,716.511 |       182.745 |     20.3× |
| `BM_Reload_AlternatingPaths`                | 18,499.049 |     2,817.197 |      6.6× |
| `BM_Reload_AlternatingPaths_WithPathLookup` | 18,582.755 |     3,396.309 |      5.5× |
| `BM_Reload_AlternatingPaths_BoundedReclaim` | 92,071.783 |    21,075.295 |      4.4× |
| `BM_Reload_LoadOnly`                        | 39,006.000 |     8,560.285 |      4.6× |
| `BM_Reload_FreeOnly`                        |  6,194.196 |     2,275.568 |      2.7× |
| `BM_Reload_LoadFreeA`                       | 43,504.791 |    10,393.826 |      4.2× |
| `BM_Reload_RetireSync`                      |     47.942 |        17.314 |      2.8× |
| `BM_Object_LoadUnload`                      | 11,927.960 |     3,374.650 |      3.5× |

This is the largest cross-platform difference in the suite, and the ABIX code on that path is identical (`Object::load` → platform load primitive → build index → publish → grace period). Only the platform primitive changes:

- Linux uses `dlopen`/`dlclose`, and **reopening the same path hits ld.so's already-loaded fast path** — which is exactly what `BM_Reload_SamePath` measures (repeatedly reloading one `.so`);
- Windows uses `LoadLibrary`/`FreeLibrary`, which walks the full loader path every time (relocations, TLS, image section handling) while holding the Loader Lock.

The gap narrows with how much the run can stay on the already-loaded fast path: 21× for the same path, 6.6× for alternating two modules, 4.4× for bounded reclaim on alternating paths (the grace-period portion is platform-independent, so the larger its share, the smaller the overall ratio). Consequences:

- The absolute values of `reload` and `Object::load/unload` **must state their platform**; cross-platform comparisons should use same-platform relative values instead (the `SamePath`-to-`AlternatingPaths` ratio, or the `_BoundedReclaim` overhead multiplier).
- "Reload cost is dominated by mapping" and "moving the write lock out of load/grace-period removes a latency spike rather than improving throughput" both hold on either platform: on Linux `LoadOnly` (8.56 µs) is 82% of `LoadFreeA` (10.39 µs), again dominated by loading.

### 5.5 False sharing

| Benchmark                      |    1T |     16T | Platform |
| ------------------------------ | ----: | ------: | -------- |
| `BM_FalseSharing_Padded`       | 3.346 |   3.817 | Linux    |
| `BM_FalseSharing_Padded`       | 3.422 |   3.633 | Windows  |
| `BM_FalseSharing_Adjacent`     | 3.371 | 118.126 | Linux    |
| `BM_FalseSharing_Adjacent`     | 3.340 | 111.719 | Windows  |
| `BM_FalseSharing_WritePacked`  | 0.186 |   0.284 | Linux    |
| `BM_FalseSharing_WriteAligned` | 0.186 |   0.281 | Linux    |

- Increment (RMW) case: at 16T, adjacent 118.126 versus padded 3.817, about **31×** — padding works (Windows is also 31×).
- Write case: at 16T, packed 0.284 versus aligned 0.281, **no distinguishable penalty**. The same holds on Windows, so it is not a platform-specific scheduling or cache effect; it is more likely that the benchmark does not construct actual cross-core contention on one cache line. **This entry stays "under investigation" on both platforms** and must not be read as "padding is unnecessary for writes".

### 5.6 EBR workload throughput (items/s)

| Model / threads                         |      1T |        8T |        20T |
| --------------------------------------- | ------: | --------: | ---------: |
| `synthetic_mixed/read_heavy` (Linux)    | 293.6 M |   164.8 M |    137.7 M |
| `synthetic_mixed/read_heavy` (Windows)  | 194.0 M |   165.9 M |    133.9 M |
| `synthetic_mixed/balanced` (Linux)      | 207.9 M |   157.7 M |    152.7 M |
| `synthetic_mixed/balanced` (Windows)    | 173.5 M |   180.6 M |    156.4 M |
| `synthetic_mixed/write_heavy` (Linux)   | 182.0 M |   140.6 M |    157.0 M |
| `synthetic_mixed/write_heavy` (Windows) | 162.3 M |   179.3 M |    156.3 M |
| `role_based/read_heavy` (Linux)         | 163.3 M | 4,495.5 M | 13,145.4 M |
| `role_based/read_heavy` (Windows)       | 155.1 M |   4,850 M |   15,800 M |
| `role_based/balanced` (Linux)           | 140.1 M | 4,146.0 M | 12,802.8 M |
| `role_based/balanced` (Windows)         | 132.7 M |   4,720 M |   13,910 M |

- **`synthetic_mixed` gains nothing from parallelism at fixed work**: 20T is slightly _slower_ than 1T (Linux read_heavy 293.6 → 137.7 M). The bottleneck is retire/sync contention, not available cores — **adding threads to a fixed-work EBR load only adds coordination cost**. The 20T entries agree across platforms (within 3%); at 8T Windows is up to 28% faster (`write_heavy` 140.6 versus 179.3 M, `balanced` 157.7 versus 180.6 M; `read_heavy` is level), the same direction as the contention difference in section 5.2 (Windows is faster when exactly the 8 P-cores are used), and is likewise unresolved.
- **`role_based` scales with read threads**: 1T→20T is about 80–100×, the same order as the thread count (readers only do enter/exit, with no coordination). Windows is 8–17% faster at 20T, from the same source as the contention difference in section 5.2 (at 20T some threads necessarily land on E-cores).
- **One unexplained difference**: the 1T entries of `synthetic_mixed` are 12–51% faster on Linux, while the 20T entries agree (within 3%). Every other 1T benchmark in the same collection is within ±10%, so "higher frequency" cannot explain it uniformly. **Compare workload 1T absolute values within one platform only**; sd is tiny (1T read_heavy totals 0.43 M), so this is not noise.

### 5.7 CPU Affinity Refresh (Linux: C20 / P8 / E12)

The i7-14700K is a hybrid design with 8 P-cores and 12 E-cores. This section holds everything else fixed and varies only the CPU affinity mask:

- **C20** = `--pin all`: all 20 logical CPUs schedulable (no affinity);
- **P8** = `--pin p`: CPUs 0–7, the eight P-cores;
- **E12** = `--pin e`: CPUs 8–19, the twelve E-cores.

The data comes from the Linux-only collection on 2026-11-29 16:26–17:29 (commit `834c5c4`, governor=`performance`, `--repetitions 5`, one process per family, default `--benchmark_min_time=0.5s`); the commands are in section 4.3. Values are the 5-repetition aggregate mean of `real_time`: single-threaded rows equal `cpu_time`, while multi-threaded rows use wall time because that is what reflects oversubscription and cross-cluster cost. `P8/C20` and `E12/C20` are cost ratios, so **a value above 1 means that configuration is slower**.

**Single-threaded hot paths (ns/op)**

| Benchmark                      |   C20 |    P8 |    E12 | P8/C20 | E12/C20 |
| ------------------------------ | ----: | ----: | -----: | -----: | ------: |
| `BM_ABIX_Atomic_Load_U32`      | 0.190 | 0.188 |  0.233 |   0.99 |    1.23 |
| `BM_ABIX_Atomic_Inc_U32`       | 3.409 | 3.416 |  4.553 |   1.00 |    1.34 |
| `BM_Atomic_CAS_U32`            | 5.045 | 5.045 |  5.033 |   1.00 |    1.00 |
| `BM_DirectCall`                | 0.093 | 0.094 |  0.117 |   1.01 |    1.25 |
| `BM_StdFunctionCall`           | 1.306 | 1.323 |  1.467 |   1.01 |    1.12 |
| `BM_ABIX_Call_Raw`             | 1.139 | 1.124 |  1.634 |   0.99 |    1.43 |
| `BM_ABIX_Call`                 | 9.093 | 9.013 | 11.672 |   0.99 |    1.28 |
| `BM_ABIX_HandleRcuBracket`     | 8.182 | 8.083 |  9.689 |   0.99 |    1.18 |
| `BM_EBR_EnterExit`             | 6.332 | 6.424 |  9.688 |   1.01 |    1.53 |
| `BM_Domain_EnterExit_Instance` | 8.972 | 9.007 | 10.516 |   1.00 |    1.17 |
| `BM_Strcmp_ShortName`          | 1.222 | 1.211 |  3.036 |   0.99 |    2.48 |

**Allocator and handle text (ns/op)**

| Benchmark                         |       C20 |        P8 |       E12 | P8/C20 | E12/C20 |
| --------------------------------- | --------: | --------: | --------: | -----: | ------: |
| `BM_Malloc_Free`                  |     3.536 |     3.610 |     5.384 |   1.02 |    1.52 |
| `BM_Allocator_AllocFree`          |     4.014 |     4.074 |     8.457 |   1.02 |    2.11 |
| `BM_Allocator_AllocFreeTemporary` |     4.157 |     4.149 |     8.695 |   1.00 |    2.09 |
| `BM_Allocator_Aligned64`          |     7.444 |     7.483 |    10.800 |   1.01 |    1.45 |
| `BM_Mem_CreateDestroy`            |     4.073 |     4.036 |     8.935 |   0.99 |    2.19 |
| `BM_Mem_CreateDestroyTemporary`   |     4.091 |     4.077 |     8.711 |   1.00 |    2.13 |
| `BM_Allocator_Batch/16`           |    83.622 |    84.038 |   147.731 |   1.00 |    1.77 |
| `BM_Allocator_Batch/256`          | 3,170.276 | 3,198.084 | 5,111.057 |   1.01 |    1.61 |
| `BM_Text/owned_assign`            |     4.164 |     4.167 |     8.675 |   1.00 |    2.08 |
| `BM_Text/std_assign`              |     6.360 |     6.267 |     8.215 |   0.99 |    1.29 |
| `BM_Text/owned_assign_reuse`      |     4.120 |     4.162 |     8.646 |   1.01 |    2.10 |
| `BM_Text/std_assign_reuse`        |     3.351 |     3.340 |     4.436 |   1.00 |    1.32 |

**Lookup, resolution and HashIndex (ns/op)**

| Benchmark                                    |        C20 |         P8 |        E12 | P8/C20 | E12/C20 |
| -------------------------------------------- | ---------: | ---------: | ---------: | -----: | ------: |
| `BM_FindIndex_Only`                          |      4.843 |      4.877 |      8.879 |   1.01 |    1.83 |
| `BM_Resolve_WithEBR`                         |     10.991 |     11.009 |     13.673 |   1.00 |    1.24 |
| `BM_Resolve_Linear`                          |    204.283 |    203.738 |    871.516 |   1.00 |    4.27 |
| `BM_Resolve_Linear_80_20`                    |    210.242 |    208.781 |    829.964 |   0.99 |    3.95 |
| `BM_Resolve_Linear_Random`                   |    108.186 |    108.228 |    384.812 |   1.00 |    3.56 |
| `BM_HashIndex_Build/1K`                      |    709.399 |    716.554 |  1,545.889 |   1.01 |    2.18 |
| `BM_HashIndex_Build/16K`                     | 47,472.026 | 47,905.908 | 66,818.421 |   1.01 |    1.41 |
| `BM_HashIndex_LookupHit/64`                  |      2.927 |      2.926 |      4.833 |   1.00 |    1.65 |
| `BM_HashIndex_LookupHit/16384`               |      3.395 |      3.430 |      6.482 |   1.01 |    1.91 |
| `BM_HashIndex_LookupMiss/64`                 |      1.307 |      1.312 |      2.706 |   1.00 |    2.07 |
| `BM_HashIndex_LookupMiss/16384`              |      1.105 |      1.135 |      2.105 |   1.03 |    1.91 |
| `BM_HashIndex_Rebuild/4096`                  |  4,008.491 |  4,054.912 |  7,163.487 |   1.01 |    1.79 |
| `BM_HashIndex_Rebuild/16384`                 | 47,935.408 | 48,245.101 | 65,244.564 |   1.01 |    1.36 |
| `BM_ABIX_LookupCross/uniform/hash_index/16K` |     14.589 |     14.471 |     24.887 |   0.99 |    1.71 |
| `BM_ABIX_LookupCross/uniform/linear/16K`     |  1,577.676 |  1,573.483 |  5,045.833 |   1.00 |    3.20 |

**Reference counting (ns/op)**

| Benchmark                     |     C20 |      P8 |     E12 | P8/C20 | E12/C20 |
| ----------------------------- | ------: | ------: | ------: | -----: | ------: |
| `BM_RefCount/abix_ref`        |   0.373 |   0.377 |   0.599 |   1.01 |    1.60 |
| `BM_RefCount/abix_shared/1T`  |   6.714 |   6.764 |   8.577 |   1.01 |    1.28 |
| `BM_RefCount/abix_shared/8T`  | 131.058 | 117.505 | 152.520 |   0.90 |    1.16 |
| `BM_RefCount/abix_shared/16T` | 232.902 | 227.979 | 325.713 |   0.98 |    1.40 |
| `BM_RefCount/std_shared/1T`   |   9.388 |   9.381 |  12.493 |   1.00 |    1.33 |
| `BM_RefCount/std_shared/8T`   | 178.256 | 172.157 | 273.941 |   0.97 |    1.54 |
| `BM_RefCount/std_shared/16T`  | 319.702 | 321.690 | 573.818 |   1.01 |    1.79 |

**EBR fast path and reader slots (ns/op)**

| Benchmark                           |         C20 |          P8 |         E12 | P8/C20 | E12/C20 |
| ----------------------------------- | ----------: | ----------: | ----------: | -----: | ------: |
| `BM_EBR_ReaderScalability/1T`       |       6.339 |       6.356 |       9.571 |   1.00 |    1.51 |
| `BM_EBR_ReaderScalability/8T`       |      54.778 |      47.349 |      81.024 |   0.86 |    1.48 |
| `BM_EBR_ReaderScalability/16T`      |      63.768 |      38.332 |      82.675 |   0.60 |    1.30 |
| `BM_EBR_ReaderScalability/20T`      |      70.116 |      38.134 |      71.996 |   0.54 |    1.03 |
| `BM_EBR_ReaderScalability/32T`      |      59.109 |      39.225 |      64.066 |   0.66 |    1.08 |
| `BM_EBR_ReaderSlotClaimRelease/1T`  |      23.127 |      23.062 |      27.994 |   1.00 |    1.21 |
| `BM_EBR_ReaderSlotClaimRelease/16T` |   4,960.176 |   4,907.549 |   9,076.416 |   0.99 |    1.83 |
| `BM_EBR_ThreadChurn/1T`             |  13,046.371 |   8,885.735 |  16,397.573 |   0.68 |    1.26 |
| `BM_EBR_ThreadChurn/16T`            | 138,485.901 | 129,594.865 | 248,252.829 |   0.94 |    1.79 |

**EBR sync, grace period and reclamation (ns/op)**

| Benchmark                             |         C20 |          P8 |         E12 | P8/C20 | E12/C20 |
| ------------------------------------- | ----------: | ----------: | ----------: | -----: | ------: |
| `BM_EBR_Synchronize`                  |       7.361 |       7.255 |      10.210 |   0.99 |    1.39 |
| `BM_EBR_TryCollect_Empty`             |       4.735 |       4.673 |       5.778 |   0.99 |    1.22 |
| `BM_EBR_GracePeriod/10`               |      81.349 |      83.451 |     115.287 |   1.03 |    1.42 |
| `BM_EBR_GracePeriod/1000000`          | 125,012.733 | 125,070.271 | 124,999.094 |   1.00 |    1.00 |
| `BM_EBR_ReclaimBatch/1`               |      37.569 |      37.463 |      55.022 |   1.00 |    1.46 |
| `BM_EBR_ReclaimBatch/10000`           | 158,298.703 | 155,949.799 | 259,011.822 |   0.99 |    1.64 |
| `BM_EBR_SyncPhase/1T`                 |       7.956 |       7.933 |       9.237 |   1.00 |    1.16 |
| `BM_EBR_SyncPhase/8T`                 |     712.444 |     748.743 |     914.744 |   1.05 |    1.28 |
| `BM_EBR_SyncPhase/20T`                |   2,876.113 |   4,253.468 |  12,145.183 |   1.48 |    4.22 |
| `BM_EBR_WriterScalability/8 readers`  |     154.144 |     246.602 |     391.604 |   1.60 |    2.54 |
| `BM_EBR_WriterScalability/16 readers` |     201.835 |  29,796.988 |   8,247.448 | 147.63 |   40.86 |

**Bounded writer (`synchronize_until`, 1 ms cap)**

| Benchmark                            |  C20 ns |       P8 ns |     E12 ns | timeout C20 | timeout P8 | timeout E12 |
| ------------------------------------ | ------: | ----------: | ---------: | ----------: | ---------: | ----------: |
| `BM_EBR_WriterScalabilityBounded/8`  | 613.939 |   1,135.235 |  1,395.940 |       0.00% |      0.03% |       0.00% |
| `BM_EBR_WriterScalabilityBounded/16` | 900.646 | 126,659.004 | 67,497.102 |       0.00% |      9.19% |       2.11% |

**Multi-threaded contention (16T, ns/op)**

| Benchmark                      |     C20 |      P8 |     E12 | P8/C20 | E12/C20 |
| ------------------------------ | ------: | ------: | ------: | -----: | ------: |
| `BM_Atomic_IncShared/16T`      | 110.964 |  89.368 | 206.230 |   0.81 |    1.86 |
| `BM_Atomic_PerThread_Inc/16T`  | 109.508 | 116.545 | 205.240 |   1.06 |    1.87 |
| `BM_Atomic_Inc_Contention/16T` | 106.125 | 123.183 | 126.820 |   1.16 |    1.20 |

**Interface and reload (ns/op)**

| Benchmark                          |       C20 |        P8 |        E12 | P8/C20 | E12/C20 |
| ---------------------------------- | --------: | --------: | ---------: | -----: | ------: |
| `BM_Interface_Direct`              |     0.188 |     0.189 |      0.303 |   1.01 |    1.61 |
| `BM_Interface_ProxyCall`           |     0.748 |     0.757 |      0.845 |   1.01 |    1.13 |
| `BM_Interface_LeaseAcquireRelease` |    10.356 |    10.308 |     14.242 |   1.00 |    1.38 |
| `BM_Interface_ModuleFindFirst`     |     1.222 |     1.231 |      2.583 |   1.01 |    2.11 |
| `BM_Interface_ModuleRegister`      |    66.423 |    66.588 |    104.860 |   1.00 |    1.58 |
| `BM_Reload_SamePath`               |   182.346 |   182.511 |    268.302 |   1.00 |    1.47 |
| `BM_Reload_AlternatingPaths`       | 3,113.238 | 3,106.624 |  5,718.733 |   1.00 |    1.84 |
| `BM_Reload_LoadOnly`               | 9,892.413 | 9,903.119 | 18,700.371 |   1.00 |    1.89 |
| `BM_Object_LoadUnload`             | 3,665.683 | 3,666.954 |  6,999.865 |   1.00 |    1.91 |

**EBR workload (Mops/s, wall clock)**

| Workload (Mops/s, wall clock)    |   C20 |    P8 |   E12 | P8/C20 | E12/C20 |
| -------------------------------- | ----: | ----: | ----: | -----: | ------: |
| `synthetic_mixed/read_heavy/1T`  | 127.0 | 128.8 |  83.8 |   1.01 |    0.66 |
| `synthetic_mixed/read_heavy/8T`  | 120.3 | 138.7 |  94.1 |   1.15 |    0.78 |
| `synthetic_mixed/read_heavy/20T` | 183.0 |  34.4 |  32.1 |   0.19 |    0.18 |
| `role_based/read_heavy/1T`       | 106.2 | 107.4 |  72.9 |   1.01 |    0.69 |
| `role_based/read_heavy/8T`       | 152.3 | 167.1 | 113.7 |   1.10 |    0.75 |
| `role_based/read_heavy/20T`      | 278.3 | 451.7 | 258.2 |   1.62 |    0.93 |

**Observations**

- **Single-threaded: C20 ≈ P8, and the E12 penalty depends on the path.** C20/P8 stays in 0.99–1.01: the default scheduler already keeps a lone thread on a P-core, so restricting the process to the eight P-cores changes nothing. On E12 the penalty is 1.23× for an atomic load, 1.34× for an RMW, 1.25× for a direct call and 2.48× for `strcmp`; `CAS` is 1.00×, i.e. it is limited by cache coherence rather than core frequency.
- **The RCU reader fast path was the pre-change cost, not the protocol floor.** Before the reader fast-path change, `BM_EBR_EnterExit` was 6.33 ns on C20 (9.69 ns on E12), `BM_ABIX_HandleRcuBracket` 8.18 ns and `BM_ABIX_Call` 9.09 ns. The 2026-11-29 reader fast-path fixes replaced acquire/release with a seq_cst publish-and-recheck handshake and replaced the growing reader list with fixed slots; the 0.5 ns EnterExit in section 5.1 belongs to the pre-fix implementation. The change (release exit + cached domain pointer) brings those paths to **4.73 / 4.88 / 5.10 ns** (the call path later added a name `strcmp`); see section 5.8 for the refreshed C20/P8/E12 rows, and do not mix the two collections.
- **Allocator: the default table costs about 0.5 ns over malloc, and E12 widens the gap.** `BM_Allocator_AllocFree` is 4.01 ns versus 3.54 ns for `BM_Malloc_Free` on C20; on E12 they are 8.46 versus 5.38 ns (2.11× versus 1.52×), because the extra state check and indirect call are more expensive on an E-core. A fresh `OwnedText::assign` beats `std::string` (4.16 versus 6.36 ns), while reusing the same object is slower (4.12 versus 3.35 ns): `OwnedText::assign` releases and reallocates by contract, while `std::string` keeps its capacity.
- **Lookup: the linear scan is the most core-sensitive path (E12 4.27×); HashIndex hit/miss is about 1.9× and `BM_Resolve_WithEBR` only 1.24×**, because the EBR bracket and the short path dominate and dilute the memory latency. A 16K HashIndex build/rebuild is about 47 µs, 1.36–1.41× on E12.
- **Reference counting: single-threaded `SharedPtr` costs 6.71 ns and `std::shared_ptr` 9.39 ns; with 16 threads on one object C20 and P8 agree (233 versus 228 ns) and E12 is 326 ns (1.40×).** The extra cores buy nothing because every thread touches the same refcount cache line, and E-cores have higher coherence latency.
- **Synchronization and grace periods: `Synchronize` is 7.36 ns and `SyncPhase/1T` 7.96 ns, in the same range as the old baseline; `GracePeriod/1000000` is 125 µs in all three modes**, because it is a `busy_wait_ns` inside the reader critical section and therefore independent of core type — a useful control showing the harness itself is not biased by affinity. `SyncPhase/20T` is 12.1 µs on E12 (2.88 µs on C20, 4.22×): 20 threads on 12 E-cores are oversubscribed and contend on the same epoch line.
- **More readers than physical cores creates a long wait that looks like a deadlock.** `BM_EBR_WriterScalability/16 readers` is 202 ns on C20, 29.8 µs on P8 (147.6×) and 8.25 µs on E12 (40.9×). The bounded `/16` variant records 126.7 µs with 9.19% grace-period timeouts on P8, 67.5 µs / 2.11% on E12 and 0.90 µs / 0% on C20. This confirms scheduler preemption plus the unbounded grace wait, not an EBR deadlock; keep readers ≤ physical cores or use `synchronize_until`.
- **Interfaces and reload: C20 ≈ P8 and E12 is 1.38–2.11×; short-branch paths are the exception** (`Interface_CachedCall`/`ProxyCall` about 1.1×). Reload is still dominated by the OS loader; the 1.9× E12 cost and the Windows/Linux difference in section 5.4 are independent effects.
- **Workload: 20T `synthetic_mixed` reaches only 34.4 Mops/s on P8 (183.0 on C20)** because 20 threads are oversubscribed on eight P-cores and wait on each other at retire/sync points; the pure-reader `role_based` load is fastest on P8 (451.7 versus 278.3 on C20), because it avoids cross-cluster contention on the slot/epoch lines. Mops/s is computed from `real_time` and the fixed 10,000,000 operations per iteration, not from Google Benchmark's `items_per_second`, whose multi-threaded accounting folds in the thread count.
- **Citation rule:** this section is Linux-only. Cross-platform comparison means the 2026-10-18 baseline in 5.1–5.6, and reader/EBR-bracket numbers are quoted per platform from section 5.8 (Linux, after the change) or section 5.10 (Windows); section 5.7 is the pre-change baseline for them. P8/E12 rows with more threads than physical cores are degradation probes, not scalability ceilings.

### 5.8 Hot-Path Refresh After the Reader Change

Two implementation changes land after the 5.7 collection: `Domain::exit()` publishes quiescence with a release store instead of a second seq_cst `xchg`, and `DomainProxy::process()` caches the process-wide pointer once per image instead of crossing the C ABI on every access. Neither changes the RCU protocol, the ownership of the domain, or the DSO-identity contract. The correctness argument is in [`docs/abix/api.md`](../abix/api.md) ("Reader memory order"), and `test/rcu/rcu_tso_check.py` is an exhaustive TSO model of the publish/exit handshake that fails if the orders are relaxed.

The rows below were re-collected on 2026-11-29 on the same host and build configuration as 5.7 (Linux, governor `performance`, `--repetitions 5`, one process per family, `cpu_time`; C20 = all 20 CPUs, P8 = CPUs 0–7, E12 = CPUs 8–19). Only the paths that contain the reader bracket or a per-call `instance()` are listed. `Interface_*`, HashIndex, allocator, refcount and reload rows are unchanged and must be quoted from 5.7.

| Benchmark                      | before (C20) |  C20 |   P8 |   E12 | P8/C20 | E12/C20 |
| ------------------------------ | -----------: | ---: | ---: | ----: | -----: | ------: |
| `BM_EBR_EnterExit`             |         6.42 | 4.73 | 4.71 |  5.84 |   1.00 |    1.23 |
| `BM_EBR_ProtectedLoad`         |         6.47 | 4.73 | 4.73 |  5.56 |   1.00 |    1.18 |
| `BM_Domain_EnterExit_Instance` |         9.08 | 4.73 | 4.73 |  5.98 |   1.00 |    1.26 |
| `BM_Domain_EnterExit_Hoisted`  |         6.41 | 4.73 | 4.72 |  5.83 |   1.00 |    1.23 |
| `BM_ABIX_HandleRcuBracket`     |         8.18 | 4.88 | 4.92 |  6.04 |   1.01 |    1.24 |
| `BM_ABIX_Call`                 |         9.09 | 5.10 | 5.10 |  6.42 |   1.00 |    1.26 |
| `BM_ABIX_Resolve/rcu_on/1K`    |         9.10 | 6.38 | 6.38 | 11.73 |   1.00 |    1.84 |
| `BM_ABIX_Resolve/rcu_on/16K`   |         9.46 | 6.80 | 6.78 | 12.86 |   1.00 |    1.89 |
| `BM_EBR_ReaderScalability/1T`  |         6.33 | 4.73 | 4.73 |  5.71 |   1.00 |    1.21 |

Observations:

- **The bracket is now one locked operation, not two.** 4.73 ns is the floor of the current publish-and-recheck protocol: `enter()` still needs a seq_cst store for the StoreLoad ordering with the re-check, while `exit()` only needs release. The old 6.33 ns was two `xchg` instructions; `exit()` accounted for about 1.7 ns of it.
- **The per-call domain lookup is gone.** `BM_Domain_EnterExit_Instance` (9.08 ns before) now equals `_Hoisted` at 4.73 ns, because `instance()` no longer performs two cross-DSO C ABI calls per access.
- **`BM_ABIX_Call` is 5.10 ns, down 44% from 9.09 ns.** Quote the measured combination, not a sum of single-change deltas: these loops are latency-bound on the locked store, so the value of removing one serialization point depends on what other work can fill the store-buffer window. The empty bracket loop is 4.73 ns while the fuller `Call` loop is 5.10 ns for the same reason (its validation and indirect call overlap the locked op).
- **Resolve with RCU is 6.38 ns at 1K** (9.10 ns before); `rcu_off` is unchanged at about 4.4 ns, so the bracket's marginal cost in that loop is now about 2 ns instead of 4.7 ns.
- **E12 still pays more, but the absolute cost drops.** `BM_ABIX_Call` on E12 goes from 11.67 ns in 5.7 to 6.42 ns; the 1.48× E12/C20 ratio is higher than the 1.28× of the pre-change row because the P-core value fell faster than the E-core value. Multi-threaded reader/scalability rows were not re-collected in this refresh; do not infer their new values from the 1T row.
- **Reproduction:** `taskset -c 0-19|0-7|8-19 ./bench_all --benchmark_filter='^BM_ABIX_Call$' --benchmark_repetitions=5 --benchmark_report_aggregates_only=true`, one benchmark per process, from `build/Release/bin`.

The P8/C20 rows include the name `strcmp` that closes the 32-bit name-hash gap. The E12 value is the pre-`strcmp` collection and was not re-run; do not derive an E12 ratio from the updated P8 number.

### 5.9 Guarded-Call Probe

This section is a decision input, not a shipped API. A guarded call would let a caller hold one `rcu::LockGuard` across several `Function` calls and skip the per-call `enter()`/`exit()`. The API now exists (`call(guard, ...)` / `try_call(guard, ...)`), so the probe keeps two layers: the raw-adapter rows (`Function::raw().fn` inside an outer `LockGuard`) are the floor, and the guarded rows include the per-call image/entry validation.

All rows are P-core, one process per family, `--repetitions 5`, `cpu_time`.

| Calls per guard | Same Function, ns/call | Same image, 4 entries | Two images |
| --------------: | ---------------------: | --------------------: | ---------: |
|               1 |                   3.78 |                  3.97 |       5.67 |
|               4 |                   1.37 |                  1.28 |       1.70 |
|               8 |                   1.25 |                  1.04 |       1.21 |
|              16 |                   1.19 |                  1.02 |       1.13 |
|              32 |                   1.16 |                  0.98 |       1.09 |

For reference: in this 5.9 collection `BM_ABIX_Call` (per-call bracket + validation) was 4.16 ns, before the name `strcmp`; the current checked call is 5.10 ns (§5.8), the bound call is 3.97 ns and `BM_ABIX_Call_Raw` (no bracket, no validation) is 1.14 ns (§5.11). Batching the raw adapter reaches the raw-call floor at eight calls per guard; the remaining bracket is below 0.1 ns per call. The single-call guarded row must not be read as "faster than `BM_ABIX_Call`": these loops are latency-bound on the locked publish, and the ordinary call's validation work fills part of that window.

The real guarded path includes the per-call validation, so it plateaus above the raw floor:

| Calls per guard | `call(guard, ...)`, ns/call |
| --------------: | --------------------------: |
|               1 |                        4.50 |
|               4 |                        2.87 |
|               8 |                        2.87 |
|              16 |                        2.81 |
|              32 |                        2.82 |

Once the bracket is amortised, the roughly 1.7 ns of image/entry validation is exposed on every call. That is still about 32% below the ordinary `BM_ABIX_Call` (5.10 ns in §5.8; 4.16 ns was the pre-`strcmp`/pre-`LockGuard` collection), and the curve is flat from four calls onward. A single guarded call (4.50 ns) is slower than the ordinary call, so only batches are worth the explicit guard.

Writer side, measured with `synchronize_eager()` (one real grace period per iteration) while the readers loop over guarded batches. `hold` is an artificial `busy_wait` inside the guard and is a worst case, not a recommended pattern.

| Readers | Calls/guard |  Hold | Reader p50 | Writer avg |   p50 |   p95 |   p99 |     Max |
| ------: | ----------: | ----: | ---------: | ---------: | ----: | ----: | ----: | ------: |
|       1 |           1 |     0 |         32 |        207 |   128 |   128 |   128 | 155,840 |
|       4 |           1 |     0 |         32 |        427 |   256 |   512 |   512 | 473,348 |
|       4 |          16 |     0 |         51 |        431 |   256 |   512 |   512 | 275,057 |
|       4 |         256 |     0 |        256 |        329 |   256 |   256 |   256 | 465,277 |
|       4 |           1 |  1 µs |      1,024 |      1,096 | 1,024 | 1,024 | 1,024 | 722,286 |
|       4 |           1 | 10 µs |      8,192 |     10,103 | 8,192 | 8,192 | 8,192 | 833,858 |

- Percentiles come from the existing power-of-two latency buckets, so a p50 of 1,024 means "between 1,024 and 2,047 ns". Max is dominated by scheduler preemption and is reported for completeness, not as a tail SLA.
- The writer's p50 tracks the guard hold time once the artificial hold dominates (1 µs → 1,024 ns; 10 µs → 8,192 ns bucket). With four readers and short guards it also has to catch a window in which all four are outside, which is why 4/1 is 256 ns while each reader's own guard is 32 ns.
- Consequence for the API: the explicit `LockGuard&` parameter is the right shape only if the contract also says "hold it for a bounded batch, do not block inside it". The real guarded path plateaus at four to eight calls; longer batches only widen the writer's window, so the documented range is 4–8, not "as large as possible".

Reproduction:

```bash
LD_LIBRARY_PATH=../lib taskset -c 0-7 ./bench_all \
  --benchmark_filter='^BM_ABIX_Call_(Batch|BatchSameImage|BatchCrossImage|Guarded)' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true

LD_LIBRARY_PATH=../lib taskset -c 0-7 ./bench_all \
  --benchmark_filter='^BM_ABIX_GuardWriterLatency' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

### 5.10 Windows Refresh (2026-12-03, commit `5643504`)

This section moves the Windows side to the same implementation point as §5.8. The Windows columns in §5.1/5.2 were collected before the reader fast-path fix (`BM_EBR_EnterExit` 0.527 ns) and must not be mixed with the current code; §5.8 is the current Linux baseline, and this section is the current Windows baseline.

Conditions are the same host as §4.1: i7-14700K (8 P-cores + 12 E-cores, SMT disabled), 64 GiB, Windows 11 Pro 10.0.26300; High-performance power plan, firewall off, Defender real-time protection off; g++ 16.2.0 (MSYS2 UCRT64), Release (`-O3 -DNDEBUG`), `SKL_ABIX_DEVELOPMENT=OFF`; Google Benchmark v1.10.0 (§5.1–5.6 used v1.9.5). `--repetitions 5`, one process per family, `cpu_time`; C20/P8/E12 are defined as in §5.7. Workload Mops/s is computed from `real_time` and the fixed 10,000,000 ops per iteration, using the median of three independent collections; the other tables are one collection of five repetitions. Artifacts: `build/bench/windows_{c20,p8,e12}/`, 129 Google Benchmark JSON files per directory.

**Current hot path (ns/op)**

| Benchmark                      | Win C20 | Win P8 | Win E12 | Linux C20 (§5.8) | Win/Linux |
| ------------------------------ | ------: | -----: | ------: | ---------------: | --------: |
| `BM_EBR_EnterExit`             |   4.708 |  4.771 |   6.166 |             4.73 |      1.00 |
| `BM_EBR_ProtectedLoad`         |   4.671 |  4.750 |   5.219 |             4.73 |      0.99 |
| `BM_Domain_EnterExit_Instance` |   4.771 |  4.660 |   6.000 |             4.73 |      1.01 |
| `BM_Domain_EnterExit_Hoisted`  |   4.736 |  4.774 |   6.062 |             4.73 |      1.00 |
| `BM_ABIX_HandleRcuBracket`     |   4.918 |  4.967 |   5.692 |             4.88 |      1.01 |
| `BM_ABIX_Call`                 |   6.094 |  6.166 |  12.835 |             5.10 |      1.19 |
| `BM_ABIX_Resolve/rcu_on/1K`    |   6.334 |  6.501 |  13.811 |             6.38 |      0.99 |
| `BM_ABIX_Resolve/rcu_on/16K`   |   6.752 |  6.766 |  14.648 |             6.80 |      0.99 |
| `BM_EBR_ReaderScalability/1T`  |   4.781 |  4.794 |   5.887 |             4.73 |      1.01 |

**EBR synchronization, grace period and reclamation (ns/op)**

| Benchmark                                    |     C20 |      P8 |     E12 |
| -------------------------------------------- | ------: | ------: | ------: |
| `BM_EBR_Synchronize`                         |   8.440 |   8.454 |  10.693 |
| `BM_EBR_TryCollect_Empty`                    |   4.750 |   4.660 |   6.083 |
| `BM_EBR_GracePeriod/1000000`                 | 121,652 | 123,326 | 129,464 |
| `BM_EBR_ReclaimBatch/1`                      |  79.869 |  79.520 | 147.321 |
| `BM_EBR_ReclaimBatch/10000`                  | 308,789 | 310,595 | 603,376 |
| `BM_EBR_SyncPhase/1T`                        |   8.371 |   8.287 |  10.986 |
| `BM_EBR_SyncPhase/20T`                       | 2,783.2 | 1,167.7 | 2,163.8 |
| `BM_EBR_ReaderScalability/threads:20`        |  41.562 |  21.719 |  17.160 |
| `BM_EBR_ReaderScalability/threads:32` (over) |  28.774 |  22.070 |  17.984 |

**Lookup and HashIndex (ns/op)**

| Benchmark                                    |      C20 |       P8 |      E12 | Old Windows (§5.3) |
| -------------------------------------------- | -------: | -------: | -------: | -----------------: |
| `BM_FindIndex_Only`                          |    6.766 |    6.724 |   11.182 |              7.010 |
| `BM_Resolve_WithEBR` †                       |    8.650 |    8.475 |   15.193 |              7.282 |
| `BM_Resolve_Linear`                          |  209.473 |  206.752 |  870.535 |            206.055 |
| `BM_Resolve_Linear_Random`                   |  113.281 |  112.165 |  283.761 |            110.491 |
| `BM_Hash_Name_6ch`                           |    2.059 |    2.004 |    4.258 |              1.959 |
| `BM_Hash_Name_16ch`                          |    5.525 |    5.438 |   11.328 |              5.218 |
| `BM_HashIndex_Build/1K`                      |  878.906 |  819.615 |  1,603.7 |            945.870 |
| `BM_HashIndex_Build/16K`                     | 26,785.7 | 27,873.8 | 60,825.9 |         49,517.368 |
| `BM_ABIX_LookupCross/uniform/hash_index/16K` |   15.193 |   15.569 |   26.444 |             14.753 |
| `BM_ABIX_LookupCross/uniform/linear/16K`     |  1,588.3 |  1,611.3 |  5,060.0 |          1,569.475 |

† `BM_Resolve_WithEBR` contains the reader bracket; the old value predates the fast-path fix and is not directly comparable.

**Hot reload (ns/op)**

| Benchmark                                   |      C20 |       P8 |       E12 | Old Windows (§5.4) |
| ------------------------------------------- | -------: | -------: | --------: | -----------------: |
| `BM_Reload_SamePath`                        |  3,716.5 |  3,666.3 |   5,803.6 |          3,652.350 |
| `BM_Reload_SamePath_BoundedReclaim`         |  3,750.0 |  3,641.9 |   6,054.7 |          3,716.511 |
| `BM_Reload_AlternatingPaths`                | 17,648.0 | 17,034.2 |  35,617.1 |         18,499.049 |
| `BM_Reload_AlternatingPaths_WithPathLookup` | 17,801.5 | 17,647.9 |  36,327.5 |         18,582.755 |
| `BM_Reload_AlternatingPaths_BoundedReclaim` | 87,049.7 | 83,701.6 | 200,413.5 |         92,071.783 |
| `BM_Reload_LoadOnly`                        | 35,435.3 | 34,988.2 |  83,283.1 |         39,006.000 |
| `BM_Reload_FreeOnly`                        |  5,730.3 |  5,125.0 |  14,690.2 |          6,194.196 |
| `BM_Reload_LoadFreeA`                       | 39,549.8 | 40,114.8 |  98,144.5 |         43,504.791 |
| `BM_Reload_RetireSync`                      |    50.78 |    50.63 |     98.63 |             47.942 |
| `BM_Object_LoadUnload`                      | 11,551.3 | 11,328.1 |  23,953.6 |         11,927.960 |

**False sharing (ns/op)**

| Benchmark                                 |   C20 |    P8 |   E12 | Old Windows (§5.5) |
| ----------------------------------------- | ----: | ----: | ----: | -----------------: |
| `BM_FalseSharing_Padded/threads:1`        | 3.407 | 3.407 | 4.238 |              3.422 |
| `BM_FalseSharing_Padded/threads:16`       | 3.535 | 3.464 | 4.258 |              3.633 |
| `BM_FalseSharing_Adjacent/threads:1`      | 3.437 | 3.422 | 4.219 |              3.340 |
| `BM_FalseSharing_Adjacent/threads:16`     | 133.4 | 53.32 | 22.66 |            111.719 |
| `BM_FalseSharing_WritePacked/threads:16`  | 0.317 | 0.191 | 0.402 |                  — |
| `BM_FalseSharing_WriteAligned/threads:16` | 0.318 | 0.188 | 0.410 |                  — |

**Allocator (ns/op)**

| Benchmark                         | Win C20 | Win P8 | Win E12 | Linux C20 (§5.7) |
| --------------------------------- | ------: | -----: | ------: | ---------------: |
| `BM_Malloc_Free`                  |  20.592 | 20.508 |  39.411 |            3.536 |
| `BM_Allocator_AllocFree`          |  20.996 | 21.582 |  41.999 |            4.014 |
| `BM_Allocator_AllocFreeTemporary` |  21.219 | 22.307 |  42.376 |            4.157 |
| `BM_Allocator_Aligned64`          |  20.675 | 21.582 |  42.188 |            7.444 |
| `BM_Mem_CreateDestroy`            |  21.387 | 21.582 |  42.578 |            4.073 |
| `BM_Mem_CreateDestroyTemporary`   |  21.387 | 20.857 |  43.318 |            4.091 |

**EBR workload (Mops/s, wall clock)**

| workload (read_heavy) |   C20 |    P8 |   E12 |
| --------------------- | ----: | ----: | ----: |
| `synthetic_mixed/1T`  | 107.9 | 108.4 |  64.3 |
| `synthetic_mixed/8T`  | 148.9 | 137.5 |  55.4 |
| `synthetic_mixed/20T` | 132.9 |  36.4 |  26.8 |
| `role_based/1T`       | 120.7 | 106.6 |  68.0 |
| `role_based/8T`       | 250.1 | 232.6 | 167.2 |
| `role_based/20T`      | 422.9 | 468.6 | 346.8 |

**Observations**

- **The Windows single-threaded hot path now matches the current Linux baseline.** The bracket, the cached `Domain` lookup and RCU Resolve are 0.99–1.01× of §5.8; `BM_ABIX_Call` is 6.09 versus 5.10 ns (1.19×), which comes from the name `strcmp`/validation work in the call path being more expensive under the Windows code layout, not from the bracket itself.
- **The E-core penalty is larger on Windows.** `BM_ABIX_Call` is **2.11×** on E12/C20 (Linux 1.26×), `BM_Strcmp_ShortName` is **3.71×** (1.611 → 5.971 ns; Linux 2.48×), and RCU Resolve is 2.18×. Absolute E12 numbers must name the platform.
- **20T readers are faster on P8 than C20, in the same direction on both platforms.** `BM_EBR_ReaderScalability/threads:20` has P8/C20 = **0.52** (41.56 → 21.72 ns); the pre-change Linux baseline in §5.7 is 0.54 (70.12 → 38.13 ns). Reusing fixed reader slots on a smaller core set costs less coherence traffic than spreading them over 20 cores.
- **Grace period and reclamation still separate cleanly by platform.** `GracePeriod/1000000` is 121.7 µs, i.e. **0.1217 ns/item** (the cross-platform baseline is 0.125); `ReclaimBatch/10000` is **30.9 ns/item** (Linux 16.3), inside the Windows 24–32 ns/item range from §5.3/§6, so the slope is the platform allocator's.
- **The allocator is the largest platform gap in this batch.** Windows `malloc/free` costs about **20.5 ns**, **5.8×** the Linux §5.7 value (3.54 ns); this also explains the reclamation slope (30.9 versus 16.3 ns/item) and the write-path `synthetic_mixed` throughput gap.
- **Lookup, reload and false sharing stay in the old Windows range.** `HashIndex_Build/16K` falls from 49.5 µs in the old Windows collection to **26.8 µs** (about 1.85×, a later implementation change); `Reload_SamePath` is 3.72 µs versus 172 ns on Linux (about 21×), so the §5.4 loader conclusion is unchanged; false-sharing padding at C20/16T is 3.54 versus 133.4 ns (**37.7×**, old value 31×).
- **Workload direction matches Linux, but 20T absolutes must carry the pin mode.** `role_based/20T` is highest on P8 (468.6 versus 422.9 on C20 and 346.8 on E12), the same order as Linux §5.7 (451.7 / 278.3 / 258.2); `synthetic_mixed/20T` collapses on oversubscribed P8/E12 (36.4/26.8 versus 132.9 on C20) because 20 writer threads queue at retire/sync points. The C20 `synthetic_mixed/20T` entry varies noticeably between collections (about 83–205 Mops/s), so quote same-platform relative values rather than treating it as a fixed ceiling.
- **Citation rule:** this section is Windows-only data at commit `5643504`. Quote reader/bracket and call costs from §5.8 (Linux) or this section (Windows); the Windows columns in §5.1/5.2 remain historical baselines only. Cross-platform absolute ns must name the platform, and cross-platform comparisons should prefer same-platform relative values.

### 5.11 Checked / Bound / Raw Call Variants (2026-12-04 Refresh)

`BM_ABIX_Call`, `BM_ABIX_BoundCall` and `BM_ABIX_Call_Raw` answer different questions and must not be quoted as one "ABIX call cost". The table is one collection, on one host and commit, so the three rows are directly comparable:

| Path                  | Benchmark           | ns/call | Per-call protection                                             |
| --------------------- | ------------------- | ------: | --------------------------------------------------------------- |
| checked `call()`      | `BM_ABIX_Call`      |    5.10 | RCU bracket + image identity + name hash + `strcmp` + signature |
| bound `bind().call()` | `BM_ABIX_BoundCall` |    3.97 | RCU bracket + image identity; name/signature validated once     |
| raw `.fn`             | `BM_ABIX_Call_Raw`  |    1.14 | none; the pointer is only valid while the image is current      |

Collection: Linux x86-64, Intel Core i7-14700K (20 CPUs), GCC 16.2.1, Release, commit `a3bccfd`, 2026-12-04, `--benchmark_repetitions=5 --benchmark_report_aggregates_only=true`, CPU-time median. The harness reported CPU scaling enabled on this run; the CVs were 0.10% or lower, but treat the absolute values as this host's reference rather than a platform floor. Do not combine these rows with the 2026-10-18 Windows/Linux baseline in 5.1–5.6, and do not compare checked `call()` against a zero-overhead direct call as if bound or raw were the same path.

Reproduction:

```bash
LD_LIBRARY_PATH=../lib ./bench_all \
  --benchmark_filter='^BM_ABIX_(Call|BoundCall|Call_Raw)$' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

## 6. Where the Cross-Platform Differences Come From

| Category                           | Behaviour                                                                                                            | Quoting rule                                                                                                                                                                                 |
| ---------------------------------- | -------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Chip and cache coherence           | Atomic load/store/inc, EBR bracket, `Domain` enter/exit, call overhead, false sharing: within ±10% on both platforms | Direction and order of magnitude are portable; absolute ns should still name the platform                                                                                                    |
| OS loader                          | `Reload` / `Object::load-unload` / path resolution: Linux is 2.7–21× faster                                          | **Must name the platform**; cross-platform use same-platform relative values only                                                                                                            |
| OS allocator                       | `BM_EBR_ReclaimBatch` slope (Linux 16.3 ns/item versus Windows 24–32 ns/item)                                        | Linearity belongs to ABIX, the slope belongs to the platform                                                                                                                                 |
| Platform-independent (ABIX itself) | `BM_EBR_GracePeriod` at 0.125 ns/item (identical on both platforms); the near-linear growth of `SyncPhase`           | Portable across platforms                                                                                                                                                                    |
| Unresolved                         | Multi-threaded increments at 8T/16T (Linux 28–34% slower), `synthetic_mixed` 1T                                      | Same-platform relative comparison only; the P8/E12/C20 comparison in section 5.7 explains the 16T entry (cross-cluster plus oversubscription), but the 8T entry still needs a re-measurement |

This is why the document gives no combined ranking: the same benchmark can differ by 1.0× (chip-dominated) or 21× (OS-dominated), and sorting both columns together produces a meaningless ordering.

## 7. Analysis Method

Work through these in order rather than reasoning from a single anomalous number:

1. Confirm the Release build, the workload counts, and the benchmark filter; when using `run_bench.py`, check the JSON `context` (`cpu_scaling_enabled` should be `false`, and `load_avg` should show no external load).
2. Use `SyncPhase` to see whether the synchronization path degrades with thread count.
3. Use `synthetic_mixed` to compare scalability at fixed total work.
4. Use `role_based` to judge the real throughput of the target read-mostly scenario.
5. Sweep the neighbourhood of B8, B16 (and B1 when unload latency matters) and the threshold, rather than testing only the round numbers 8, 16, 32.
6. Repeat at least 10 times and record median, p90, standard deviation, and CV; when CV is high, report only "the result is inconclusive".
7. Conclusions about loading/reloading must be taken on the **target platform** (section 5.4), and conclusions about thread scaling must fix CPU affinity.

The bottlenecks worth watching:

```mermaid
graph TD
    A[reader enter/exit] --> B[shared epoch read]
    C[synchronize] --> D[writer contention]
    C --> E[epoch atomic RMW]
    C --> F[reader scan / grace period]
    C --> G[retire publish and reclaim]
```

`alignas`, epoch batching, and publish batching should only be kept when the measurements of the corresponding path support them. Global padding can reduce cache utilization and batching can increase reclamation latency; neither is an unconditional optimization.

## 8. Configuration Guidance

| Parameter                      | Effect                                                                                                                                                  |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `SKL_ABIX_RCU_CACHE_LINE_SIZE` | Cache-line isolation size for contended fields                                                                                                          |
| `SKL_ABIX_RCU_EPOCH_BATCH`     | Reclamation latency of batched classes: how many `synchronize()` calls advance an epoch, and therefore how long a swapped-out module image stays mapped |
| `SKL_ABIX_RCU_BATCH_PUBLISH`   | Batch size before retired objects are published to the global list                                                                                      |

The current default is epoch batch 8. Treat it as a conservative default, not as optimal for every CPU and workload. Two things to keep in mind before changing it:

- it is also the **deferred-unload** control, not just an amortization knob: lowering it buys "retired objects (and reusable index buffers) released sooner" at the cost of paying a fresh module map on every alternating reload;
- `synchronize_eager()` is **not** affected by it — immediate reclamation always happens on the next call — so index-buffer reuse does not depend on this value.

Before changing the default, re-measure on the target platform with a Release build, fixed CPU affinity, a stable frequency (governor `performance`), and enough repetitions, and **run the `Reload` family too** (not just EBR): the effect shows up as loader degradation first.

## 9. Limitations

- These results describe ABIX under a given implementation and a given load; they do not generalize to RCU or concurrent containers in general.
- The two platforms here are dual boots of **the same machine**, so "cross-platform" means across operating systems and toolchains, **not across hardware or architectures**; absolute throughput on different CPU topologies (core count, P/E ratio, NUMA) and on different architectures (x86-64 / AArch64) cannot be ranked directly. ABIX already covers AArch64 and the benchmark suite runs on Apple Silicon (see section 4.1), but this document reports no ARM performance numbers yet.
- Absolute throughput varies with platform, compiler, frequency policy, and background load. Historical numbers outside `docs/benchmark` cannot be independently checked without raw output and full environment information.
- CPU scaling, thread migration, Turbo, temperature, NUMA, ASLR, and background tasks all affect short benchmarks; the data here rests on the three preconditions in section 4.2.
- The contention difference in section 5.2 and the 1T difference in section 5.6 are unresolved and marked as such.
- Performance testing does not replace correctness testing; run the full test suite after changing reclamation or synchronization logic.

## 10. Full Benchmark Suite

### Execution

Prefer `tools/run_bench.py` (one process per family, automatic family discovery, standalone executables included, JSON output):

```bash
python tools/run_bench.py --repetitions 5                 # everything
python tools/run_bench.py BM_EBR_SyncPhase --pin auto     # one family, pinned to the P-cores
python tools/run_bench.py --list                          # list what would run
```

To run a single binary by hand (for example to see the diagnostics the runner captures), start it from `build/Release/bin`; the runtime libraries live in `build/Release/lib`, which the build-tree RUNPATH already points at:

```bash
cd build/Release/bin && LD_LIBRARY_PATH=../lib ./bench_all \
  --benchmark_filter='BM_EBR_Workload/role_based/(read_heavy|balanced|write_heavy)/20T' \
  --benchmark_min_time=1s \
  --benchmark_repetitions=10 \
  --benchmark_report_aggregates_only=true
```

`bench_all` is the single Google Benchmark entry point. Its sources are grouped by module under `bench/core`, `bench/abix` and `bench/ebr`; `bench/ebr/register.cpp` registers the EBR families at static-initialisation time and `main()` comes from `benchmark::benchmark_main`. The two standalone chrono probes (`bench_hashindex_build`, and the development-only `bench_rcu_probe`) keep their own `main()` and are not linked into `bench_all`.

### Result files

`run_bench.py` writes one JSON per family (`build/bench/<family>.json`) containing the `context` (environment snapshot), the per-repetition `iteration` rows, and the `mean`/`median`/`stddev` aggregate rows. Every number in section 5 is taken from those aggregate rows, with the same definition as the runner's own summary table.

## 11. References

- [ABIX README](../../README.md)
- [Google Benchmark User Guide](https://github.com/google/benchmark)
- [User-Level Implementations of Read-Copy Update](https://doi.org/10.1109/TPDS.2011.159)
- [ABIX vs Mainstream Plugin / Runtime Frameworks](competitors.md) — how ABIX compares with COM, Qt, Unity and Unreal per cost class, and where it is not the answer
