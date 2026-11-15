# Loom — Architecture

**Status of this document:** living, not aspirational fiction. It describes Loom as it actually exists at the current git tag, plus clearly-marked `Planned` sections for phases that haven't shipped yet. Per the build plan's phase-closeout template (Section 7), this file gets updated at the end of every phase that changes the design it describes — if an implementation ends up diverging from what's written here, this document is what moves, not a footnote explaining the gap.

**Current implementation status:** Phase 0 implementation and full public-trace validation are complete in the working tree: Alibaba Spot trace loading, a discrete-event clock and GPU-capacity model, and FCFS/SJF/weighted-fair dispatch are implemented. Formal phase closeout/milestone approval remains; no release tag has been created.

**Companion documents:** `loom-master-roadmap.md` (product phases, full deliverables per phase), `loom-learning-roadmap.md` (learning phases), `loom-final-product-plan.md` (positioning, competitive analysis, the five adjustments this architecture already reflects), `docs/adr/` (one record per non-obvious decision — this document summarizes them, ADRs hold the full reasoning), `bench/results/` (the numbers behind every performance claim made here).

---

## 1. System Context

Loom is a single daemon (`loomd`) that resolves contention for a fixed, already-owned pool of GPUs among simultaneous users and jobs — fair-share scheduling plus enforced hard isolation, with no cluster, no control plane, and no dependency on Kubernetes or Slurm. Full positioning and competitive reasoning live in the final product plan; this document only restates the parts that constrain the architecture directly:

- **Unit of management:** GPUs physically visible to one host (or, from Phase 8 onward, a small set of hosts Loom itself coordinates — not a cluster it provisions).
- **Unit of work:** a request for a slice of GPU memory and/or compute time, held for the lifetime of a process, not a batch job with exclusive node reservation.
- **Trust boundary:** `loomd` runs with the privilege to grant or restrict real GPU access. It is a genuine security boundary, not just a scheduling convenience — see Section 8.

### 1.1 Non-Goals

These are architectural constraints, not just positioning copy — a design that quietly grows into any of these has drifted from what Loom is:

- **Not a provisioner.** Loom never finds, rents, or launches capacity on infrastructure it doesn't already have local device access to. No cloud APIs, no multi-cloud arbitrage, no spot-instance logic. (That line is worth watching over time — see final plan Section 10's first named risk.)
- **Not a Kubernetes scheduler.** Phase 9, if built at all, is a thin adapter running existing Loom components inside a cluster — never a from-scratch DRA driver or scheduler extender competing with KAI/HAMi on their own turf.
- **Not a hyperscale inference-serving stack.** No prefill/decode disaggregation, no KV-cache-aware routing. That's Dynamo/llm-d's problem, not Phase 4's.
- **Not MIG- or vendor-hardware-dependent.** Isolation has to work on commodity, non-partitionable GPUs, which is exactly why the Enforcement Layer (Section 4.4) exists instead of relying on hardware partitioning.

---

## 2. High-Level Component Diagram

```mermaid
flowchart TB
    subgraph Clients
        CLI["loomctl (CLI)"]
        SIM["loom-sim<br/>offline, Phase 0 policy sandbox"]
    end

    subgraph loomd["loomd — single daemon process"]
        IPC["IPC Server<br/>UDS + epoll"]
        RM["Resource Manager<br/>WAL ledger · admission control · quota engine"]
        SCHED["Scheduler<br/>fair-share (vruntime) + gang scheduling"]
        OPT["Optimization Engine<br/>fragmentation & co-location heuristics"]
        ENF["Enforcement Layer<br/>HAMi-core (LD_PRELOAD) + cgroups v2 device rules"]
        DEV["Device Adapter<br/>NVML today, pluggable backend boundary"]
        TEL["Telemetry / Event Bus"]
    end

    GPU[("Physical GPU pool")]
    OBS["Prometheus / dashboards"]

    CLI -- "UDS request" --> IPC
    IPC --> RM
    RM --> SCHED
    SCHED --> OPT
    OPT --> ENF
    SCHED --> ENF
    ENF --> DEV
    DEV --> GPU
    RM --> TEL
    SCHED --> TEL
    TEL --> OBS
    SIM -. "informs policy design of" .-> SCHED
```

`loomd` is one process, not a set of coordinated services — every box inside the `loomd` subgraph is a module linked into the same binary (Phases 0–7), not a separate deployable. That stops being strictly true only in Phase 8 (Section 4.12), where a Raft-coordinated control plane spans multiple hosts' `loomd` instances — and even then, each host still runs one `loomd`, not a fleet of microservices.

---

## 3. Key Architectural Principles

1. **One binary, real hardware, from day one.** Phase 0's simulator existed to build scheduling-policy intuition cheaply, not to defer building the real daemon — `loomd` starts managing actual devices in Phase 1.
2. **The device adapter boundary is load-bearing, not aspirational.** Every call into NVML goes through one seam (Section 4.2), written from Phase 1 as if a second backend (AMD/ROCm) is coming — because per the final plan, it is, eventually. "Vendor-neutral" isn't allowed to appear in any public claim until that boundary has actually been proven with a second vendor (final plan Section 8).
3. **Depend on solved, security-sensitive problems instead of reinventing them.** HAMi-core for CUDA/NVML interception (Section 4.4), and later an established Raft library for consensus (Section 4.12) and containerd's existing OCI hook surface for container integration (Section 4.11) — not hand-rolled equivalents. This is a repeated pattern, not a one-off exception for HAMi-core.
4. **Every isolation and performance claim is measured, not asserted.** If it's not in `bench/results/`, it isn't a claim Loom makes publicly. This applies as much to "hard isolation via HAMi-core" as to scheduler fairness numbers.
5. **Crash safety is a designed property of the Resource Manager, not a hoped-for side effect.** The ledger is WAL-backed specifically so that "kill `loomd` -9 mid-allocation" has a defined, tested, correct recovery path (Section 6.2) — not "restart and hope."

---

## 4. Components

Each subsection includes a **Status** tag (`Planned`, `In Progress`, or `Shipped — vN.N`) — keep these current at every phase closeout.

### 4.1 `loomd` — the daemon (Phase 1)
**Status:** Planned

The process that owns everything below. Runs as a systemd unit (final plan Section 8's "install in one command" bar), daemonizes correctly, handles `SIGTERM` for graceful shutdown, and exposes exactly one interface to the outside world: the IPC Server. It holds no state that the WAL-backed ledger doesn't also hold — the daemon process itself should be freely killable and restartable without losing correctness, only availability during the restart window.

### 4.2 IPC Server (Phase 1)
**Status:** Planned

A Unix Domain Socket server, multiplexed with `epoll`, speaking a small request/response protocol to `loomctl` (allocate, release, status, list). UDS instead of a network socket is deliberate: Loom manages hardware on one host (or a set of hosts it directly coordinates from Phase 8), not a network-addressable service — there's no reason to expose a TCP port and the attack surface that comes with one. Protocol versioning matters here in the same way the on-disk ledger format does (Section 7) once `loomctl` and `loomd` might ship independently.

### 4.3 Device Adapter (Phase 1)
**Status:** Planned

The NVML-backed boundary between everything else in `loomd` and the actual GPU vendor SDK. Every other component (Resource Manager, Scheduler, Enforcement Layer, Telemetry) talks to devices only through this interface — never to `libnvidia-ml.so` directly. Concretely:

```
DeviceAdapter (interface)
 ├─ enumerate() -> [DeviceHandle]
 ├─ query(DeviceHandle) -> DeviceState (mem used/total, utilization, ECC, etc.)
 ├─ subscribe(DeviceHandle, callback)   # for Telemetry's polling loop
 └─ NvmlDeviceAdapter (Phase 1 implementation)
 └─ RocmDeviceAdapter (Phase 7+, not built until a second vendor is validated)
```

This is the seam named in the final plan's second adjustment: written assuming a second backend from day one, even though that backend isn't built for years. The cost of doing this early is small (one interface, one implementation); the cost of retrofitting it after the Resource Manager and Scheduler have baked in NVML-specific assumptions would not be.

### 4.4 Enforcement Layer (Phase 2)
**Status:** Planned — pending the HAMi-core spike (build plan Week 8)

This is where Loom's isolation claim actually gets enforced, and it is explicitly *not* built from scratch. Per the final plan's Section 6 finding: HAMi-core (`libvgpu.so`) is a standalone `LD_PRELOAD` library that intercepts the CUDA Driver API and NVML calls in user space, with no Kubernetes dependency of any kind — it hooks `cuMemAlloc`, `cuLaunchKernel`, and related calls, and rejects allocations past a configured per-process limit. NVIDIA's own KAI Scheduler team evaluated building an equivalent and adopted HAMi-core instead.

Integration shape (confirmed by the Phase 2 spike, recorded as an ADR before implementation starts):

```
Resource Manager grants a lease (mem limit, SM% limit) for PID
        │
        ▼
Enforcement Layer sets CUDA_DEVICE_MEMORY_LIMIT / CUDA_DEVICE_SM_LIMIT
and LD_PRELOAD=libvgpu.so in the target process's launch environment
        │
        ▼
cgroups v2 device rules provide the coarser, OS-level backstop
(device node access control) underneath HAMi-core's finer-grained,
in-process interception
```

Two things this layer must never do silently: (1) claim an isolation guarantee that hasn't been measured against HAMi-core's actual behavior on the pinned version (final plan Section 9, item 4), and (2) let the HAMi-core dependency's license status go unverified past the initial spike — third-party CUDA/driver-interception code is exactly the category where "it was fine at integration time" isn't the same as "it's still fine two years later" (final plan Section 10's named HAMi-core risk).

### 4.5 Resource Manager & Ledger (Phase 2)
**Status:** Planned

The single source of truth for "who has what, right now, and who's waiting." Two pieces:

- **WAL-backed allocation ledger.** Every state transition (request received → admitted/rejected → granted → released) is appended to a write-ahead log before it's considered real. This is what makes the `kill -9` recovery test in Section 6.2 possible — replay is idempotent and reconciles against live device state on restart, rather than trusting in-memory state that just vanished.
- **Admission control / quota engine.** Decides whether a new request can be admitted at all before it ever reaches the Scheduler — this is where per-user or per-team quotas are enforced, independent of scheduling fairness (which governs *order*, not *whether*).

On-disk format versioning for this ledger is covered in Section 7 — it is not optional past the earliest phases.

### 4.6 Scheduler (Phase 3)
**Status:** Planned

A concurrent job queue and thread pool (Learning Phase 6's concurrency work lands here directly) implementing:

- **Fair-share scheduling**, vruntime-derived (the same conceptual lineage as CFS) — jobs accumulate virtual runtime as they consume GPU resources, and the scheduler always favors the job with the least accumulated share.
- **Gang scheduling** for jobs that need multiple GPUs to start atomically — all-or-nothing admission, not partial starts that deadlock waiting for the rest of a job's devices.
- **A preemption controller**, since fair-share without preemption degrades to "fair only for jobs that started after the last unfair one finished."

Every scheduling policy is benchmarked against Phase 0's simulator baselines before it's considered validated (build plan Section 1, step 7) — the simulator's job doesn't end at Phase 0, it becomes the standing regression baseline for scheduler changes.

### 4.7 Optimization Engine (Phase 4)
**Status:** Planned

Fragmentation and co-location awareness on top of the Scheduler's base policies — heuristics informed by occupancy data (Learning Phase 8's CUDA depth) about which jobs can safely share a device without contending for the same SM/memory bandwidth budget. Explicitly out of scope here, per the final plan's fourth adjustment: any inference-serving-specific QoS awareness (prefill/decode split, KV-cache routing) — that ground belongs to Dynamo/llm-d, and folding it in here would blur Loom's positioning for no real benefit to its actual target segment.

### 4.8 Telemetry / Event Bus (Phase 5)
**Status:** Planned

Structured events (allocation granted/released, quota rejections, scheduler decisions) plus device metrics polled through the Device Adapter, published internally on an event bus and exported externally via a Prometheus exporter. Dashboards consume this for both operator visibility and the utilization-improvement numbers the validation plan (final plan Section 9) depends on — this is also the first component a design partner sees, per that same section, well before the full scheduler is "done."

### 4.9 `loomctl` (Phase 1, extended each phase)
**Status:** Planned

The CLI client. Talks to `loomd` only through the IPC Server's protocol (Section 4.2) — it has no privileged access of its own and no direct device or ledger access. Every new capability `loomd` gains (scheduling policies in Phase 3, telemetry queries in Phase 5, multi-GPU topology in Phase 7) surfaces here as a new subcommand, not a new access path.

### 4.10 `loom-sim` (Phase 0)
**Status:** In Progress

A discrete-event, non-preemptive simulator loads Alibaba's public Spot GPU `job_info_df.csv` records into typed jobs, advances a simulated clock between arrivals and completions, and tracks a configurable whole-GPU capacity with requests represented in hundredths of a GPU. It compares FCFS, shortest-job-first, and weighted-fair dispatch using average wait, average turnaround, makespan, and simulated GPU utilization. Weighted-fair dispatch orders eligible jobs by normalized GPU service (`duration × requested GPUs / weight`); the optional input `weight` column defaults to one. This is a policy-experiment heuristic, not a continuous fair-share guarantee. The simulator remains the inexpensive place to prototype and regression-test scheduling policies before they are built into the real Scheduler (Section 4.6), and the standing baseline for later comparisons.

### 4.11 Container Integration (Phase 6)
**Status:** Planned

An OCI hook plus containerd/Docker integration so a leased GPU allocation applies correctly to a containerized process, not just a bare host process. Per the architectural principle in Section 3: this uses containerd's existing hook surface, it does not reimplement container device injection from scratch.

### 4.12 Multi-GPU & Distributed Runtime (Phases 7–8)
**Status:** Planned

- **Phase 7 — topology-aware placement:** scheduling decisions that account for NVLink/PCIe topology between GPUs on one host, so co-located jobs aren't placed across a slow interconnect when a fast one was available.
- **Phase 8 — distributed runtime:** Loom's ledger and scheduler extend across a small set of hosts Loom itself coordinates, using Raft for control-plane HA (an established library, evaluated via the time-boxed spike named in the build plan Section 3 — not a hand-rolled consensus implementation). This is still "a tool that manages hardware you already own," not a provisioner — the distinction from Section 1.1 holds even as the unit of management grows from one host to a few.

### 4.13 Kubernetes Bridge (Phase 9 — optional)
**Status:** Deferred / optional, per final plan Section 7 adjustment 3

Not on the 12-month timeline, and demoted from "required 1.0 milestone" to "optional later bridge for customers who outgrow standalone Loom." If built, it's a thin adapter running the existing components above inside a cluster — explicitly not a from-scratch DRA driver or scheduler extender. Whether this gets built at all depends on the validation plan's findings (final plan Section 9), not a predetermined roadmap commitment.

---

## 5. Data Flow Walkthroughs

### 5.1 Status query (read path, Phase 1)

```mermaid
sequenceDiagram
    participant U as User
    participant C as loomctl
    participant D as loomd (IPC Server)
    participant DA as Device Adapter

    U->>C: loomctl status
    C->>D: StatusRequest (UDS)
    D->>DA: query(all devices)
    DA-->>D: DeviceState[] (mem, utilization, ECC)
    D-->>C: StatusResponse (JSON)
    C-->>U: rendered device table
```

### 5.2 Job admission and enforcement (write path, Phases 2–3)

```mermaid
sequenceDiagram
    participant U as User process
    participant C as loomctl
    participant D as loomd (IPC Server)
    participant RM as Resource Manager (Ledger)
    participant S as Scheduler
    participant E as Enforcement Layer
    participant G as GPU

    U->>C: loomctl run --gpu-mem 4G --sm 25%
    C->>D: AllocateRequest (UDS)
    D->>RM: admit(request)
    RM->>RM: append WAL entry (PENDING)
    alt quota exceeded
        RM-->>D: rejected
        D-->>C: AllocateResponse (rejected, reason)
    else admitted
        RM->>S: enqueue(job, quota)
        S->>S: fair-share / gang scheduling decision
        S->>RM: grant(job)
        RM->>RM: append WAL entry (GRANTED)
        RM->>E: configure limits for job's PID
        E->>G: HAMi-core (LD_PRELOAD) enforces mem/SM limits
        D-->>C: AllocateResponse (lease id)
        C-->>U: job scheduled, lease <id>
    end
```

### 5.3 Crash recovery (Phase 2's defining chaos test)

```mermaid
sequenceDiagram
    participant Op as Operator / CI
    participant D as loomd
    participant WAL as WAL (on disk)
    participant RM as Resource Manager
    participant DA as Device Adapter

    Op->>D: kill -9 (mid-allocation)
    Note over D: process dies, no clean shutdown
    Op->>D: systemd restarts loomd
    D->>RM: init()
    RM->>WAL: replay entries since last checkpoint
    WAL-->>RM: PENDING / GRANTED / RELEASED records
    RM->>RM: reconcile ledger state (idempotent replay)
    RM->>DA: query live device state
    DA-->>RM: actual mem/SM usage per device
    RM->>RM: cross-check ledger vs. live state, flag mismatches
    RM-->>D: ledger recovered, consistent
```

This exact scenario is the automated, on-every-commit chaos test the final plan's "industrial-grade" bar (Section 8) requires — not a manual check performed once and trusted forever.

---

## 6. Concurrency & Reliability Model

### 6.1 Concurrency
The Scheduler's job queue and thread pool are the primary concurrent structures (Learning Phase 6). Every concurrent data structure in `core/` ships with a TSan-clean build as part of its Definition of Done (build plan Section 3) — not as a follow-up task. Cache-conscious layout for hot structures (the ledger's in-memory index, the scheduler's queue) is informed by Learning Phase 4's cache-line and false-sharing material, applied where benchmarks (not intuition) show it matters.

### 6.2 Crash safety
Covered in detail in Section 5.3. The invariant: **the ledger's on-disk state is always at least as current as what any client was told**, so a crash can only lose availability during the restart window, never correctness of what's recorded as granted or released.

### 6.3 Failure domains
Through Phase 7, `loomd`'s failure domain is one host — if it's down, GPU allocation on that host is unavailable until restart, but no other host is affected. Phase 8 changes this deliberately: Raft-based HA means the control plane can tolerate a minority of hosts failing without losing availability, which is a genuinely different reliability property and should be described as such, not folded into the same claims as the single-host case.

---

## 7. On-Disk Formats & Versioning

Per the final plan's "industrial-grade" bar (Section 8): the ledger format and `loomd` config format are versioned from the first release that ships either, with an explicit migration path for version N → N+1 — not a forced wipe on every release. Concretely:

- Every WAL entry and checkpoint file carries a format version tag.
- `loomd` refuses to start against a ledger from a newer major version than it understands, and migrates automatically from older minor versions it does understand.
- Migration logic is tested the same way crash recovery is: as an automated test with a fixture ledger from each prior version, not a manual "should still work" assumption.

---

## 8. Security & Threat Model

`loomd` is a genuine trust boundary — a process that grants or restricts real GPU access on behalf of multiple users. Per the final plan's Section 8, this scrutiny is pulled forward rather than deferred to a late "Phase 10" hardening pass:

- **What `loomd` protects against:** one user's process exceeding its granted memory/compute share and starving or crashing another user's job on the same device.
- **What `loomd` does *not* protect against (state this honestly, publicly, once documented):** a process with root or the ability to bypass `LD_PRELOAD` injection (e.g., via static linking against CUDA, or running as a privileged container) can defeat HAMi-core's interception. The enforcement boundary is real but it is a user-space interception layer, not a hardware-partitioned guarantee like MIG — this is exactly the honest-boundary requirement final plan Section 8 calls for, applied concretely.
- **Who has access to what:** the UDS socket's filesystem permissions are the first access-control layer for `loomctl` → `loomd` communication; document the intended permission model (single-user-owns-the-socket vs. shared-group access for multi-user hosts) before Phase 2's quota engine makes that distinction load-bearing.

A full threat model document belongs in `docs/threat-model.md`, reviewed before Phase 2 ships anything that grants real device access outside a spike/demo context — this section is the pointer to that requirement, not a substitute for it.

---

## 9. Technology Choices

| Concern | Choice | Rationale |
|---|---|---|
| Core language | C++20 | RAII for device/allocation handles (Learning Phase 1), performance headroom for a daemon on the hot path of GPU access |
| Build system | CMake, `FetchContent` for deps | Sanitizer build types (ASan/TSan) as presets from commit 1, not bolted on later |
| Testing | GoogleTest | Unit + integration + chaos tests, mirroring `core/`'s structure |
| Benchmarking | Google Benchmark | Statistical rigor per Learning Phase 7 — distributions, not single points |
| IPC | Unix Domain Sockets + `epoll` | Single-host scope; no network attack surface for a tool that isn't a network service |
| Isolation enforcement | HAMi-core (`LD_PRELOAD`) + cgroups v2 device rules | Don't reinvent a solved, security-sensitive interception problem (Section 3, principle 3) |
| Device query/monitoring | NVML, behind the Device Adapter boundary | Vendor-neutral by architecture, not afterthought |
| Consensus (Phase 8) | TBD — evaluated via time-boxed spike | Adopt an established Raft library rather than hand-rolling consensus |
| Container integration (Phase 6) | containerd's existing OCI hook surface | Same "don't reinvent" principle applied to device injection |
| License | Apache 2.0 or MPL 2.0 (final choice at Day 0) | Compatibility with HAMi-core's license, re-verified at the Phase 2 spike rather than assumed permanent |

---

## 10. Phase → Architecture Cross-Reference

| Product Phase | Section(s) here | Governing ADR(s) |
|---|---|---|
| P0 — Simulator | 4.10 | `docs/adr/0001-*` |
| P1 — Runtime/daemon skeleton | 4.1, 4.2, 4.3, 4.9 | `docs/adr/0002-*` |
| P2 — Resource Manager + Enforcement | 4.4, 4.5, §5.2, §5.3, §7 | `docs/adr/000N-hami-core-integration.md` |
| P3 — Scheduler | 4.6 | `docs/adr/000N-*` |
| P4 — Optimization Engine | 4.7 | `docs/adr/000N-*` |
| P5 — Telemetry | 4.8 | `docs/adr/000N-*` |
| P6 — Containers | 4.11 | `docs/adr/000N-containerd-shim.md` |
| P7 — Multi-GPU | 4.12 | `docs/adr/000N-*` |
| P8 — Distributed Runtime | 4.12, §6.3 | `docs/adr/000N-raft-library.md` |
| P9 — Kubernetes (optional) | 4.13 | `docs/adr/000N-*` (only if built) |

Fill in each ADR filename as the corresponding spike or design decision actually happens — this table exists so a reader can find "why is it built this way" without spelunking through git history.

---

## 11. How This Document Evolves

This file is a build-plan artifact, not a one-time writeup:

1. **Day 0:** exists as this skeleton, target-state, nothing marked `Shipped`.
2. **Every phase closeout** (build plan Section 7): if the phase's implementation matched this document, update the relevant component's **Status** line. If it diverged, update the description itself — this document follows reality, not the reverse.
3. **Every ADR** gets a one-line cross-reference added to Section 10 the same day it's written, not batched up later.
4. **The "Current implementation status" line at the top of this document** is the single fastest way for anyone — including future you — to know how much of this is real yet. Keep it accurate before anything else in this file.

---

## 12. Open Questions (revisit, don't ignore)

- Exact wire format for the `loomctl` ↔ `loomd` IPC protocol (Phase 1 — protobuf vs. a hand-rolled framed format is a real trade-off worth a short ADR, not a default).
- Whether admission control quotas are per-user, per-team, or configurable as either (Phase 2 — affects the Resource Manager's data model directly).
- Raft library choice (Phase 8 spike, per Section 3 principle 3 and Section 9's table).
- Whether Phase 9 gets built at all (explicitly deferred to validation-plan findings, not a scheduling question).
