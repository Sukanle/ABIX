---
name: abix-refactor
description: Use when planning or executing an incremental refactor of an existing native codebase to adopt ABIX components. Covers baseline capture, seam selection, contract introduction, dual-run verification, migration, and rollback. Do not use for greenfield component selection alone.
---

# ABIX Refactor Playbook

## Objective

Move one real boundary onto an ABIX component without destabilizing the rest of the system. The unit of change is a **seam**, not a repository.

This skill is the project-level workflow. For the Interface component itself, use [`../abix-interface/SKILL.md`](../abix-interface/SKILL.md). For choosing a component, use [`../abix-component-selection/SKILL.md`](../abix-component-selection/SKILL.md). For ABI baselines and CI, use [`../abix-abi-governance/SKILL.md`](../abix-abi-governance/SKILL.md).

## Principles

1. **Boundary first.** Refactor a real DLL/plugin/SDK/cross-language seam. Do not introduce ABIX into code with no binary boundary.
2. **Characterize before change.** Capture behavior, ABI, performance, and failure modes before touching the seam.
3. **Strangler pattern.** The old path stays valid until the new path is proven. No big-bang rewrite.
4. **No behavior change in the contract introduction.** Phase 1 should be a pure adapter/wiring change.
5. **Keep the native fast path.** Resolve at bind time; do not add per-call dispatch.
6. **Verify with artifacts, not intuition.** Use ABI diff/verify, tests, and measurements.
7. **One seam at a time.** Finish, verify, and document before starting the next.
8. **Rollback is a feature.** Every phase must be reversible.

## Phase 0 — Baseline

Capture the current state before editing.

| Baseline         | How                                                                                                                             |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| Build matrix     | Compilers, standards, targets, CRT/allocator, exceptions/RTTI                                                                   |
| Test suite       | Unit/integration/plugin tests; record pass/fail and flaky tests                                                                 |
| ABI baseline     | Generate `.abix` for the public surface if AMC is available; otherwise record symbols, struct sizes/offsets, exported functions |
| Plugin inventory | Which modules implement/extend what; load/unload behavior; versioning                                                           |
| Performance      | Call latency, load time, memory; record platform/compiler                                                                       |
| Failure modes    | Missing library, wrong version, unload while busy, double release                                                               |
| Ownership map    | Who allocates, who destroys, which module owns each object                                                                      |

Exit criteria: a reproducible baseline and a test command that can prove "no behavior change" later.

## Phase 1 — Choose the seam

Score candidate seams:

| Criterion   | Question                                                               |
| ----------- | ---------------------------------------------------------------------- |
| Pain        | Is this where ABI breaks/plugin crashes/binding drift actually happen? |
| Isolation   | Can it change without touching unrelated modules?                      |
| Testability | Can we test provider and consumer independently?                       |
| Ownership   | Is the allocation/release boundary clear?                              |
| Rollback    | Can we keep the old path behind a switch?                              |
| Payoff      | Does it prove the component on a real boundary?                        |

Prefer a seam with a small surface and a real failure mode. Avoid starting with the largest public SDK or the most coupled plugin.

## Phase 2 — Introduce the contract

Do not change behavior yet.

For Interface:

1. Define the contract (name, version, methods, slots, ownership).
2. Add free-function adapters around the existing types.
3. Register implementations in a catalog.
4. Bind one consumer through the contract.
5. Keep the old virtual/dlsym path in place.

For DLL binding:

1. Wrap existing exported functions in an ABIX table.
2. Add typed handles on the consumer side.
3. Keep the old loader path in place.

For AMC/ABI governance:

1. Define the public surface in `.abic.toml`.
2. Generate an `.abix` baseline.
3. Compare current vs baseline; record the report.
4. Do not change the surface in the same step.

For ABIX-STD:

1. Identify the data crossing the boundary.
2. Map to a borrow/own/copy contract.
3. Add views/adapters beside the existing types.
4. Do not change ownership yet.

Exit criteria: old and new paths coexist; all existing tests pass; the new path is exercised by at least one test.

## Phase 3 — Dual-run and verify

Run both paths and compare:

- Return values / side effects;
- error paths (missing interface, version mismatch, signature mismatch, unload busy);
- lifetime (borrowed/owned/copied; double release);
- performance (bind once, call overhead, load time);
- ABI (`.abix` diff/verify if available);
- concurrency (parallel calls, registration, unload).

Do not migrate consumers until the new path has a passing failure-mode matrix.

## Phase 4 — Migrate consumers

1. Migrate one consumer at a time.
2. Keep the old path behind a switch until the consumer is proven.
3. Update versioning policy: append slots; new interface version for breaks.
4. Remove the old path only when no consumer needs it.
5. Update docs and examples.

Exit criteria: all consumers use the new path by default; the old path is removed or explicitly deprecated; rollback is documented.

## Phase 5 — Govern

- Add the ABI baseline/verification to CI.
- Freeze the contract version and archive the artifact.
- Add a deprecation/removal policy.
- Add failure-mode tests to the regular suite.
- Record the decision and revisit triggers.

## Refactor recipes

| Existing pattern                            | Target                                       | Reference                                                                                                       |
| ------------------------------------------- | -------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| Abstract base + virtuals                    | Interface adapters + proxy                   | [`../abix-interface/references/refactor-patterns.md`](../abix-interface/references/refactor-patterns.md) §1, §3 |
| Heterogeneous `vector<unique_ptr<Base>>`    | `{void*, TypeId}` + shared slot table        | Same §2                                                                                                         |
| `dlsym`/`GetProcAddress` plugin factory     | `abix_module_query_v1` + `ModuleCatalog`     | Same §4                                                                                                         |
| Version branching inside methods            | Exact interface versions + append-only slots | Same §5                                                                                                         |
| Raw `new`/`delete` across a DLL             | Owner ABI                                    | Same §6                                                                                                         |
| `std::string`/`std::vector` in a plugin API | ABIX-STD views + ownership                   | Same §7                                                                                                         |
| No ABI baseline                             | AMC `.abix` + `compatibility`/`verify`       | [`../abix-abi-governance/SKILL.md`](../abix-abi-governance/SKILL.md)                                            |
| Custom `dlopen` + refcount unload           | `dll::Object` + RCU / lease                  | `docs/abix/api.md`, `docs/architecture/runtime.md`                                                              |

## Risk register

| Risk                    | Signal                                 | Mitigation                                               |
| ----------------------- | -------------------------------------- | -------------------------------------------------------- |
| Contract identity drift | `signature_mismatch` under load        | Generate signatures with AMC; copy exact arrays          |
| Slot misuse             | Wrong method dispatched                | Append-only slots; version bump; tests                   |
| Lifetime bug            | Crash on unload / double free          | Lease + Owner ABI; unload stress test                    |
| STL across toolchain    | Undefined behavior, allocator mismatch | ABIX-STD / explicit marshalling                          |
| Capacity overflow       | `capacity_exceeded`                    | Size from inventory; test at limit                       |
| Concurrency bug         | Data race on catalog                   | Populate then read; serialize `add()`                    |
| Performance regression  | Higher call latency                    | Measure before/after; resolve once                       |
| Build-time cost         | AMC/LLVM slows CI                      | Generate once / cache artifacts; runtime-only day-to-day |
| Platform divergence     | Linux passes, Windows fails            | Platform matrix; verify current support                  |
| Partial migration       | Two contracts diverge                  | One seam at a time; deprecation policy                   |

## Anti-patterns

- Rewriting the class hierarchy before adding adapters.
- Introducing ABIX into code with no binary boundary.
- Migrating all plugins in one commit.
- Changing the contract and the implementation in the same step.
- Treating `resolve()` as a per-call operation.
- Using raw provider objects after module unload.
- Passing STL containers across a toolchain boundary.
- Skipping the failure-mode matrix because the happy path works.
- Quoting performance without a baseline.

## Definition of done

- [ ] The seam is documented (provider, consumer, versions, ownership).
- [ ] The old path is removed or explicitly deprecated.
- [ ] All existing tests pass; new failure-mode tests pass.
- [ ] ABI baseline/diff is clean or the change is intentional and documented.
- [ ] Performance is measured against the baseline.
- [ ] Unload/lease stress passes.
- [ ] Rollback steps are written down.
- [ ] CI verifies the contract on every supported platform.
- [ ] The decision and revisit triggers are recorded.

## Plan template

```markdown
# Refactor Plan — <seam>

## Goal

## Baseline

## Seam and component

## Contract / artifact

## Phases

| Phase | Change | Exit criteria | Rollback |
| ----- | ------ | ------------- | -------- |

## Failure-mode matrix

## Performance plan

## Risks

## Owners and timeline
```

## References

- [`references/migration-plan.md`](references/migration-plan.md) — a fuller plan template.
- [`../abix-interface/SKILL.md`](../abix-interface/SKILL.md) — Interface adoption details.
- [`../abix-abi-governance/SKILL.md`](../abix-abi-governance/SKILL.md) — baseline, diff, verify, CI.
- `CONTRIBUTING.md` — repository change workflow.
- `.agents/ARCHITECTURE.md` — invariants that the refactor must preserve.
