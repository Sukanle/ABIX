# Evaluation Template

Copy this into the user's working notes and fill it in. Delete sections that do not change the decision. Keep evidence next to every claim.

---

# ABIX Fit Report — <project / component>

## 1. Context

| Item                           | Answer | Evidence |
| ------------------------------ | ------ | -------- |
| Languages / standards          |        |          |
| Compilers / standard libraries |        |          |
| Build system                   |        |          |
| Targets / architectures        |        |          |
| Binary boundaries              |        |          |
| Public surface size            |        |          |
| Current ABI/versioning process |        |          |
| Release cadence                |        |          |
| Team/tooling constraints       |        |          |

## 2. Problem statement

One paragraph. Name the binary boundary and the failure mode, not the desired product.

Example: "A C++ host loads third-party renderer plugins built by different toolchains. Adding a virtual method to the plugin base class has broken binary compatibility twice in 12 months. The host and plugins must remain native and must unload safely."

## 3. Capability map

| Need                        | Present? | Evidence | ABIX component           | Alternatives |
| --------------------------- | -------- | -------- | ------------------------ | ------------ |
| Describe ABI                |          |          | ABI model + AMC          |              |
| Identify type/layout        |          |          | `TypeID` / `LayoutHash`  |              |
| Verify compatibility        |          |          | AMC diff/verify          |              |
| Bind functions              |          |          | DLL binding              |              |
| Discover implementations    |          |          | Interface discovery      |              |
| Own/release objects         |          |          | Owner ABI                |              |
| Unload safely               |          |          | RCU + lease              |              |
| Project to another language |          |          | AMC providers + ABIX-STD |              |
| Pass data across languages  |          |          | ABIX-STD                 |              |
| Inspect binaries            |          |          | Binary capability        |              |

## 4. Candidates

For each candidate, state scope, adoption mode, dependencies, and what it does **not** solve.

### Candidate A — <name>

- Scope:
- Adoption mode:
- Build/runtime dependencies:
- Solves:
- Does not solve:
- Rough integration effort:

### Candidate B — <name>

- ...

### Candidate C — Do nothing / keep current design

- Scope:
- Cost of inaction:
- Risk:

## 5. Hard constraints

| Constraint                    | Applies? | Consequence |
| ----------------------------- | -------- | ----------- |
| No runtime dependency         |          |             |
| No LLVM/Clang at build time   |          |             |
| Must cross foreign toolchains |          |             |
| Must support Windows/MSVC     |          |             |
| No exceptions/RTTI            |          |             |
| Malicious provider threat     |          |             |
| No dynamic unload             |          |             |
| Long-term ABI stability       |          |             |

## 6. Scoring

| Criterion                | Weight | Candidate A | Candidate B | Candidate C |
| ------------------------ | -----: | ----------: | ----------: | ----------: |
| Problem fit              |    25% |             |             |             |
| Boundary/toolchain match |    20% |             |             |             |
| Integration cost         |    15% |             |             |             |
| Runtime cost             |    10% |             |             |             |
| ABI/versioning safety    |    10% |             |             |             |
| Language coverage        |    10% |             |             |             |
| Operational maturity     |     5% |             |             |             |
| Exit cost / lock-in      |     5% |             |             |             |
| **Weighted total**       |   100% |             |             |             |

Explain any override: a hard constraint can reject a high score.

## 7. Recommendation

- Recommended component set:
- Adoption mode:
- Why this is the smallest fit:
- Why not the alternatives:
- Explicitly out of scope:

## 8. Proof of concept

| Item                | Plan |
| ------------------- | ---- |
| Boundary            |      |
| Contract / artifact |      |
| Provider change     |      |
| Consumer change     |      |
| Success criteria    |      |
| Failure criteria    |      |
| Rollback            |      |
| Time box            |      |

## 9. Risks

| Risk | Likelihood | Impact | Mitigation | Owner |
| ---- | ---------- | ------ | ---------- | ----- |
|      |            |        |            |       |

## 10. Unknowns

- Facts not found in the repository:
- Assumptions that need confirmation:
- Questions for the user:

## 11. Decision log

| Date | Decision | Reason | Revisit trigger |
| ---- | -------- | ------ | --------------- |
|      |          |        |                 |
