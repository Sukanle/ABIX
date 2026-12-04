# Migration Plan Template

A fill-in plan for one seam. Keep it short; attach test logs and ABI reports separately.

---

# Refactor Plan — <seam / plugin / SDK>

## 1. Goal

One sentence: what boundary moves to which ABIX component, and what failure mode it removes.

## 2. Baseline

| Item                       | Current state | Evidence |
| -------------------------- | ------------- | -------- |
| Compilers / standards      |               |          |
| Targets                    |               |          |
| Build system               |               |          |
| Test command               |               |          |
| ABI artifact / symbol list |               |          |
| Plugin inventory           |               |          |
| Call/load performance      |               |          |
| Known failure modes        |               |          |
| Ownership map              |               |          |

## 3. Seam

| Item                | Answer |
| ------------------- | ------ |
| Provider module(s)  |        |
| Consumer module(s)  |        |
| Contract style      |        |
| Versioning today    |        |
| Ownership today     |        |
| Unload today        |        |
| Why this seam first |        |

## 4. Component decision

| Item                     | Answer |
| ------------------------ | ------ |
| Chosen component         |        |
| Adoption mode            |        |
| Dependencies             |        |
| Out of scope             |        |
| Why not the alternatives |        |

## 5. Contract

| Item                          | Answer |
| ----------------------------- | ------ |
| Interface/table name          |        |
| Version                       |        |
| Methods/slots                 |        |
| Parameter TypeIDs             |        |
| Ownership mode                |        |
| Error mapping                 |        |
| Signature source (AMC/manual) |        |

## 6. Phases

| Phase                 | Change | Exit criteria                     | Rollback                |
| --------------------- | ------ | --------------------------------- | ----------------------- |
| 0 Baseline            |        |                                   | No change               |
| 1 Seam                |        |                                   | Keep old path           |
| 2 Contract introduced |        | Existing tests pass; one new test | Remove new registration |
| 3 Dual-run            |        | Failure matrix + performance      | Switch back             |
| 4 Migrate consumers   |        | All consumers default             | Per-consumer switch     |
| 5 Govern              |        | CI + docs                         | Revert policy           |

## 7. Failure-mode matrix

| Case                     | Expected | Test |
| ------------------------ | -------- | ---- |
| Happy path               |          |      |
| Missing provider         |          |      |
| Missing interface        |          |      |
| Version mismatch         |          |      |
| Signature mismatch       |          |      |
| Duplicate implementation |          |      |
| Capacity overflow        |          |      |
| Unload while busy        |          |      |
| Reload                   |          |      |
| Double release           |          |      |
| Concurrent reads         |          |      |
| Foreign-boundary data    |          |      |

## 8. Performance plan

| Metric       | Baseline | Target | Method |
| ------------ | -------- | ------ | ------ |
| Bind/resolve |          |        |        |
| Call latency |          |        |        |
| Load time    |          |        |        |
| Memory       |          |        |        |

Do not compare across platforms/compilers without recording them.

## 9. ABI plan

| Item               | Answer |
| ------------------ | ------ |
| Baseline artifact  |        |
| Diff command       |        |
| Verify command     |        |
| Compat policy      |        |
| Artifact retention |        |

## 10. Risks

| Risk | Likelihood | Impact | Mitigation | Owner |
| ---- | ---------- | ------ | ---------- | ----- |
|      |            |        |            |       |

## 11. Rollback

Exact steps to return to the baseline, including build flags, registration removal, and consumer switches.

## 12. Decision log

| Date | Decision | Reason | Revisit trigger |
| ---- | -------- | ------ | --------------- |
|      |          |        |                 |
