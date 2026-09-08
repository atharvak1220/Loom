# AGENTS.md

> **Revision note:** this pass fixes four things flagged in review: the
> repository layout conflicted with `loom-build-plan.md`'s Day 0 sketch
> and gave `loomctl` no explicit home (Section 6); nothing told an agent
> *where* "the current phase" actually comes from (Section 5); the
> anti-premature-abstraction rule in Sections 4/7 had no documented
> exception for the Device Adapter boundary, which `docs/architecture.md`
> requires to anticipate a second vendor backend years early on purpose
> (Section 14); and dependency license checks were one-time instead of
> recurring, which understates the exact risk `loom-final-product-plan.md`
> names for HAMi-core specifically (Section 12). Nothing else changed.

## 1. Project Overview

Loom is a C++20 GPU scheduler simulator and daemon (`loomd`) for
fair-share GPU scheduling and resource isolation.

Loom is being developed incrementally as a learning-driven systems
programming project.

The project follows a strict:

    Learn → Plan → Implement → Test → Review → Document

workflow.

The repository is currently in the early development stage. Most
architecture described in `docs/architecture.md` is planned rather
than implemented.

Do not implement future architecture merely because it is described
in the architecture document.

---

## 2. Primary Development Rule

### Implement only what the current task requires.

Before modifying code:

1. Inspect the existing repository.
2. Read the relevant architecture/documentation.
3. Identify the current phase and task (see Section 5 for exactly
   where "current phase" comes from — do not infer it from scattered
   context).
4. Understand existing code and conventions.
5. Make the smallest correct change.
6. Add/update tests.
7. Build and run tests.
8. Run relevant sanitizers/lint.
9. Report exactly what changed.

Do NOT silently expand the scope.

If the requested task conflicts with the architecture, stop and explain
the conflict before implementing it.

---

## 3. AI-Assisted Development Rules

Loom is also a learning project.

The developer must understand the important code being added.

### AI SHOULD:

- Generate repetitive boilerplate.
- Suggest implementation approaches.
- Create test scaffolding.
- Help write CMake configuration.
- Help debug compiler/test failures.
- Suggest refactorings.
- Explain unfamiliar APIs.
- Identify bugs and edge cases.
- Generate documentation drafts.

### AI MUST NOT:

- Implement unrelated future phases.
- Replace working code with abstractions without justification.
- Introduce unnecessary frameworks or dependencies.
- Make major architectural decisions silently.
- Hide important implementation details.
- Delete or weaken tests just to make CI pass.
- Disable warnings, sanitizers, or static analysis to hide problems.
- Modify unrelated files without a reason.
- Change public behavior without tests/documentation.

### Change explanation rule

For non-trivial changes, first explain:

1. What is being changed.
2. Why it is needed.
3. Which files will change.
4. Important design decisions.
5. How it will be tested.

Then implement.

Small mechanical changes may proceed directly when their intent is obvious and
they do not affect architecture, public behavior, ownership, dependencies,
security, or other important design decisions. Examples include straightforward
formatting, typo fixes, include cleanup, or applying an already-established
pattern to an equivalent location.

When in doubt, treat the change as non-trivial and explain it first.

---

## 4. Phase Discipline

Loom is developed in phases.

The current task must remain inside the current phase unless the
developer explicitly requests otherwise.

Do not implement components from later phases.

Examples:

- Phase 0 → simulator and scheduling-policy experimentation.
- Phase 1 → daemon/runtime/device monitoring foundation.
- Phase 2 → resource manager, ledger, admission control, enforcement.
- Phase 3 → scheduler internals and fair-share scheduling.
- Later phases → optimization, telemetry, containers, multi-GPU,
  distributed runtime, optional Kubernetes bridge.

If a requested change appears to belong to a later phase:

    STOP → explain → ask for confirmation.

Do not "prepare for the future" by adding unnecessary abstractions.

**One standing, pre-approved exception:** the Device Adapter boundary
(`docs/architecture.md` Section 4.3) is deliberately written in Phase 1
to anticipate a second vendor backend (`RocmDeviceAdapter`) that will
not be implemented for years. This is a documented architectural
decision, not scope creep — see `loom-final-product-plan.md`'s second
adjustment for why. Do not flag this specific abstraction under the
anti-premature-abstraction rule in Sections 4 or 7, and do not water it
down to a single-vendor interface "to keep things simple." Any *other*
early abstraction still needs its own justification and, if
architecturally significant, its own ADR per Section 16 — this
exception covers the Device Adapter boundary specifically, not a
general license to future-proof.

---

## 5. Source of Truth

Use the project documentation in this order:

1. Current source code
2. Current tests
3. `docs/architecture.md`
4. Relevant ADRs in `docs/adr/`
5. Current product/build roadmap

**Determining the current phase:** read the "Current implementation
status" line at the top of `docs/architecture.md` first — that single
line (e.g. `Phase 1 shipped, v0.2 tagged`) is the authoritative answer.
Do not infer the current phase from which components look implemented,
from git history, or from which Status tags happen to say `Shipped` —
that line is updated at every phase closeout specifically so this
question never requires guessing.

Important:

`docs/architecture.md` describes both implemented and planned
components.

Always check the component's Status before assuming it exists.

The architecture document is a living document and must describe the
actual implementation rather than aspirational architecture.

---

## 6. Repository Structure

Current repository structure:

    include/       Public headers
    src/           Library implementation + loomd daemon entry point
    cli/           loomctl (CLI client) — its own binary target
    sim/           Offline simulator (loom-sim)
    tests/         GoogleTest tests, mirroring include/, src/, cli/, sim/
    bench/         Google Benchmark benchmarks, mirroring src/
    docs/          Architecture, ADRs, devlog, etc.
    .github/       CI workflows

Important project files:

    CMakeLists.txt
    README.md
    docs/architecture.md
    docs/adr/
    .clang-format
    .clang-tidy

**This structure is authoritative for the repository.** If
`loom-build-plan.md`'s Day 0 sketch (which uses a single `core/`
directory instead of the `include/`/`src/`/`cli/` split above) has not
yet been reconciled with this file, treat this file as correct and
update the build plan's sketch to match — do not let the two documents
silently describe two different layouts.

New source files MUST be added to the appropriate CMake target.

---

## 7. C++ Standards

Use C++20.

Prefer:

- RAII
- value semantics where appropriate
- move semantics for ownership types
- `std::unique_ptr` for unique dynamic ownership
- standard containers
- `std::span` where appropriate
- `std::string` / `std::string_view` where appropriate
- `std::filesystem` where appropriate
- `constexpr` where useful
- `noexcept` when justified
- strong types over primitive obsession where useful

Avoid:

- raw owning pointers
- manual memory management when standard RAII is sufficient
- unnecessary macros
- global mutable state
- premature templates
- unnecessary inheritance
- unnecessary abstractions
- "framework-like" code for simple problems

(See Section 4 for the Device Adapter's standing exception to the
premature-abstraction guidance above.)

Ownership must be explicit.

If a type owns a resource:

- copy should normally be deleted
- move should normally be supported
- destruction must release the resource safely

Follow the `FdHandle` pattern for move-only resource ownership.

---

## 8. Error Handling

Do not silently ignore errors.

For system calls such as:

- `open`
- `close`
- `read`
- `write`
- `socket`
- `bind`
- `listen`
- `accept`
- `epoll_*`

check return values.

Use the project's established error-handling convention.

When introducing a new error-handling pattern, explain the decision
and document it if it is architecturally significant.

---

## 9. Testing

Testing framework:

    GoogleTest

Every non-trivial feature should have tests.

Tests should cover:

1. Normal behavior.
2. Boundary conditions.
3. Error/failure behavior.
4. Ownership/lifetime behavior where relevant.
5. Move/copy behavior where relevant.
6. Resource cleanup.
7. Regression cases for discovered bugs.

Do not write only happy-path tests.

Tests must test observable behavior, not implementation details
unless the implementation itself is the contract.

### AI-generated tests

AI may generate test boilerplate, but tests must be reviewed for:

- What behavior is being tested?
- Why should this behavior be guaranteed?
- What failure would this test catch?
- Are important edge cases missing?

Never remove a failing test simply to make the test suite pass.

---

## 10. Build & Test Commands

Configure:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug

Build:

    cmake --build build

Run tests:

    ctest --test-dir build

Run a specific test:

    ./build/loom-tests --gtest_filter="FdHandleTest.*"

ASan:

    cmake -S . -B build-asan \
      -DCMAKE_BUILD_TYPE=Debug \
      -DSANITIZE_ADDRESS=ON

    cmake --build build-asan
    ctest --test-dir build-asan

TSan:

    cmake -S . -B build-tsan \
      -DCMAKE_BUILD_TYPE=Debug \
      -DSANITIZE_THREAD=ON

    cmake --build build-tsan
    ctest --test-dir build-tsan

ASan and TSan are mutually exclusive.

Do not disable sanitizers to make a failing build pass.

---

## 11. Static Analysis & Formatting

Formatting:

    clang-format --dry-run -Werror \
      src/*.cpp include/*.hpp cli/*.cpp tests/*.cpp sim/*.cpp

Apply formatting only when appropriate:

    clang-format -i <files>

Static analysis:

    clang-tidy <source-files> -- -Iinclude

Do not suppress a warning without understanding why it occurs.

If a warning is intentionally suppressed, document the reason.

Do not modify `.clang-tidy` simply to hide a warning.

---

## 12. CMake Rules

Use CMake consistently.

Dependencies are managed through `FetchContent`.

Current major dependencies:

- GoogleTest
- Google Benchmark

When adding a new source file:

1. Add it to the correct target.
2. Ensure include paths are correct.
3. Build from a clean configuration if necessary.
4. Run tests.

Do not introduce another build system.

Do not add a dependency when the C++ standard library or existing
project infrastructure is sufficient.

**License re-checks are recurring, not one-time.** Any dependency whose
license was verified at integration time (e.g. HAMi-core, per its
Phase 2 spike ADR) must have its license re-confirmed whenever its
pinned version is bumped — not assumed to still be Apache 2.0/MPL 2.0
compatible just because it was at integration time. This applies
specifically to security-sensitive, driver/CUDA-interception
dependencies, where upstream license or maintainership changes are a
real, named risk (`loom-final-product-plan.md`, Section 10). A version
bump PR for such a dependency must note the license check in its
description before being merged.

---

## 13. RAII & Resource Ownership

Resource-owning types must clearly define ownership.

For move-only ownership types:

- Copy constructor: deleted
- Copy assignment: deleted
- Move constructor: enabled
- Move assignment: enabled
- Destructor: releases ownership

Moved-from objects must remain valid to destroy and must be placed
into a clearly defined empty state.

Example:

    FdHandle
        valid fd  -> owns descriptor
        -1        -> owns nothing

Do not duplicate ownership of operating-system resources.

---

## 14. Architecture Rules

Loom's architectural principles include:

- Single daemon architecture during the early phases.
- Unix Domain Socket + `epoll` for IPC.
- Device access through the Device Adapter boundary.
- RAII for resource ownership.
- WAL-backed resource state in the Resource Manager.
- Scheduler policies separated from scheduling infrastructure.
- Depend on established solutions for security-sensitive infrastructure
  rather than unnecessarily reinventing them.
- Measure performance and isolation rather than making unsupported claims.

Do not bypass architectural boundaries for convenience.

For example:

    Scheduler → DeviceAdapter

is preferred over:

    Scheduler → direct NVML calls

The Device Adapter's pre-approved future-proofing for a second vendor
backend (Section 4) is the one deliberate exception to "no premature
abstraction" in this project — it exists because
`docs/architecture.md` Section 4.3 requires it, not because it is a
general precedent for other components.

---

## 15. Scope / Non-Goals

Do not introduce features that conflict with Loom's current positioning.

Loom is NOT currently:

- a GPU cloud provisioner
- a multi-cloud arbitrator
- a Kubernetes-first scheduler
- a hyperscale inference-serving system
- a replacement for Slurm
- a replacement for dstack/SkyPilot
- dependent on MIG-only hardware

Avoid scope creep toward these areas unless the roadmap explicitly
calls for it.

---

## 16. ADRs

Use an Architecture Decision Record for non-obvious architectural
decisions.

ADR location:

    docs/adr/

An ADR should explain:

- Context
- Problem
- Decision
- Alternatives considered
- Consequences
- Rejected alternatives where useful

Do not create an ADR for trivial implementation details.

Do create one when a decision affects:

- architecture
- ownership model
- dependency choice
- IPC protocol
- persistence format
- concurrency model
- security boundary
- external integration
- major performance trade-off

The ADR should capture WHY, not simply describe the code.

---

## 17. Documentation

Keep documentation synchronized with reality.

When implementation changes architecture:

1. Update the relevant ADR.
2. Update `docs/architecture.md`.
3. Update tests/documentation as necessary.

Never leave `docs/architecture.md` claiming that an unimplemented
component is shipped.

The architecture document should distinguish:

    Planned
    In Progress
    Shipped

---

## 18. Benchmarks

Performance claims must be backed by measurements.

Use Google Benchmark for microbenchmarks.

Record meaningful benchmark results in:

    bench/results/

Benchmark documentation should include:

- Hardware
- OS/toolchain
- Build type
- Compiler
- Configuration
- Workload
- Number of iterations/runs
- Relevant statistics
- Interpretation

Do not optimize based solely on intuition.

Measure first.

---

## 19. Security

Treat `loomd` as a security-sensitive system.

Do not:

- run privileged operations unnecessarily
- expose network interfaces without architectural justification
- bypass existing permission boundaries
- weaken isolation for convenience
- assume `LD_PRELOAD` provides hardware-level security

Security-sensitive changes require additional review and testing.

The threat model lives in:

    docs/threat-model.md

when the relevant phase introduces the corresponding trust boundary.

---

## 20. Git & Commits

Use short-lived branches.

Prefer conventional commit prefixes:

    feat:
    fix:
    test:
    refactor:
    bench:
    docs:
    build:
    chore:

Commits should be small and logically focused.

Do not mix unrelated refactoring with feature implementation.

Do not commit generated build directories.

### Git and destructive-command safety

AI MUST NOT perform destructive or irreversible repository operations without
explicit developer approval for that specific operation. This includes:

- `rm` or recursive deletion of project files/directories
- `git reset --hard`
- `git clean` with deletion enabled
- force pushes
- deleting branches
- deleting tags
- rewriting published history
- bulk replacement/deletion of source files

If such an operation appears necessary, stop and explain what would be deleted
or changed and why. Prefer reversible alternatives.

AI MUST NOT create commits, tags, or push to remotes unless the developer
explicitly requests that action. Preparing a clean working tree and reporting
recommended commit/tag commands is allowed.

Never assume that a successful build or test run authorizes a Git operation.

---

## 21. Definition of Done

A task is not complete merely because the code compiles.

Before declaring a non-trivial task complete:

- [ ] Implementation complete
- [ ] Tests added/updated
- [ ] Tests pass
- [ ] Relevant sanitizer passes
- [ ] clang-format passes
- [ ] clang-tidy checked
- [ ] CMake/build integration works
- [ ] Documentation updated if necessary
- [ ] ADR added if the decision is architectural
- [ ] No unrelated files changed
- [ ] No future-phase work accidentally introduced

For phase completion, additionally:

- [ ] Phase requirements satisfied
- [ ] Required benchmarks completed
- [ ] Required chaos/fuzz/concurrency tests completed
- [ ] Architecture document updated, including the "Current
      implementation status" line at the top (Section 5)
- [ ] ADRs completed
- [ ] Devlog updated
- [ ] Git milestone/tag created

---

## 22. Before Finishing a Task

Always report:

### Changed

List files changed and what changed.

### Why

Explain the important design decisions.

### Tests

List tests added/run and their result.

### Validation

Report:

- build
- GoogleTest
- ASan
- TSan, when relevant
- clang-format
- clang-tidy

### Remaining Issues

Clearly state anything not completed.

### Scope Check

Explicitly state whether any future-phase functionality was added.

---

## 23. Important Rule

When uncertain:

    DO NOT GUESS.

Prefer:

    inspect → reason → explain → implement → test

over:

    assume → implement everything → hope it works.
