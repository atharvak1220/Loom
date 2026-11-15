# Loom

**Fair-share GPU scheduling and hard-isolation for GPUs your team already owns.**

Loom is a lightweight, standalone GPU contention-resolution system for teams that already have a fixed pool of GPUs and need to share them safely and fairly.

Instead of introducing Kubernetes, Slurm, or a larger infrastructure control plane just to manage a few shared GPUs, Loom is designed around a simpler model:

```text
Your GPUs
    ↓
   Loom
    ↓
Fair scheduling + resource accounting + isolation
    ↓
Your workloads
```

## The Problem

When a small AI team, research lab, or startup shares a handful of GPUs, contention appears quickly.

Typical solutions are:

- coordinating GPU usage manually through Slack and `nvidia-smi`
- deploying Kubernetes just to manage GPU access
- deploying Slurm for a workload model built around HPC batch scheduling
- accepting that resource usage is difficult to track and enforce

Loom focuses on the problem that comes **after the hardware already exists**:

> **Who gets access to the GPUs, how much should they get, and how is that decision enforced?**

Loom is designed for continuous contention resolution across a fixed GPU pool rather than GPU provisioning or cloud capacity discovery.

## What Loom Is

Loom is designed to provide:

- **Fair-share scheduling** for competing workloads
- **Resource accounting** through a persistent allocation ledger
- **Admission control and quotas**
- **Hard-isolation mechanisms** for memory and compute limits
- **Vendor abstraction** through a hardware adapter boundary
- **Standalone operation** without requiring Kubernetes or Slurm
- **Simulation and benchmarking** for scheduler development and regression testing

The initial system is centered around a single `loomd` daemon managing GPUs on one host.

## What Loom Is Not

Loom is intentionally not trying to become another general-purpose infrastructure platform.

It is not:

- a cloud GPU provisioner
- a multi-cloud arbitrator
- a Kubernetes-native scheduler
- a DRA implementation
- a replacement for Slurm in large HPC environments
- a hyperscale LLM inference platform
- a provisioning platform like dstack or SkyPilot

Loom's focus is narrower:

> **Fair and enforced sharing of a fixed pool of GPUs that a team already owns.**

## Architecture

The planned architecture is centered around a small number of well-defined components:

```text
                    ┌───────────────┐
                    │    loomctl    │
                    │    CLI client │
                    └───────┬───────┘
                            │
                    Unix Domain Socket
                            │
                            ▼
                    ┌───────────────┐
                    │     loomd     │
                    │  single daemon │
                    └───────┬───────┘
                            │
              ┌─────────────┼─────────────┐
              ▼             ▼             ▼
       ┌────────────┐ ┌───────────┐ ┌─────────────┐
       │ Resource   │ │ Scheduler │ │ Enforcement │
       │ Manager    │ │           │ │ Layer       │
       └─────┬──────┘ └─────┬─────┘ └──────┬──────┘
             │              │              │
             ▼              ▼              ▼
        WAL Ledger      Fair-share      cgroups v2
        Quotas          Scheduling     + HAMi-core
        Admission       Preemption
                        Gang Scheduling
                            │
                            ▼
                    ┌───────────────┐
                    │ DeviceAdapter │
                    └───────┬───────┘
                            │
                     NVML initially
                            │
                            ▼
                         GPUs
```

The important architectural boundaries are deliberate:

- `loomd` is a **single daemon**, not a microservice control plane.
- `loomctl` communicates through **Unix domain sockets**.
- Vendor-specific GPU APIs sit behind a **DeviceAdapter** abstraction.
- The Resource Manager owns the persistent allocation ledger, quotas, and admission control.
- The Scheduler owns fair-share scheduling, gang scheduling, and preemption.
- The Enforcement Layer is intended to use cgroups v2 together with HAMi-core rather than implementing CUDA interception from scratch.
- The simulator remains the low-cost environment for policy prototyping and scheduler regression testing.
- Performance and isolation claims require recorded benchmark evidence.

## Project Structure

```text
loom/
├── include/            # Public headers
├── src/                # Library implementation and loomd entry point
├── cli/                # loomctl client
├── sim/                # Offline simulator
├── tests/              # Tests mirroring include/, src/, cli/, and sim/
├── bench/              # Benchmarks and recorded results
├── docs/               # Architecture, ADRs, roadmap, devlog
├── .github/            # CI workflows
├── CMakeLists.txt
├── AGENTS.md
├── README.md
└── LICENSE
```

The exact repository layout may evolve as implementation proceeds.

## Development Philosophy

Loom is being developed using tight **Learn → Build → Test → Measure** loops.

Rather than completing a large curriculum before writing product code, each learning phase is intended to provide just enough knowledge to unblock the next concrete engineering task.

The project also follows:

- short-lived, trunk-based feature branches
- conventional commit prefixes such as `feat:`, `fix:`, `bench:`, and `docs:`
- Architecture Decision Records for substantial or non-obvious decisions
- sanitizer-based validation
- concurrency and chaos testing
- recorded benchmarks
- phase-gate reviews

A phase is not considered complete simply because its code works on the happy path. The project requires tests, benchmarks, documentation, and verification before a milestone is closed.

## Roadmap

### Phase 0 — Simulator

Build a discrete-event simulator for scheduler development and regression testing.

Planned components include:

- trace loader
- simulated clock
- GPU model
- discrete-event simulation with configurable GPU capacity
- FCFS policy
- SJF policy
- weighted-fair policy
- comparison and benchmark reports

### Phase 1 — Real Host Foundation

Introduce the first real-host daemon infrastructure:

- `loomd`
- Unix domain socket IPC
- `epoll`
- NVML-backed Device Adapter
- `loomctl status`

### Phase 2 — Resource Manager

Build persistent resource management:

- allocation ledger
- WAL
- crash recovery
- admission control
- quotas
- validated HAMi-core integration

### Phase 3 — Concurrent Scheduler

Build the real scheduler:

- concurrent job queue
- thread pool
- fair-share scheduling
- gang scheduling
- preemption
- comparison against simulator baselines

### Phase 4 — Optimization

Add:

- fragmentation awareness
- safe co-location
- occupancy-informed decisions
- A/B benchmarking

### Phase 5 — Telemetry

Add:

- scheduler/device events
- metrics
- Prometheus export
- dashboards
- real-world dogfooding

### Phase 6 — Containers

Add container integration through:

- OCI hooks
- containerd
- Docker

### Phase 7 — Multi-GPU

Add topology-aware placement for multi-GPU systems.

### Phase 8 — Distributed Runtime

Add:

- multi-host coordination
- high availability
- Raft-based coordination

Kubernetes integration is deliberately treated as a later, optional bridge rather than the core design center.

## Current Status

🚧 **Early development — not production-ready**

The repository contains the Week 1 C++/CMake foundation, CI, sanitizer
configurations, formatting/static-analysis configuration, and a tested
move-only POSIX file-descriptor abstraction. Product Phase 0 now includes an
Alibaba Spot GPU trace loader, discrete-event clock, GPU-capacity model, FCFS,
SJF, and weighted-fair dispatch policies, with a comparison report.

```bash
./build/loom-sim path/to/job_info_df.csv --gpus 8
```

The simulator is non-preemptive. Weighted-fair dispatch ranks ready jobs by
`duration × requested GPUs / weight`; the optional CSV `weight` column defaults
to `1`. Fractional GPU requests are represented in hundredths of a GPU; the
`--gpus` capacity remains a whole-GPU count. This is an offline policy
experiment, not a continuous fair-share or real-hardware guarantee. The policy
report compares average wait, average turnaround, makespan, and simulated GPU
utilization.

Current execution sequence:

```text
Day 0 infrastructure
        ↓
Phase 0 simulator
        ↓
Real-host daemon foundation
        ↓
Resource manager
        ↓
Concurrent scheduler
```

The first 90-day plan targets:

```text
Weeks 1–4   → Phase 0
Weeks 5–7   → Phase 1
Week 8      → HAMi-core validation spike
Weeks 9–12  → Phase 2
Week 13     → Phase 3 begins
```

## Development Workflow

For substantial changes, the expected workflow is:

```text
Requirement
    ↓
Plan
    ↓
Architecture review
    ↓
Implementation
    ↓
Tests
    ↓
Sanitizers / Static analysis
    ↓
Benchmark when applicable
    ↓
Code review
    ↓
Commit
```

Before closing a phase:

- relevant ADRs are documented
- ASan and TSan are clean where relevant
- `clang-tidy` has no unresolved warnings
- required unit, concurrency, chaos, and fuzz tests pass
- required benchmarks are recorded
- documentation reflects the actual implementation
- the phase has a closing devlog entry
- the appropriate milestone tag is created

## Building

Loom uses CMake and C++20.

Typical local build:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

Run tests:

```bash
ctest --test-dir build --output-on-failure
```

AddressSanitizer build:

```bash
cmake -S . -B build-asan \
  -DCMAKE_BUILD_TYPE=Debug \
  -DSANITIZE_ADDRESS=ON

cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```

The project also maintains ThreadSanitizer support for concurrency-sensitive development.

## Continuous Integration

GitHub Actions is used to validate the project.

The initial CI pipeline verifies:

- Debug configuration
- Debug build
- CTest
- AddressSanitizer configuration
- AddressSanitizer build
- AddressSanitizer test execution

CI is intentionally kept small at the current stage and will expand as the project develops.

## Benchmarking

Performance claims are treated as engineering measurements rather than assumptions.

Benchmarks should record:

- methodology
- workload
- build configuration
- environment
- warm-up behavior
- measured distributions
- comparison baseline

Results are stored under:

```text
bench/results/
```

The goal is to make phase-over-phase regressions visible and make performance claims reproducible.

## Security and Isolation

Loom will control access to real GPU resources, making the daemon a genuine security and trust boundary.

Isolation guarantees must therefore be measured and documented honestly.

The current design intends to use:

```text
cgroups v2
     +
HAMi-core
     ↓
GPU memory / compute enforcement
```

HAMi-core integration is treated as a validation step rather than an assumption. Its compatibility, license, and isolation behavior must be verified against the exact version adopted by Loom.

No hard-isolation claim should be made without Loom's own measured evidence.

## Competitive Positioning

Loom deliberately solves a different problem from several adjacent projects.

| Project | Primary focus |
|---|---|
| dstack | Provisioning and running workloads across infrastructure |
| SkyPilot | Cloud and infrastructure optimization |
| Slurm | HPC batch scheduling |
| Kubernetes DRA | Device allocation within Kubernetes |
| KAI Scheduler | GPU scheduling inside Kubernetes |
| HAMi | Accelerator virtualization/isolation inside Kubernetes |
| llm-d / Dynamo | Large-scale inference infrastructure |
| **Loom** | **Fair, enforced sharing of GPUs already owned by a team** |

Loom should coexist with provisioning tools where appropriate rather than attempting to replace them.

For example, a team could provision infrastructure using another platform and then use Loom to manage contention on the GPUs once that hardware exists.

## Design Principles

### 1. Standalone First

The core scheduler should not require Kubernetes, Slurm, or another cluster control plane.

### 2. Clear Boundaries

Vendor APIs, scheduling policy, resource management, and enforcement should remain independently testable.

### 3. Evidence Over Claims

Performance, isolation, and scalability claims must be backed by reproducible measurements.

### 4. Small, Understandable Components

Prefer a small number of well-defined components over premature distributed architecture.

### 5. Don't Reinvent Solved Problems

Where reliable external infrastructure exists, Loom should integrate with it instead of rebuilding security-sensitive or complex technology unnecessarily.

### 6. Build What the Current Phase Requires

Future-phase functionality should not be implemented early merely because it appears interesting.

## Contributing

Loom is an early-stage project and its architecture is still evolving.

Before contributing significant changes:

1. Read `AGENTS.md`.
2. Read the relevant documentation in `docs/`.
3. Check the current roadmap and milestone.
4. Keep changes scoped to the current phase.
5. Add tests for non-trivial behavior.
6. Run the relevant build, tests, and sanitizers.
7. Document non-obvious architectural decisions.

## Documentation

Important project documentation:

```text
docs/
├── architecture.md
├── adr/
├── product/
├── roadmap/
└── devlog/
```

The product plan defines **what Loom is and where it is going**.

The build plan defines **how Loom is executed phase by phase**.

Architecture documentation describes **how the implemented system is structured**.

ADRs capture **why important technical decisions were made**.

## License

Apache License 2.0.

## Project Status

Loom is currently **early-stage and under active development**.

Interfaces, implementation details, isolation behavior, performance characteristics, and hardware support are still being validated.

The long-term goal is simple:

> **Make sharing a small pool of expensive GPUs fair, measurable, and enforceable — without requiring a cluster platform.**

---

**Loom — fair-share scheduling for GPUs you already own.**
