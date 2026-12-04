# ABIX Learning Path

A source-grounded path for an external AI or a new user. It is ordered by dependency, not by file size. Stop when the task no longer needs the next step.

## 1. Orientation (10 minutes)

Read `README.md` sections:

- Why ABIX?
- A Small Example
- Native, Not a VM
- The ABIX Model
- ABIX Interface
- Project Structure
- What ABIX Is Not

Checkpoint — you should be able to say, in one sentence each:

- What problem ABIX makes explicit.
- Why ABIX is not a VM or RPC framework.
- The difference between ABIX (runtime/model) and AMC (build-time toolchain).

## 2. Normative model (20 minutes)

Read `.agents/ABI-SPEC.md`:

- §3 ABI Model
- §4 Type Identity (`TypeID`)
- §5 Layout Identity (`LayoutHash`)
- §6–§9 functions, symbols, modules, ABIX-STD
- §12 compatibility rules

Read `.agents/ARCHITECTURE.md` §4 invariants.

Checkpoint:

- Why can two types with the same layout have different `TypeID`s?
- Why can the same `TypeID` with different `LayoutHash` be a conflict?
- Why are names diagnostic only?

## 3. Artifact and compatibility (15 minutes)

Read `docs/architecture/compatibility.md` and the relevant parts of `docs/abix/abix.md`:

- four identities: `TypeID`, `LayoutHash`, `BuildID`, `MetadataID`;
- compatibility kinds: `identical`, `layout_compatible`, `map_compatible`, `incompatible`;
- what `amc verify` treats as drift;
- three consumption modes: runtime, static, hybrid.

Checkpoint:

- Which identity answers "is this the same type?" and which answers "can I safely use this binary?"
- Why does `amc verify` count an added type as drift?

## 4. Interface layer (25 minutes)

Read `docs/abix/interface.md`:

- Why an interface ABI, not a vtable ABI
- Compared with C++ virtual functions
- Quick start
- Binding-time resolution, native call
- Dynamic discovery across a module boundary
- Owner ABI
- API reference: `Contract.h`, `Catalog.h`, `Ref.h`, `Proxy.h`, `Module.h`, `Lease.h`, `ModuleCatalog.h`, `Owner.h`, `Discovery.h`
- Limitations

Then read `docs/abix/without_amc.md`.

Checkpoint:

- What are the two identities in an interface call?
- What does `resolve()` do once, and what happens on every later call?
- Which headers are enough for in-process use, and which layer needs the runtime?
- What does the owner ABI add beyond the interface ABI?

## 5. Runtime and metadata (15 minutes)

Read `docs/architecture/runtime.md` and `docs/abix/metadata_modes.md`:

- registry responsibilities and load-time validation;
- DLL export table and typed function handles;
- Debug / RelWithDebInfo / Release metadata modes;
- Metadata Region and symbol server.

Checkpoint:

- What is the native fast path after binding?
- Why can RelWithDebInfo and Release binaries be bit-identical?

## 6. Cross-language layer (15 minutes)

Read `docs/abix/std.md`:

- borrow / owned / copy;
- contracts by capability, not by container;
- `SequenceView`, `StringView`, `Optional`, `Result`, `Callback`;
- language adapter rules and layout conformance.

ABIX-STD is a **native in-process ABI** layer. It has no JSON or HTTP dependency. If data already crosses via JSON/HTTP, that is a serialization/transport boundary; keep it, and use ABIX-STD only for the native call path if one exists.

Checkpoint:

- Why is `std::vector<T>` not a contract by itself?
- When is `Opaque<T>` the right answer?
- What changes if the two sides already exchange JSON over HTTP?

## 7. Decision exercise (15 minutes)

Take one real or hypothetical project and answer:

1. What native binary boundaries exist?
2. Which of these needs are present: describe, identify, verify, bind, discover, own, unload, project, inspect?
3. Which ABIX component is the smallest fit?
4. What can be adopted without AMC?
5. What is the proof of concept and its exit criteria?

Then open [`../../abix-component-selection/SKILL.md`](../../abix-component-selection/SKILL.md) and fill in its report template.

## Suggested reading by role

| Role                          | Read first                                     | Then                                   |
| ----------------------------- | ---------------------------------------------- | -------------------------------------- |
| Architect / tech lead         | README, ABI-SPEC §3–§5, compatibility          | selection skill, Interface, governance |
| C++ runtime engineer          | Interface quick start + API, without_amc       | runtime, RCU, DLL binding              |
| Build/CI engineer             | getting-started, `.abix` format, compatibility | governance skill, metadata modes       |
| Cross-language / FFI engineer | ABIX-STD, AMC language providers               | Interface, `.abix` projection          |
| AI tooling engineer           | `docs/ai/ai.md`, MCP docs in AMC               | Interface + metadata runtime           |

## Anti-misreading list

- `ABIX` is not the same repository as `AMC`.
- `Interface` is not a vtable and does not require C++ inheritance.
- `InterfaceId` is not `TypeID`.
- `LayoutHash` is not `TypeID`.
- `amc verify` is not the same as `amc compatibility`.
- `docs/ai/ai.md` is a positioning document, not an API contract.
- `docs/development/competitors.md` is analysis, not a benchmark.
- Benchmark numbers are platform-specific; see `docs/benchmark/benchmark.md` §4.
