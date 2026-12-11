# ABIX 基准测试与性能分析

<p align="center">
  中文 · <a href="benchmark.md">English</a>
</p>

<details>

<summary>目录</summary>

- [1. 范围与概述](#1-范围与概述)
- [2. 测试对象](#2-测试对象)
- [3. 工作负载语义](#3-工作负载语义)
- [4. 测试环境与复现](#4-测试环境与复现)
- [5. 代表性结果（跨平台对照）](#5-代表性结果跨平台对照)
- [6. 跨平台差异的来源](#6-跨平台差异的来源)
- [7. 性能分析方法](#7-性能分析方法)
- [8. 配置与建议](#8-配置与建议)
- [9. 局限性](#9-局限性)
- [10. 完整基准套件](#10-完整基准套件)
- [11. 参考](#11-参考)

</details>

> 本文记录基准套件的范围、方法，以及可以由当前源码复核的结论。第 5 节给出 **Windows 与 Linux 两个平台的对照**，两个平台是**同一台物理机**（双系统），因此差异只来自操作系统、工具链与构建，不含硬件差异。所有吞吐量都是特定平台上的观测值，不是跨机器承诺，也不应脱离平台、编译器与负载模型单独引用。

Agent 效率基准（TROI）是另一项独立的关注，记录在 AMC 仓库的 [troi_zh.md](https://github.com/Sukanle/AMC/blob/main/docs/ai/troi_zh.md) 中。

## 1. 范围与概述

- ABIX 的主要目标是 **read-mostly** 场景：多个 reader 执行短读临界区，少数 writer 执行 `retire()` 和 `synchronize()`。
- `bench_all` 当前包含原子操作、函数调用、查找、插件 reload、EBR fast path、grace period、false sharing 以及 EBR workload 等多组测试。
- 对 EBR 扩展性，`BM_EBR_SyncPhase` 和 `BM_EBR_Workload/role_based` 比单一 microbench 更有参考价值；前者隔离同步成本，后者模拟真实 reader/writer 角色。
- AMC 提取、`.abix` 序列化、兼容性分析和生成 metadata 的注册属于构建/控制平面操作，不包含在本文件的 DLL 调用或 EBR 热路径测量中；本文不对这些操作作延迟承诺。
- `synthetic_mixed` 是固定工作量测试，适合比较线程数的扩展性；`role_based` 的 writer 操作量会随线程数变化，适合模拟实际角色分工，但不适合直接当作固定工作量 scaling 曲线。
- **测量口径**：本文数据由 `tools/run_bench.py` 采集——**每个家族各占一个进程**、`--benchmark_repetitions=5`，报告 mean ± sd。EBR/RCU 各家族共享进程级 `rcu::Domain`，同一家族在别的家族跑完之后再测会慢数倍（`BM_EBR_SyncPhase/1T` 从「进程里只有它」的约 6 ns 到「全量跑之后」的约 1 µs），因此隔离到每家族一个进程是跨平台、跨提交可比较的唯一形式。
- **平台差异的定性结论**：ABIX 的热路径成本（原子 load/store/inc、EBR 括号、`Domain` enter/exit、调用开销、伪共享）在两个平台上落在 ±10% 内，由芯片与缓存一致性决定；而**插件加载与重载**由操作系统的 loader 机制，决定，同一份 ABIX 代码在 Linux 上比 Windows 快 3～21 倍（第 5.4 节）。引用这两类数字时必须区分。

## 2. 测试对象

### EBR / Micro-RCU

| 层次      | 测试                                        | 用途                                                    |
| --------- | ------------------------------------------- | ------------------------------------------------------- |
| fast path | `BM_EBR_EnterExit`、`BM_EBR_ProtectedLoad`  | reader 进入/退出和受保护读取的基本开销                  |
| 同步      | `BM_EBR_SyncPhase`                          | 多线程 `synchronize()` 的竞争与扩展性                   |
| 回收      | `BM_EBR_GracePeriod`、`BM_EBR_ReclaimBatch` | grace period 和批量回收成本                             |
| 角色负载  | `BM_EBR_Workload/synthetic_mixed`           | 所有线程执行同一完整 schedule，固定总工作量             |
| 角色负载  | `BM_EBR_Workload/role_based`                | N 个 reader + 1 个 writer，接近目标使用方式             |
| 微架构    | false sharing / atomic contention           | 判断共享写、原子 RMW 和 cache-line 隔离是否可能成为瓶颈 |

### ABIX 其他路径

`bench_all` 还覆盖调用方式、线性查找与 HashIndex 交叉点、ABI resolve、reload 和 DLL 场景。分配器（`BM_Allocator_*` / `BM_Mem_*`）、引用计数（`BM_RefCount/*`）、句柄文本（`BM_Text/*`）、HashIndex 命中/miss/热重建（`BM_HashIndex_Lookup*`、`BM_HashIndex_Rebuild`）以及 EBR reader 槽位与线程 churn（`BM_EBR_ReaderSlotClaimRelease`、`BM_EBR_ThreadChurn`）作为回归基线一并放在 `bench_all` 里。这些测试的指标不同，不能与 EBR 吞吐量混成一张"总排名"表。两个平台的对照同样按类别分开给出（第 5 节）。

## 3. 工作负载语义

`workload_runner` 定义了 `read_heavy`、`balanced` 和 `write_heavy` 三类 schedule，其中 `synthetic_mixed` 在每个线程数下均为 10,000,000 total ops，由 9,000,000 次 read、900,000 次 retire 和 100,000 次 sync 组成：

```text
synthetic_mixed: 每个线程数均为 10,000,000 total ops
read_heavy:      9,000,000 reads + 900,000 retires + 100,000 syncs
```

`role_based` 中只有 thread 0 执行 retire/sync，其他线程只执行 read。因此线程数增加时，retire 和 sync 数量下降是设计行为，不是 benchmark 失败。需要比较固定工作量时使用 `synthetic_mixed`；需要模拟真实读写角色时使用 `role_based`。直接运行 `bench_all` 时它会先打印一张工作量校验表，`synthetic_mixed` 一节会以 `✓ All counts match — synthetic mixed is truly fixed-work.` 结尾，可作为该语义的自检。

## 4. 测试环境与复现

### 4.1 平台

两个平台是**同一台物理机**（双系统），CPU、内存、主板一致：

| 项目      | Windows 11                                                                       | CachyOS Linux                                   |
| --------- | -------------------------------------------------------------------------------- | ----------------------------------------------- |
| 操作系统  | Windows 11 专业版 `10.0.26300`                                                   | CachyOS（Arch 系），内核 `7.2.9-2-cachyos`      |
| CPU       | Intel Core i7-14700K（Raptor Lake-S）                                            | 同                                              |
| 核心      | 8 P-core + 12 E-core，**超线程关闭** → 20 逻辑核 / 20 物理核                     | 同                                              |
| 最高频率  | P-core 5500 MHz / E-core 4300 MHz                                                | 同                                              |
| 缓存      | L2 28 MiB、L3 33 MiB                                                             | 同                                              |
| 内存      | 64 GiB DDR5                                                                      | 同                                              |
| 主板      | MSI PRO Z790-P WIFI（MS-7E06）                                                   | 同                                              |
| NUMA      | 1 个节点                                                                         | 同                                              |
| 编译器    | g++ 16.2.0（MSYS2 UCRT64）                                                       | g++ 16.2.1                                      |
| 频率策略  | 高性能电源方案                                                                   | `intel_pstate` governor=`performance`，Turbo 开 |
| 基准框架  | Google Benchmark v1.9.5（§5.1–5.9）；v1.10.0（§5.10–5.11）                       | 同                                              |
| 构建      | Release（`-O3 -DNDEBUG`），Ninja                                                 | 同                                              |
| ABIX 选项 | `SKL_ABIX_DEVELOPMENT=OFF`                                                       | 同                                              |
| RCU 布局  | `sizeof(rcu_domain)=192`（3 条 cache line）、`epoch alignas=64`、`epoch_batch=8` | 同                                              |

§5.1–5.6 的数据来自 2026-10-18 的 Windows/Linux 双系统采集；§5.7 的三档亲和性数据于 2026-11-29 在 Linux 侧重跑（commit `834c5c4`，governor=`performance`，`--repetitions 5`，默认 `--benchmark_min_time=0.5s`，每家族一个进程）。

两个对照平台都是 **x86-64**。ABIX 的二进制能力层已经适配 AArch64——ELF `EM_AARCH64`、Mach-O `CPU_TYPE_ARM64`、PE `0xaa64` 都映射到 `Architecture::arm64`，`.abix` 的 `arch` 字段也包含 aarch64（见 [`docs/abix/abix_zh.md`](../abix/abix_zh.md)）。AArch64 构建与完整基准套件已在 Apple Silicon 笔记本上验证可端到端运行（**MacBook Air M4，16 GB，无主动散热**），即**可移植性已确认**；但**本文不给出 ARM 性能数字**：

> 该机器的操作系统、内存容量和散热预算与第 5 节对照的两个 x86-64 平台差距过大，其绝对吞吐量没有参考意义。

ARM 数据采集是后续工作，计划为：

- (a) 在专用 ARM 与 x86 Linux 服务器上做 AArch64 与 x86-64 的吞吐量对照，这样的比较才成立；
- (b) 在 **M4 Max 32 GB** 平台上跑一轮基准性能测试。

采集后，§6 的"平台差异来源"要按架构重新确认，尤其是 `BM_EBR_ReclaimBatch` 的分配器斜率与原子路径的内存序成本。

### 4.2 采集前提

引用第 5 节任何数字前，先确认这三条：

1. **频率固定**：Linux 侧 governor 必须是 `performance`。否则 Google Benchmark 会打印`***WARNING*** CPU scaling is enabled`，且短跑变异系数可达 29%～44%，无法判定任何百分比收益。在固定频率、`repetitions=5` 下，本文绝大多数条目的 sd 小于均值的 1%。
2. **超线程关闭，按物理核心取负载**：20 逻辑核 = 8 P-core + 12 E-core。`threads:32` 与 workload 的 20T 均已用满或超过物理核数，其中 `threads:32` 属超额订阅，只用于看退化，不作扩展性上限解读。
3. **显式 CPU 亲和性**：`tools/run_bench.py --pin` 控制子进程的 CPU 集合：
   - `--pin auto`（默认，等价 `--pin p`）：限制到 8 个 P-core（Linux 按 `cpufreq/cpuinfo_max_freq`、Windows 按 `EfficiencyClass` 分级识别）；
   - `--pin e`：限制到 12 个 E-core；
   - `--pin all`（等价 `--pin off`）：不做限制（全部 20 个逻辑核可调度）；
   - `--pin <列表>`：指定集合。
     > **注意 `--pin 0-20`、`--pin all` 与 `--pin off` 等价**：在线 CPU 只有 0–19，内核会忽略掩码中不存在的 CPU；跨线程数比较伸缩曲线时不要绑定到少于线程数的核。

### 4.3 执行命令

```bash
python tools/run_build.py                    # 构建（复用已有 Release 构建时可跳过）

# 全量采集：每家族一个进程、5 次重复，产物为 build/bench/<家族>.json
python tools/run_bench.py --repetitions 5

# 单个家族 + P-core 绑定对照
python tools/run_bench.py BM_EBR_SyncPhase --pin auto --repetitions 5
python tools/run_bench.py BM_EBR_SyncPhase --pin all  --repetitions 5

# §5.7 的三档亲和性采集（每个模式独立目录，避免 JSON 互相覆盖）
python tools/run_bench.py --pin all --repetitions 5 --out build/bench/all   # C20
python tools/run_bench.py --pin p   --repetitions 5 --out build/bench/p     # P8 (CPU 0-7)
python tools/run_bench.py --pin e   --repetitions 5 --out build/bench/e     # E12 (CPU 8-19)
```

`run_bench.py` 用 `bench_all --benchmark_list_tests` 自动发现家族；所有 Google Benchmark 套件都已并入 `bench_all`，默认不再额外运行独立可执行文件。每个家族的 JSON 里含 `context` 字段（`cpu_scaling_enabled`、`aslr_enabled`、`load_avg`、`mhz_per_cpu`、缓存拓扑），可直接用于核对采集前提。

### 4.4 Epoch Batch：B8 / B16 与 B8 / B1

`SKL_ABIX_RCU_EPOCH_BATCH=8` 和 `SKL_ABIX_RCU_EPOCH_BATCH=16` 两种构建均可运行 20T role-based 负载。**当时的测量在 CPU scaling 开启的条件下进行，重复短跑的变异系数约为 29%～44%**，不足以判定哪一个更快，也不足以支持固定的百分比收益；需要在固定频率下重测才能给出结论。

`SKL_ABIX_RCU_EPOCH_BATCH=1` 另作单独测量，因为它决定的是**换出的模块 image 多快被回收**（Windows、关闭 Defender 实时防护、预热页缓存、两种构建交错运行、5 轮 × 3 repetitions）：

| 基准                                                       |    batch 8 |    batch 1 |              |
| ---------------------------------------------------------- | ---------: | ---------: | ------------ |
| `BM_Reload_AlternatingPaths`                               |    17.3 µs |    85.9 µs | **4.97×**    |
| `BM_Reload_SamePath`                                       |    3.62 µs |    3.47 µs | 不变         |
| `BM_Reload_LoadFreeA`（loader 原语；两种构建代码完全相同） |    41.3 µs |    41.1 µs | 一致         |
| `BM_EBR_Synchronize`                                       |       7 ns |      15 ns | 每调用 +8 ns |
| `BM_EBR_TryCollect_Empty`                                  |      10 ns |      10 ns | 不变         |
| `BM_EBR_ReclaimBatch/10000`                                | 239–259 µs | 236–238 µs | 总工作量不变 |

`BM_Reload_LoadFreeA` 在两种构建里跑的是同一份代码，因此 `AlternatingPaths` 的差距只可能来自**卸载时机**：batch=8 时另一个模块保持 mapped，下次 `LoadLibrary` 只是引用计数 +1（8.6 µs/reload）；batch=1 时它被 unmap，每次 reload 都要付一次完整 map（43 µs/reload ≈ 那 41 µs 的原语）。`BM_EBR_GracePeriod/*` 变化的是**形态而非成本**：batch=8 时每 8 次 `synchronize()` 才推进一次 epoch，该基准大多只量到 `retire`；batch=1 时它量到完整的就地宽限期（100 万个退休对象 ≈ 1 ms）。两种情况下总回收工作量相同。

**对默认值的结论**：epoch batch 是**模块卸载延迟**策略，不只是摊薄手段，因此默认维持 8。索引槽数组的回收已不再依赖它：`Domain::retire_eager()` + `synchronize_eager()` 会在下一次调用回收该类（见 [ABIX API](../abix/api_zh.md) 的"两类回收延迟"），于是 reload 可以复用前任的索引缓冲，而模块仍保留批量延迟。

## 5. 代表性结果（跨平台对照）

以下 5.1–5.6 均为 `cpu_time` 的 5 次重复聚合 mean（ns/op，标注除外），每家族一个进程；5.7 改用 `real_time`，见该节说明。"倍数"列 = Windows ÷ Linux，**大于 1 表示 Linux 更快**。

> **数据批次。** 5.1–5.6 是 2026-10-18 的 Windows/Linux 跨平台基线；5.7 是 2026-11-29 在 Linux 上按 C20/P8/E12 三档亲和性重跑的 改动前基线（commit `834c5c4`）；5.8 是热路径改动后的刷新；5.10 是同一实现点的 Windows 刷新（2026-12-03，commit `5643504`），5.11 在 Linux 参考主机上分开记录 checked / bound / raw 三种调用（2026-12-04，commit `a3bccfd`）。2026-11-29 的 reader 快路径修复把 RCU 读侧从 acquire/release + 可增长读者链表改成 seq_cst 握手 + 固定槽位，因此 `BM_EBR_EnterExit`、`BM_EBR_ProtectedLoad`、`BM_EBR_ReaderScalability`、`BM_ABIX_HandleRcuBracket`、`BM_ABIX_Call`、`BM_ABIX_Call_Stamped` 等 reader/括号相关数字不能与 5.1/5.2 的旧值直接比较；改动前基线看 5.7，当前 Linux reader/括号数字看 5.8，当前 Windows 数字看 5.10。

### 5.1 EBR fast path、同步与回收

| 基准                                          | Windows 11 | CachyOS Linux |  倍数 |
| --------------------------------------------- | ---------: | ------------: | ----: |
| `BM_EBR_EnterExit`（1T）                      |      0.527 |         0.477 | 1.10× |
| `BM_EBR_ProtectedLoad`                        |      0.569 |         0.473 | 1.20× |
| `BM_EBR_Synchronize`                          |      6.390 |         6.692 | 0.95× |
| `BM_EBR_TryCollect_Empty`                     |      4.801 |         4.729 | 1.02× |
| `BM_EBR_ReaderScalability/threads:1`          |      0.544 |         0.474 | 1.15× |
| `BM_EBR_ReaderScalability/threads:20`         |      0.739 |         0.699 | 1.06× |
| `BM_EBR_ReaderScalability/threads:32`（超订） |      0.793 |         0.737 | 1.08× |
| `BM_EBR_GracePeriod/1000000`                  |    125,000 |       124,723 | 1.00× |
| `BM_EBR_ReclaimBatch/1`                       |     77.009 |        37.585 | 2.05× |
| `BM_EBR_ReclaimBatch/10000`                   |    322,323 |       163,129 | 1.98× |

`BM_EBR_SyncPhase` 的逐档对照（ns/op）：

| 线程          |    1T |     2T |      4T |      8T |       10T |       20T |
| ------------- | ----: | -----: | ------: | ------: | --------: | --------: |
| Windows 11    | 6.445 | 89.460 | 267.334 | 771.659 | 1,104.911 | 2,831.283 |
| CachyOS Linux | 6.410 | 71.771 | 245.918 | 848.761 |   979.485 | 3,135.634 |

要点：

- **1T 档与裸同步同量级**（Linux 6.410 vs `BM_EBR_Synchronize` 6.692），说明"每家族一个进程"下 1T 的`SyncPhase` 几乎没有读者槽位开销；1T→20T 放大约 **440×（Windows）～489×（Linux）**，近线性且略超线性，即 `synchronize()` 的成本随参与线程数增长，而非随工作量增长。
- Linux 侧逐档边际（每新增一个线程的增量）为：1T→2T 65 ns、2T→4T 87 ns/线程、4T→8T 151 ns/线程、8T→10T 65 ns/线程、10T→20T **216 ns/线程**。最后一段最大，与 8 个 P-core 用完之后线程落到 E-core、且跨簇 cache line 迁移增加相符。
- `BM_EBR_GracePeriod` 从 10K 起每项稳定在 **0.125 ns**，两个平台完全一致——这一支是 ABIX 自身的线性遍历/回收成本，不含平台调用。10/100 档的非单调（小批量下固定开销主导）不改变该结论。
- `BM_EBR_ReclaimBatch` 的每项成本：Linux 在批量 ≥ 100 后稳定在 **16.3 ns/项**，Windows 在 **24～32 ns/项**之间波动。每个 item 是一次 `new int(42)` + 一个延迟 `delete`，所以斜率基本就是平台分配器的路径成本。**线性性**是 ABIX 的性质（两平台都线性），**斜率**由平台分配器决定。

### 5.2 原子操作与调用开销

> 本节的 Windows/Linux 采集早于 §5.7 的 reader 快路径修复，也早于调用快路径加入 name `strcmp`。它保留为历史平台数据；当前 Linux x86-64 调用成本请看 §5.8（C20/P8 为 5.10 ns），当前 Windows 数字看 §5.10。

| 基准                           | Windows 11 | CachyOS Linux |  倍数 |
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

结论：原子抽象层（`raw` / `std::atomic` / ABIX `util::atomic`）不额外收费，且三者在两个平台上完全同档；调用路径的成本也基本一致。差异（`StdFunctionCall`、`ABIX_Call`、`ABIX_Call_Raw`）在 0.2～0.4 ns 量级，属编译器与代码布局差异，不构成平台结论。

多线程争用（16T，ns/op）：

| 基准                                | Windows 11 | CachyOS Linux |
| ----------------------------------- | ---------: | ------------: |
| `BM_Atomic_Inc_Contention`          |    113.351 |       108.714 |
| `BM_Atomic_IncShared`               |     97.461 |       129.875 |
| `BM_Atomic_PerThread_Inc`（未补位） |     88.675 |       113.228 |
| `BM_Atomic_Load_Contention`         |      0.193 |         0.211 |

`Inc_Contention`（同一变量争用）两平台一致，而 `IncShared` 与 `PerThread_Inc` 在 8T/16T 上 Linux 慢28%～34%。这是**尚未定论**的差异，两个候选解释是落核差异（Windows 的 Thread Director 倾向把线程留在P-core，Linux 侧不区分 P/E）与共享 cache line 的跨核往返；`IncShared` 在 8T（未超出 P-core 数量）就已慢34%，而 `PerThread_Inc` 在 8T 基本持平，因此落核不足以解释全部。用 `--pin auto` 与 `--pin all` 对照重跑即可分离。

### 5.3 查找与解析

| 基准                        |    Windows 11 | CachyOS Linux |          倍数 |
| --------------------------- | ------------: | ------------: | ------------: |
| `BM_FindIndex_Only`         |         7.010 |         4.929 |         1.42× |
| `BM_Resolve_WithEBR`        |         7.282 |         5.920 |         1.23× |
| `BM_Resolve_Linear`         |       206.055 |       203.585 |         1.01× |
| `BM_Resolve_Linear_80_20`   |       206.055 |       211.948 |         0.97× |
| `BM_Resolve_Linear_Random`  |       110.491 |       107.428 |         1.03× |
| `BM_Hash_Name_6ch` / `16ch` | 1.959 / 5.218 | 2.384 / 6.202 | 0.82× / 0.84× |
| `BM_HashIndex_Build/1K`     |       945.870 |       817.695 |         1.16× |
| `BM_HashIndex_Build/16K`    |    49,517.368 |    47,796.133 |         1.04× |

`BM_ABIX_LookupCross`（独立可执行文件）的 hash index 与线性扫描交叉点：

| 分布 / 表大小 | Windows hash | Windows linear | Linux hash | Linux linear |
| ------------- | -----------: | -------------: | ---------: | -----------: |
| uniform 16K   |       14.753 |      1,569.475 |     13.872 |    1,549.567 |
| uniform 1K    |        9.452 |        110.910 |      9.252 |      110.415 |
| uniform 64    |        7.917 |         22.810 |      7.883 |       22.161 |
| zipf 16K      |        6.313 |         36.663 |      6.544 |       35.924 |
| zipf 64       |        6.348 |         18.583 |      6.066 |       17.722 |

两个平台的比值一致（uniform 16K 约 106×/112×、zipf 16K 约 5.8×/5.5×、uniform 64 约 2.9×/2.8×），方向与量级相同：HashIndex 的优势集中在 uniform 大表，zipf 分布下因热点集中而收窄。

**口径修正（重要）**：`BM_FindIndex_Only` 与 `BM_Resolve_WithEBR` 曾因每轮调用 `snprintf` 生成名字而被污染约 14 ns（两条基准测值几乎相同，约 21 ns）。改为预格式化后两条同时降到 **7.0 / 7.3 ns**（Windows）与 **4.9 / 5.9 ns**（Linux），EBR 括号的边际成本这才显现。历史数字（约 21 ns、`BM_Resolve_Linear`的约 218 ns）不应再用作查找成本的基线；同一组 16K（`BM_Resolve_Linear` ÷ `BM_FindIndex_Only`）的比值由约 10× 修正为 **29×（Windows）/ 41×（Linux）**。EBR 括号的成本以**直接测量**为准（`BM_ABIX_HandleRcuBracket` ≈ 1.6～1.7 ns 独立；`BM_ABIX_Resolve` 的 `rcu_on − rcu_off` 边际：Windows 约 1.0 ns、Linux 约 0.6 ns），不要从 `WithEBR` 与 `FindIndex_Only` 的差里反推。

### 5.4 热重载与插件加载（由 OS loader 机制主导）

| 基准                                        | Windows 11 | CachyOS Linux |      倍数 |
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

这是两个平台之间最显著的差异，而 ABIX 在这条路径上的代码完全相同（`Object::load` → 平台加载原语 → 建索引 → 发布 → 宽限期）。唯一变化的是平台原语：

- Linux 侧是 `dlopen`/`dlclose`，**同一路径重复打开会命中 ld.so 的已加载映像快速路径**——这正是 `BM_Reload_SamePath` 的定义（反复重载同一个 `.so`）；
- Windows 侧是 `LoadLibrary`/`FreeLibrary`，每次都要走 loader 的完整路径（重定位、TLS、映像节处理），并持有 Loader Lock。

差距随"是否命中已加载快速路径"而收窄：同路径 21×、两模块交替 6.6×、有界回收的交替路径 4.4×（宽限期那部分成本与 OS 无关，占比越大、总倍率越小）。结论与建议：

- `reload` 与 `Object::load/unload` 的**绝对值必须注明平台**；跨平台引用应改用同平台内的相对值（如 `SamePath` 与 `AlternatingPaths` 之比、`_BoundedReclaim` 的开销倍率）。
- "重载成本由映射主导"与"写锁移出加载/宽限期消除的是延迟尖峰而非吞吐"这两条结论方向在两个平台都成立：Linux 侧 `LoadOnly`（8.56 µs）占 `LoadFreeA`（10.39 µs）的 82%，同样是加载主导。

### 5.5 伪共享

| 基准                               |    1T |     16T | 平台    |
| ---------------------------------- | ----: | ------: | ------- |
| `BM_FalseSharing_Padded`（补位）   | 3.346 |   3.817 | Linux   |
| `BM_FalseSharing_Padded`（补位）   | 3.422 |   3.633 | Windows |
| `BM_FalseSharing_Adjacent`（相邻） | 3.371 | 118.126 | Linux   |
| `BM_FalseSharing_Adjacent`（相邻） | 3.340 | 111.719 | Windows |
| `BM_FalseSharing_WritePacked`      | 0.186 |   0.284 | Linux   |
| `BM_FalseSharing_WriteAligned`     | 0.186 |   0.281 | Linux   |

- 自增（RMW）场景：16T 下相邻 118.126 vs 补位 3.817，约 **31×**，padding 有效（Windows 同为 31×）。
- 写场景：16T 下 packed 0.284 vs aligned 0.281，**没有可分辨的惩罚**。该现象在 Windows 上同样存在，因此不是某一平台特有的调度/缓存行为，更可能是基准本身没有构造出跨核写同一 cache line 的争用。**该条目在两个平台上都保留"待查"状态**，不应据此得出"写场景不需要 padding"的结论。

### 5.6 EBR workload 吞吐（items/s）

| 模型 / 线程                              |      1T |        8T |        20T |
| ---------------------------------------- | ------: | --------: | ---------: |
| `synthetic_mixed/read_heavy`（Linux）    | 293.6 M |   164.8 M |    137.7 M |
| `synthetic_mixed/read_heavy`（Windows）  | 194.0 M |   165.9 M |    133.9 M |
| `synthetic_mixed/balanced`（Linux）      | 207.9 M |   157.7 M |    152.7 M |
| `synthetic_mixed/balanced`（Windows）    | 173.5 M |   180.6 M |    156.4 M |
| `synthetic_mixed/write_heavy`（Linux）   | 182.0 M |   140.6 M |    157.0 M |
| `synthetic_mixed/write_heavy`（Windows） | 162.3 M |   179.3 M |    156.3 M |
| `role_based/read_heavy`（Linux）         | 163.3 M | 4,495.5 M | 13,145.4 M |
| `role_based/read_heavy`（Windows）       | 155.1 M |   4,850 M |   15,800 M |
| `role_based/balanced`（Linux）           | 140.1 M | 4,146.0 M | 12,802.8 M |
| `role_based/balanced`（Windows）         | 132.7 M |   4,720 M |   13,910 M |

- **`synthetic_mixed` 在固定工作量下没有并行收益**：20T 相对 1T 反而略降（Linux read_heavy 293.6 → 137.7 M）。瓶颈是 retire/sync 争用，不是可用核心数——**固定工作量的 EBR 负载加线程只增加协调成本**。20T 档两个平台一致（差异 ≤ 3%）；8T 档 Windows 偏高最多 28%（`write_heavy` 140.6 vs 179.3 M、`balanced` 157.7 vs 180.6 M；`read_heavy` 两者持平），方向与 5.2 节的多线程争用差异相同（恰好用满 8 个 P-core 时 Windows 更快），同属待查项。
- **`role_based` 随读线程数增长**：1T→20T 约 80～100×，与线程数同阶（读侧只做 enter/exit，无协调）。Windows 的 20T 比 Linux 高 8%～17%，与 5.2 节的多线程争用差异同源（20T 必然有线程落在 E-core 上）。
- **一处未解释的差异**：`synthetic_mixed` 的 1T 档 Linux 比 Windows 快 12%～51%，而 20T 档两者一致（≤ 3%）。同批采集里其它 1T 基准差异都在 ±10% 内，因此不能用"频率更高"统一解释。**引用 workload 的 1T 绝对值时请在同一平台内比较**；sd 很小（1T read_heavy 合计 0.43 M），这不是噪声。

### 5.7 CPU 亲和性重测（C20 / P8 / E12）

i7-14700K 是 8 P-core + 12 E-core 的混合设计。本节固定其余变量，只改变 CPU 亲和性掩码：

- **C20** = `--pin all`，全部 20 个逻辑核可调度（不设亲和性）；
- **P8** = `--pin p`，CPU 0–7，8 个 P-core；
- **E12** = `--pin e`，CPU 8–19，12 个 E-core。

数据来自 2026-11-29 16:26–17:29 的 Linux 专项采集（commit `834c5c4`，governor=`performance`，`--repetitions 5`，每家族一个进程，默认 `--benchmark_min_time=0.5s`），命令见 §4.3。表中是 `real_time` 的 5 次重复聚合 mean：单线程行与 `cpu_time` 相同，多线程行用 wall time 更能反映超订与跨簇的真实代价。`P8/C20`、`E12/C20` 是耗时比，**大于 1 表示该配置更慢**。

**单线程热路径（ns/op）**

| 基准                           |   C20 |    P8 |    E12 | P8/C20 | E12/C20 |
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

**分配器与句柄文本（ns/op）**

| 基准                              |       C20 |        P8 |       E12 | P8/C20 | E12/C20 |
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

**查找、解析与 HashIndex（ns/op）**

| 基准                                         |        C20 |         P8 |        E12 | P8/C20 | E12/C20 |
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

**引用计数（ns/op）**

| 基准                          |     C20 |      P8 |     E12 | P8/C20 | E12/C20 |
| ----------------------------- | ------: | ------: | ------: | -----: | ------: |
| `BM_RefCount/abix_ref`        |   0.373 |   0.377 |   0.599 |   1.01 |    1.60 |
| `BM_RefCount/abix_shared/1T`  |   6.714 |   6.764 |   8.577 |   1.01 |    1.28 |
| `BM_RefCount/abix_shared/8T`  | 131.058 | 117.505 | 152.520 |   0.90 |    1.16 |
| `BM_RefCount/abix_shared/16T` | 232.902 | 227.979 | 325.713 |   0.98 |    1.40 |
| `BM_RefCount/std_shared/1T`   |   9.388 |   9.381 |  12.493 |   1.00 |    1.33 |
| `BM_RefCount/std_shared/8T`   | 178.256 | 172.157 | 273.941 |   0.97 |    1.54 |
| `BM_RefCount/std_shared/16T`  | 319.702 | 321.690 | 573.818 |   1.01 |    1.79 |

**EBR fast path 与 reader 槽位（ns/op）**

| 基准                                |         C20 |          P8 |         E12 | P8/C20 | E12/C20 |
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

**EBR 同步、宽限期与回收（ns/op）**

| 基准                                  |         C20 |          P8 |         E12 | P8/C20 | E12/C20 |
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

**有界 writer（`synchronize_until`，1 ms 上限）**

| 基准                                 |  C20 ns |       P8 ns |     E12 ns | 超时 C20 | 超时 P8 | 超时 E12 |
| ------------------------------------ | ------: | ----------: | ---------: | -------: | ------: | -------: |
| `BM_EBR_WriterScalabilityBounded/8`  | 613.939 |   1,135.235 |  1,395.940 |    0.00% |   0.03% |    0.00% |
| `BM_EBR_WriterScalabilityBounded/16` | 900.646 | 126,659.004 | 67,497.102 |    0.00% |   9.19% |    2.11% |

**多线程竞争（16T，ns/op）**

| 基准                           |     C20 |      P8 |     E12 | P8/C20 | E12/C20 |
| ------------------------------ | ------: | ------: | ------: | -----: | ------: |
| `BM_Atomic_IncShared/16T`      | 110.964 |  89.368 | 206.230 |   0.81 |    1.86 |
| `BM_Atomic_PerThread_Inc/16T`  | 109.508 | 116.545 | 205.240 |   1.06 |    1.87 |
| `BM_Atomic_Inc_Contention/16T` | 106.125 | 123.183 | 126.820 |   1.16 |    1.20 |

**接口与热重载（ns/op）**

| 基准                               |       C20 |        P8 |        E12 | P8/C20 | E12/C20 |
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

**EBR workload（Mops/s，wall clock）**

| 负载（Mops/s，wall clock）       |   C20 |    P8 |   E12 | P8/C20 | E12/C20 |
| -------------------------------- | ----: | ----: | ----: | -----: | ------: |
| `synthetic_mixed/read_heavy/1T`  | 127.0 | 128.8 |  83.8 |   1.01 |    0.66 |
| `synthetic_mixed/read_heavy/8T`  | 120.3 | 138.7 |  94.1 |   1.15 |    0.78 |
| `synthetic_mixed/read_heavy/20T` | 183.0 |  34.4 |  32.1 |   0.19 |    0.18 |
| `role_based/read_heavy/1T`       | 106.2 | 107.4 |  72.9 |   1.01 |    0.69 |
| `role_based/read_heavy/8T`       | 152.3 | 167.1 | 113.7 |   1.10 |    0.75 |
| `role_based/read_heavy/20T`      | 278.3 | 451.7 | 258.2 |   1.62 |    0.93 |

**要点**

- **单线程：C20 ≈ P8，E12 的代价按路径类型分层。** C20/P8 的比值在 0.99–1.01 之间，说明默认调度本来就把单线程留在 P-core，限制到 8 个 P-core 不改变绝对性能。E12 上原子 load 1.23×、RMW 1.34×、直接调用 1.25×、`strcmp` 2.48×；`CAS` 是 1.00×，说明它由缓存一致性而不是核心频率决定。
- **RCU reader 快路径的 6.33 ns 是改动前成本，不是协议下限。** 改前 `BM_EBR_EnterExit` 在 C20 上是 6.33 ns（E12 9.69 ns），`BM_ABIX_HandleRcuBracket` 8.18 ns，`BM_ABIX_Call` 9.09 ns。2026-11-29 的 reader 快路径修复用 seq_cst 发布-复查握手换掉了 acquire/release，并把读者链表换成固定槽位；§5.1 里 0.5 ns 的 EnterExit 属于修复前的实现。本次改动（release exit + 缓存 Domain 指针）把这三条路径降到 **4.73 / 4.88 / 5.10 ns**；C20/P8/E12 的刷新值见 §5.8，两批数据不要混用。
- **分配器：默认表只比 malloc 多约 0.5 ns，但 E12 放大了差距。** `BM_Allocator_AllocFree` 4.01 ns vs `BM_Malloc_Free` 3.54 ns（C20），E12 上分别是 8.46 vs 5.38 ns（2.11× vs 1.52×）——多出来的状态检查与间接调用在 E-core 上更贵。`OwnedText` 首次 assign 比 `std::string` 快（4.16 vs 6.36），复用 assign 反而慢（4.12 vs 3.35）：`OwnedText::assign` 按契约每次释放再分配，`std::string` 保留 capacity。
- **查找：线性扫描对核心类型最敏感（E12 4.27×），HashIndex 命中/miss 约 1.9×，`BM_Resolve_WithEBR` 只有 1.24×。** 后者被 EBR 括号和短路径主导，访存延迟被摊薄。16K 的 HashIndex build/rebuild 约 47 µs，E12 1.36–1.41×。
- **引用计数：单线程 `SharedPtr` 6.71 ns，`std::shared_ptr` 9.39 ns；16T 同对象争用时 C20 与 P8 接近（233 vs 228 ns），E12 326 ns（1.40×）。** 多出的核数没有收益，因为所有线程都在同一条 refcount 缓存行上；E-core 的一致性延迟更高。
- **同步与宽限期：`Synchronize` 7.36 ns、`SyncPhase/1T` 7.96 ns 与旧基线同量级；`GracePeriod/1000000` 三档都是 125 µs**，因为它是 reader 临界区里的 `busy_wait_ns`，与核心类型无关，是一个很好的"测量本身没有被亲和性污染"的对照。`SyncPhase/20T` 在 E12 上 12.1 µs（C20 2.88 µs，4.22×），20 个线程在 12 个 E-core 上超订并在同一个 epoch 行上争用。
- **reader 数超过物理核数会制造"像死锁"的长等待。** `BM_EBR_WriterScalability/16 readers`：C20 202 ns，P8 29.8 µs（147.6×），E12 8.25 µs（40.9×）。有界版本 `/16` 在 P8 上 126.7 µs、9.19% grace period 超时；E12 67.5 µs、2.11%；C20 0.90 µs、0%。这再次确认是调度器抢占 + 无界 grace wait，而不是 EBR 死锁；reader 数 ≤ 物理核数，或用 `synchronize_until` 给上限。
- **接口与热重载：C20 ≈ P8，E12 1.38–2.11×；短分支路径例外**（`Interface_CachedCall`/`ProxyCall` 约 1.1×）。重载仍由 OS loader 主导，E12 的 1.9× 与 §5.4 的 Windows/Linux 差异是两件独立的事。
- **workload：`synthetic_mixed` 的 20T 在 P8 上只有 34.4 Mops/s（C20 183.0），因为 20 个线程在 8 个 P-core 上超订，并在 retire/sync 点互相等待；`role_based` 的纯 reader 负载在 P8 上反而最高（451.7 vs C20 278.3），因为避开了跨 P/E 簇的槽位/epoch 行争用。** Mops/s 由 `real_time` 与固定的 10,000,000 ops/迭代计算，不是 GB 的 `items_per_second`（后者在多线程下的口径会混入线程数）。
- **引用规则：** 本节是 Linux 单平台数据；跨平台比较以 §5.1–5.6 的 2026-10-18 基线为准，reader/EBR 括号数字按平台引用 §5.8（Linux，改动后）或 §5.10（Windows）；§5.7 是这些路径的改动前基线。P8/E12 的线程数超过物理核数时只用于观察退化，不作为扩展性上限。

### 5.8 热路径改动后的刷新

5.7 采集之后合入两处实现层改动：`Domain::exit()` 用 release store 发布静止态，不再付第二条 seq_cst `xchg`；`DomainProxy::process()` 每个镜像缓存一次进程级指针，不再每次访问都跨 C ABI。两者都不改变 RCU 协议、Domain 的所有权或跨 DSO 的同一性契约。正确性论证见 [`docs/abix/api.md`](../abix/api.md) 的读侧内存序说明，`test/rcu/rcu_tso_check.py` 是对发布/退出握手的穷举 TSO 模型，内存序一旦放宽就会失败。

下表于 2026-11-29 在与 5.7 相同的主机和构建配置上重跑（Linux，governor=`performance`，`--repetitions 5`，每家族一个进程，`cpu_time`；C20 = 全部 20 个 CPU，P8 = CPU 0–7，E12 = CPU 8–19）。只列出包含 reader 括号或每次调用 `instance()` 的路径；`Interface_*`、HashIndex、allocator、refcount 与 reload 行没有变化，仍引用 5.7。

| Benchmark                      | 改前（C20） |  C20 |   P8 |   E12 | P8/C20 | E12/C20 |
| ------------------------------ | ----------: | ---: | ---: | ----: | -----: | ------: |
| `BM_EBR_EnterExit`             |        6.42 | 4.73 | 4.71 |  5.84 |   1.00 |    1.23 |
| `BM_EBR_ProtectedLoad`         |        6.47 | 4.73 | 4.73 |  5.56 |   1.00 |    1.18 |
| `BM_Domain_EnterExit_Instance` |        9.08 | 4.73 | 4.73 |  5.98 |   1.00 |    1.26 |
| `BM_Domain_EnterExit_Hoisted`  |        6.41 | 4.73 | 4.72 |  5.83 |   1.00 |    1.23 |
| `BM_ABIX_HandleRcuBracket`     |        8.18 | 4.88 | 4.92 |  6.04 |   1.01 |    1.24 |
| `BM_ABIX_Call`                 |        9.09 | 5.10 | 5.10 |  6.42 |   1.00 |    1.26 |
| `BM_ABIX_Resolve/rcu_on/1K`    |        9.10 | 6.38 | 6.38 | 11.73 |   1.00 |    1.84 |
| `BM_ABIX_Resolve/rcu_on/16K`   |        9.46 | 6.80 | 6.78 | 12.86 |   1.00 |    1.89 |
| `BM_EBR_ReaderScalability/1T`  |        6.33 | 4.73 | 4.73 |  5.71 |   1.00 |    1.21 |

要点：

- **括号从两条 locked 操作降到一条。** 4.73 ns 是当前"发布-复查"协议的下限：`enter()` 仍需要 seq_cst store 来保证与复查 load 之间的 StoreLoad 顺序，`exit()` 只需要 release。改前的 6.33 ns 是两条 `xchg`，其中 `exit()` 约占 1.7 ns。
- **每次调用的 Domain 取址成本消失。** `BM_Domain_EnterExit_Instance`（改前 9.08 ns）现在与 `_Hoisted` 相同，都是 4.73 ns，因为 `instance()` 不再每次做两次跨 DSO C ABI 调用。
- **`BM_ABIX_Call` 5.10 ns，相对改前 9.09 ns 下降 44%。** 引用组合测量值，不要用单项 delta 相加：这些循环受 locked store 的延迟约束，去掉一个串行点的收益取决于还有多少独立工作能填进 store-buffer 窗口。空括号循环是 4.73 ns，而工作更多的 `Call` 循环是 5.10 ns，原因相同——它的校验和间接调用与 locked 操作重叠了。
- **带 RCU 的 Resolve 在 1K 上是 6.38 ns**（改前 9.10 ns）；`rcu_off` 仍是约 4.4 ns，因此该循环里括号的边际成本从约 4.7 ns 降到约 2 ns。
- **E12 仍然更贵，但绝对值下降。** `BM_ABIX_Call` 的 E12 从 5.7 的 11.67 ns 降到 6.42 ns；E12/C20 比值从 1.28× 升到 1.48×，是因为 P-core 降得比 E-core 更快。本次没有重测多线程 reader/扩展性行；不要从 1T 行推断它们的新值。
- **复现：** 在 `build/Release/bin` 下，`taskset -c 0-19|0-7|8-19 ./bench_all --benchmark_filter='^BM_ABIX_Call$' --benchmark_repetitions=5 --benchmark_report_aggregates_only=true`，每个 benchmark 一个进程。

### 5.9 Guarded-Call 探针

本节是决策输入，不是已发布 API。Guarded call 允许调用方用一个 `rcu::LockGuard` 覆盖多次 `Function` 调用，跳过每次调用的 `enter()`/`exit()`。API 现在已经存在（`call(guard, ...)` / `try_call(guard, ...)`），因此探针保留两层：raw adapter（外层 `LockGuard` + `Function::raw().fn`）是下限，guarded 行则包含每次调用的 image/entry 校验。

所有数据为 P-core、每家族一个进程、`--repetitions 5`、`cpu_time`。

| 每次 Guard 的调用数 | 同一 Function（ns/call） | 同 image 四个条目 | 两个 image |
| ------------------: | -----------------------: | ----------------: | ---------: |
|                   1 |                     3.78 |              3.97 |       5.67 |
|                   4 |                     1.37 |              1.28 |       1.70 |
|                   8 |                     1.25 |              1.04 |       1.21 |
|                  16 |                     1.19 |              1.02 |       1.13 |
|                  32 |                     1.16 |              0.98 |       1.09 |

对照：本节 5.9 采集中的 `BM_ABIX_Call`（每次调用的括号 + 校验）是加入 name `strcmp` 之前的 4.16 ns；当前 checked 调用为 5.10 ns（§5.8），bound 调用为 3.97 ns，`BM_ABIX_Call_Raw`（无括号、无校验）为 1.14 ns（§5.11）。raw adapter 在每次 Guard 八次调用时已经接近裸调用下限；剩余的括号成本低于 0.1 ns/call。单次调用的 guarded 行不能读成"比 `BM_ABIX_Call` 更快"：这些循环受 locked publish 的延迟约束，普通调用里的校验工作会填进同一个窗口。

真实 guarded 路径包含每次调用的校验，因此平台高于 raw 下限：

| 每次 Guard 的调用数 | `call(guard, ...)`（ns/call） |
| ------------------: | ----------------------------: |
|                   1 |                          4.50 |
|                   4 |                          2.87 |
|                   8 |                          2.87 |
|                  16 |                          2.81 |
|                  32 |                          2.82 |

括号被摊薄后，约 1.7 ns 的 image/entry 校验会在每次调用上暴露出来。它仍比普通 `BM_ABIX_Call`（§5.8 的 5.10 ns）低约 32%；4.16 ns 是加入 name `strcmp` 之前的采集，并且从四次调用开始就进入平台。单次 guarded 调用（4.50 ns）比普通调用更慢，因此只有批量才值得显式 Guard。

Writer 侧用 `synchronize_eager()` 测量（每次迭代请求一次真实宽限期），读者循环执行 guarded batch。`hold` 是 Guard 内人为的 `busy_wait`，属于最坏情况，不是推荐用法。

| 读者数 | 每次 Guard 调用数 | 额外持有 | Reader p50 | Writer avg |   p50 |   p95 |   p99 |     Max |
| -----: | ----------------: | -------: | ---------: | ---------: | ----: | ----: | ----: | ------: |
|      1 |                 1 |        0 |         32 |        207 |   128 |   128 |   128 | 155,840 |
|      4 |                 1 |        0 |         32 |        427 |   256 |   512 |   512 | 473,348 |
|      4 |                16 |        0 |         51 |        431 |   256 |   512 |   512 | 275,057 |
|      4 |               256 |        0 |        256 |        329 |   256 |   256 |   256 | 465,277 |
|      4 |                 1 |     1 µs |      1,024 |      1,096 | 1,024 | 1,024 | 1,024 | 722,286 |
|      4 |                 1 |    10 µs |      8,192 |     10,103 | 8,192 | 8,192 | 8,192 | 833,858 |

- 分位数来自现有的 2 的幂延迟桶，因此 p50=1,024 表示"落在 1,024–2,047 ns 之间"。Max 由调度器抢占主导，仅作完整性记录，不能当作尾延迟 SLA。
- 当人为持有时间占主导时，writer 的 p50 跟随 Guard 持有时间（1 µs → 1,024 ns；10 µs → 8,192 ns 桶）。在四个读者、Guard 很短时，writer 还必须等到四个读者同时都在保护区外的窗口，所以 4/1 的 256 ns 高于单个 reader 自己的 32 ns。
- 对 API 的含义：显式 `LockGuard&` 参数只有在契约同时规定"只持有有界 batch、不要在 Guard 内阻塞"时才是正确的。真实 guarded 路径在四到八次调用时进入平台；更长的 batch 只会扩大 writer 的等待窗口，因此文档给出 4–8 的推荐范围，而不是"越大越好"。

复现：

```bash
LD_LIBRARY_PATH=../lib taskset -c 0-7 ./bench_all \
  --benchmark_filter='^BM_ABIX_Call_(Batch|BatchSameImage|BatchCrossImage|Guarded)' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true

LD_LIBRARY_PATH=../lib taskset -c 0-7 ./bench_all \
  --benchmark_filter='^BM_ABIX_GuardWriterLatency' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

### 5.10 Windows 刷新（2026-12-03，commit `5643504`）

本节把 Windows 侧刷新到与 §5.8 相同的实现点。§5.1/5.2 的 Windows 列采集于 reader 快路径修复之前（`BM_EBR_EnterExit` 0.527 ns），不能与当前代码混用；§5.8 是 Linux 的当前基线，本节是 Windows 的当前基线。

采集条件与 §4.1 同一台主机：i7-14700K（8 P-core + 12 E-core，超线程关闭）、64 GiB、Windows 11 专业版 10.0.26300；高性能电源方案，防火墙关闭，Defender 实时防护关闭；g++ 16.2.0（MSYS2 UCRT64），Release（`-O3 -DNDEBUG`），`SKL_ABIX_DEVELOPMENT=OFF`；Google Benchmark v1.10.0（§5.1–5.6 为 v1.9.5）。`--repetitions 5`，每家族一个进程，`cpu_time`；C20/P8/E12 的定义与 §5.7 相同。workload 的 Mops/s 按 `real_time` 与固定 10,000,000 ops/迭代计算，并取 3 次独立采集的中位数；其余表为单次采集的 5 次重复聚合。产物为 `build/bench/windows_{c20,p8,e12}/`，每目录 129 个 Google Benchmark JSON。

**当前热路径（ns/op）**

| Benchmark                      | Win C20 | Win P8 | Win E12 | Linux C20（§5.8） | Win/Linux |
| ------------------------------ | ------: | -----: | ------: | ----------------: | --------: |
| `BM_EBR_EnterExit`             |   4.708 |  4.771 |   6.166 |              4.73 |      1.00 |
| `BM_EBR_ProtectedLoad`         |   4.671 |  4.750 |   5.219 |              4.73 |      0.99 |
| `BM_Domain_EnterExit_Instance` |   4.771 |  4.660 |   6.000 |              4.73 |      1.01 |
| `BM_Domain_EnterExit_Hoisted`  |   4.736 |  4.774 |   6.062 |              4.73 |      1.00 |
| `BM_ABIX_HandleRcuBracket`     |   4.918 |  4.967 |   5.692 |              4.88 |      1.01 |
| `BM_ABIX_Call`                 |   6.094 |  6.166 |  12.835 |              5.10 |      1.19 |
| `BM_ABIX_Resolve/rcu_on/1K`    |   6.334 |  6.501 |  13.811 |              6.38 |      0.99 |
| `BM_ABIX_Resolve/rcu_on/16K`   |   6.752 |  6.766 |  14.648 |              6.80 |      0.99 |
| `BM_EBR_ReaderScalability/1T`  |   4.781 |  4.794 |   5.887 |              4.73 |      1.01 |

**EBR 同步、宽限期与回收（ns/op）**

| Benchmark                                     |     C20 |      P8 |     E12 |
| --------------------------------------------- | ------: | ------: | ------: |
| `BM_EBR_Synchronize`                          |   8.440 |   8.454 |  10.693 |
| `BM_EBR_TryCollect_Empty`                     |   4.750 |   4.660 |   6.083 |
| `BM_EBR_GracePeriod/1000000`                  | 121,652 | 123,326 | 129,464 |
| `BM_EBR_ReclaimBatch/1`                       |  79.869 |  79.520 | 147.321 |
| `BM_EBR_ReclaimBatch/10000`                   | 308,789 | 310,595 | 603,376 |
| `BM_EBR_SyncPhase/1T`                         |   8.371 |   8.287 |  10.986 |
| `BM_EBR_SyncPhase/20T`                        | 2,783.2 | 1,167.7 | 2,163.8 |
| `BM_EBR_ReaderScalability/threads:20`         |  41.562 |  21.719 |  17.160 |
| `BM_EBR_ReaderScalability/threads:32`（超订） |  28.774 |  22.070 |  17.984 |

**查找与 HashIndex（ns/op）**

| Benchmark                                    |      C20 |       P8 |      E12 | 旧 Windows（§5.3） |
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

† `BM_Resolve_WithEBR` 含 reader 括号，旧值属于快路径修复前，不能与当前值直接比较。

**热重载（ns/op）**

| Benchmark                                   |      C20 |       P8 |       E12 | 旧 Windows（§5.4） |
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

**伪共享（ns/op）**

| Benchmark                                 |   C20 |    P8 |   E12 | 旧 Windows（§5.5） |
| ----------------------------------------- | ----: | ----: | ----: | -----------------: |
| `BM_FalseSharing_Padded/threads:1`        | 3.407 | 3.407 | 4.238 |              3.422 |
| `BM_FalseSharing_Padded/threads:16`       | 3.535 | 3.464 | 4.258 |              3.633 |
| `BM_FalseSharing_Adjacent/threads:1`      | 3.437 | 3.422 | 4.219 |              3.340 |
| `BM_FalseSharing_Adjacent/threads:16`     | 133.4 | 53.32 | 22.66 |            111.719 |
| `BM_FalseSharing_WritePacked/threads:16`  | 0.317 | 0.191 | 0.402 |                  — |
| `BM_FalseSharing_WriteAligned/threads:16` | 0.318 | 0.188 | 0.410 |                  — |

**分配器（ns/op）**

| Benchmark                         | Win C20 | Win P8 | Win E12 | Linux C20（§5.7） |
| --------------------------------- | ------: | -----: | ------: | ----------------: |
| `BM_Malloc_Free`                  |  20.592 | 20.508 |  39.411 |             3.536 |
| `BM_Allocator_AllocFree`          |  20.996 | 21.582 |  41.999 |             4.014 |
| `BM_Allocator_AllocFreeTemporary` |  21.219 | 22.307 |  42.376 |             4.157 |
| `BM_Allocator_Aligned64`          |  20.675 | 21.582 |  42.188 |             7.444 |
| `BM_Mem_CreateDestroy`            |  21.387 | 21.582 |  42.578 |             4.073 |
| `BM_Mem_CreateDestroyTemporary`   |  21.387 | 20.857 |  43.318 |             4.091 |

**EBR workload（Mops/s，wall clock）**

| workload（read_heavy） |   C20 |    P8 |   E12 |
| ---------------------- | ----: | ----: | ----: |
| `synthetic_mixed/1T`   | 107.9 | 108.4 |  64.3 |
| `synthetic_mixed/8T`   | 148.9 | 137.5 |  55.4 |
| `synthetic_mixed/20T`  | 132.9 |  36.4 |  26.8 |
| `role_based/1T`        | 120.7 | 106.6 |  68.0 |
| `role_based/8T`        | 250.1 | 232.6 | 167.2 |
| `role_based/20T`       | 422.9 | 468.6 | 346.8 |

**要点**

- **Windows 的单线程热路径已经和 Linux 当前基线对齐。** 括号、`Domain` 取址、带括号 Resolve 的 Win/Linux 比值在 0.99–1.01；`BM_ABIX_Call` 为 6.09 vs 5.10 ns（1.19×），差异来自调用路径的 name `strcmp`/校验在 Windows 代码布局下更贵，而不是括号本身。
- **E-core 惩罚在 Windows 上更大。** `BM_ABIX_Call` 的 E12/C20 为 **2.11×**（Linux 1.26×），`BM_Strcmp_ShortName` 为 **3.71×**（1.611 → 5.971 ns；Linux 2.48×），带括号 Resolve 为 2.18×。E12 的绝对 ns 必须注明平台。
- **20T reader 在 P8 上快于 C20，两个平台方向一致。** `BM_EBR_ReaderScalability/threads:20` 的 P8/C20 为 **0.52**（41.56 → 21.72 ns）；§5.7 的 Linux 改动前基线是 0.54（70.12 → 38.13 ns）。固定读者槽位在同一批核上重复使用，比分散到 20 个核更省一致性流量。
- **宽限期与回收仍然平台可分离。** `GracePeriod/1000000` 为 121.7 µs，折合 **0.1217 ns/项**（文档两平台基线 0.125）；`ReclaimBatch/10000` 折合 **30.9 ns/项**（Linux 16.3），与 §5.3/§6 给出的 Windows 24–32 ns/项区间一致，斜率由平台分配器决定。
- **分配器是本轮最大的平台差。** Windows 的 `malloc/free` 约 **20.5 ns**，是 Linux §5.7 值（3.54 ns）的 **5.8×**；这条差距同时解释了回收斜率（30.9 vs 16.3 ns/项）和 `synthetic_mixed` 写路径的吞吐差。
- **查找、重载、伪共享仍与旧 Windows 值同档。** `HashIndex_Build/16K` 从旧 Windows 的 49.5 µs 降到 **26.8 µs**（约 1.85×，属于后续实现改动）；`Reload_SamePath` 为 3.72 µs，Linux 为 172 ns（约 21×），§5.4 的 loader 结论不变；伪共享补位在 C20 16T 下为 3.54 vs 133.4 ns（**37.7×**，旧值 31×）。
- **workload 的方向与 Linux 一致，但 20T 绝对值要带 pin 方式。** `role_based/20T` 在 P8 最高（468.6 vs C20 422.9、E12 346.8），与 §5.7 的 Linux 顺序（451.7 / 278.3 / 258.2）相同；`synthetic_mixed/20T` 在 P8/E12 超订后跌到 36.4/26.8（C20 132.9），因为 20 个 writer 线程都在 retire/sync 点排队。`synthetic_mixed/20T` 的 C20 在多次采集间波动较大（约 83–205 Mops/s），引用时用同平台相对值，不要当固定上限。
- **引用规则：** 本节是 Windows 单平台数据（commit `5643504`）。reader/括号与调用成本引用 §5.8（Linux）/本节（Windows）；§5.1/5.2 的 Windows 列只保留为历史基线。跨平台绝对 ns 必须注明平台；跨平台比较优先用同平台内的相对值。

### 5.11 checked / bound / raw 三种调用口径（2026-12-04 刷新）

`BM_ABIX_Call`、`BM_ABIX_BoundCall` 与 `BM_ABIX_Call_Raw` 回答的是三个不同问题，不能合并成一个"ABIX 调用成本"。下表来自同一台主机、同一个 commit 的一次采集，三行可以直接比较：

| 路径                  | 基准                | ns/次 | 每次调用的保护                                     |
| --------------------- | ------------------- | ----: | -------------------------------------------------- |
| checked `call()`      | `BM_ABIX_Call`      |  5.10 | RCU 括号 + image 身份 + 名字哈希 + `strcmp` + 签名 |
| bound `bind().call()` | `BM_ABIX_BoundCall` |  3.97 | RCU 括号 + image 身份；名字/签名只校验一次         |
| raw `.fn`             | `BM_ABIX_Call_Raw`  |  1.14 | 无；指针只在当前 image 存活期间有效                |

采集口径：Linux x86-64，Intel Core i7-14700K（20 CPU），GCC 16.2.1，Release，commit `a3bccfd`，2026-12-04，`--benchmark_repetitions=5 --benchmark_report_aggregates_only=true`，CPU-time median。本次采集时 harness 报告 CPU scaling 开启；CV 均不高于 0.10%，但绝对数只作为该主机的参考，不作为平台下限。不要把这三行与 5.1–5.6 的 2026-10-18 Windows/Linux 基线混用，也不要把 checked `call()` 与零开销直接调用对比时把 bound 或 raw 当成同一条路径。

复现：

```bash
LD_LIBRARY_PATH=../lib ./bench_all \
  --benchmark_filter='^BM_ABIX_(Call|BoundCall|Call_Raw)$' \
  --benchmark_repetitions=5 --benchmark_report_aggregates_only=true
```

## 6. 跨平台差异的来源

| 类别                  | 表现                                                                                 | 引用规则                                                                                                          |
| --------------------- | ------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------- |
| 芯片与缓存一致性决定  | 原子 load/store/inc、EBR 括号、`Domain` enter/exit、调用开销、伪共享：两平台 ±10% 内 | 可跨平台引用方向与量级；绝对 ns 仍应注明平台                                                                      |
| OS loader 决定        | `Reload` / `Object::load-unload` / 路径解析：Linux 快 2.7～21×                       | **必须注明平台**；跨平台只用同平台内的相对值                                                                      |
| OS 分配器决定         | `BM_EBR_ReclaimBatch` 的斜率（Linux 16.3 ns/项 vs Windows 24～32 ns/项）             | 线性性是 ABIX 的，斜率是平台的                                                                                    |
| 平台无关（ABIX 自身） | `BM_EBR_GracePeriod` 每项 0.125 ns（两平台一致）；`SyncPhase` 的近线性放大           | 可跨平台引用                                                                                                      |
| 尚未定论              | 多线程自增 8T/16T（Linux 慢 28～34%）、`synthetic_mixed` 1T 档                       | 只作同平台内的相对比较；第 5.7 节的 P8/E12/C20 对照给出了 16T 档的近因（跨 P/E 簇 + 超额订阅），8T 档仍需重测定位 |

因此本文不提供"两平台总排名"：同一个基准在两列里可能相差 1.0×（芯片主导）或 21×（OS 主导），把两列混在一起排序会得到无意义的结论。

## 7. 性能分析方法

建议按以下顺序分析，而不是先从单个异常数字推导原因：

1. 先确认 Release 构建、工作量计数和 benchmark filter 正确；用 `run_bench.py` 时检查 JSON 的 `context`（`cpu_scaling_enabled` 应为 `false`、`load_avg` 不应有外部负载）。
2. 使用 `SyncPhase` 判断同步路径是否随线程数退化。
3. 使用 `synthetic_mixed` 比较固定总工作量的扩展性。
4. 使用 `role_based` 判断目标 read-mostly 场景下的实际吞吐量。
5. 对 B8、B16（当回收延迟重要时还包括 B1）与 threshold 做邻域扫描，而不是只测 8、16、32 这些整齐数字。
6. 至少重复 10 次，记录 median、p90、标准差和 CV；CV 较高时只报告"结果不确定"。
7. 涉及加载/重载的结论必须在**目标平台**上取数（第 5.4 节），涉及线程扩展性的结论必须固定 CPU 亲和性。

需要重点关注的潜在瓶颈包括：

```mermaid
graph TD
    A[reader enter/exit] --> B[共享 epoch 读取]
    C[synchronize] --> D[writer 竞争]
    C --> E[epoch 原子 RMW]
    C --> F[reader scan / grace period]
    C --> G[retire 发布与回收]
```

`alignas`、epoch batching 和 publish batching 只能在对应路径的测量结果支持时保留。全局 padding 可能降低 cache 利用率，批处理则可能增加回收延迟；它们都不是无条件优化。

## 8. 配置与建议

| 参数                           | 作用                                                                                                 |
| ------------------------------ | ---------------------------------------------------------------------------------------------------- |
| `SKL_ABIX_RCU_CACHE_LINE_SIZE` | 竞争字段的 cache-line 隔离大小                                                                       |
| `SKL_ABIX_RCU_EPOCH_BATCH`     | 批量类的回收延迟：多少次 `synchronize()` 推进一次 epoch，因而也决定换出的模块 image 保持 mapped 多久 |
| `SKL_ABIX_RCU_BATCH_PUBLISH`   | retire 对象发布到全局列表前的批量大小                                                                |

当前默认值为 epoch batch 8。它应被视为保守默认值，而不是对所有 CPU 和负载都最优。改动前需要记住两点：

- 它同时是**延后卸载**的控制量，不只是摊薄手段：调低它换来"退休对象（与可复用的索引缓冲）更早释放"，代价是每次交替重载都要付一次全新模块 map；
- `synchronize_eager()` **不受**它影响——即时回收总在下一次调用发生——所以索引缓冲复用不依赖这个值。

修改默认值前，应在目标平台上以 Release 构建、固定 CPU 亲和性、稳定频率（governor=`performance`）和足够重复次数重新测量，并且**同时跑 `Reload` 家族**（不只是 EBR 家族）：该效应最先表现为 loader 退化。

## 9. 局限性

- 当前结果只说明 ABIX 在给定实现和给定负载下的行为，不能推广为通用 RCU 或通用并发容器结论。
- 本文的两个平台是**同一台机器**的双系统，所以"跨平台"指的是跨操作系统与工具链，**不是跨硬件或跨架构**；不同 CPU 拓扑（核数、P/E 比例、NUMA）与不同架构（x86-64 / AArch64）的绝对吞吐量都不可直接排名；ABIX 已适配 AArch64，且基准套件可在 Apple Silicon 上运行（见 §4.1），但本文尚未给出 ARM 性能数据。
- 绝对吞吐量随平台、编译器、频率策略与后台负载变化；`docs/benchmark` 之外的历史数字若无原始输出与完整环境信息，无法独立复核。
- CPU scaling、线程迁移、Turbo、温度、NUMA、ASLR 和后台任务都会影响短 benchmark；本文数据的前提是第 4.2 节的三条。
- 第 5.2 节的多线程争用差异与第 5.6 节的 1T 差异仍未定论，已按"待查"标注。
- 性能测试不能替代正确性测试；修改回收和同步逻辑后应先运行完整测试套件。

## 10. 完整基准套件

### 执行方式

推荐用 `tools/run_bench.py`（每家族一个进程、自动发现家族、同批覆盖独立可执行文件、输出 JSON）：

```bash
python tools/run_bench.py --repetitions 5                 # 全量
python tools/run_bench.py BM_EBR_SyncPhase --pin auto     # 只跑指定家族，绑定 P-core
python tools/run_bench.py --list                          # 列出将要运行的内容
```

需要手工运行单个二进制时（例如为了看到被 runner 捕获的诊断输出），从 `build/Release/bin` 启动；运行时库位于 `build/Release/lib`，构建树的 RUNPATH 已指向该目录：

```bash
cd build/Release/bin && LD_LIBRARY_PATH=../lib ./bench_all \
  --benchmark_filter='BM_EBR_Workload/role_based/(read_heavy|balanced|write_heavy)/20T' \
  --benchmark_min_time=1s \
  --benchmark_repetitions=10 \
  --benchmark_report_aggregates_only=true
```

`bench_all` 是唯一的 Google Benchmark 入口。源码按模块组织在 `bench/core`、`bench/abix` 和 `bench/ebr` 下；`bench/ebr/register.cpp` 在静态初始化阶段注册 EBR 家族，`main()` 来自 `benchmark::benchmark_main`。两个独立 chrono 探针（`bench_hashindex_build`，以及仅开发构建的 `bench_rcu_probe`）保留自己的 `main()`，不并入 `bench_all`。

### 结果文件

`run_bench.py` 为每个家族写一个 JSON（`build/bench/<家族>.json`），内含 `context`（环境快照）、每次重复的 `iteration` 行与 `mean`/`median`/`stddev` 聚合行。本文第 5 节的所有数字都取自这些聚合行，口径与 runner 的终端汇总表一致。

## 11. 参考

- [ABIX README](../../README_ZH.md)
- [Google Benchmark User Guide](https://github.com/google/benchmark)
- [User-Level Implementations of Read-Copy Update](https://doi.org/10.1109/TPDS.2011.159)
- [ABIX 与主流插件 / 运行时框架对比](competitors_zh.md) —— 按成本层级对比 COM、Qt、Unity、Unreal,以及 ABIX 不适用的地方
