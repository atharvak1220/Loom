# Loom — Build Plan & Execution Playbook

*This is the "how," not the "what" or "why" — those already exist. `loom-master-roadmap.md` has the 12 product phases in full detail. `loom-learning-roadmap.md` has the 15 learning phases in full detail. `loom-final-product-plan.md` has the positioning and the five adjustments. This document tells you how to actually move through all three, week by week, as one person.*

> **Revision note:** this pass fixes three cross-references that pointed at the wrong section of the final product plan (the validation plan is Section 9, not Section 5 or 6 — those numbers had drifted from an earlier draft), names `docs/architecture.md` explicitly wherever the plan previously said "the top-level architecture doc," and folds the HAMi-core license check into the Week 8 spike deliverable so it doesn't ride along unverified. Nothing about the phase order, timeline, or five adjustments changed — see the summary alongside this file for the full list. `loom-master-roadmap.md` and `loom-learning-roadmap.md` weren't provided for this review, so phase-count and version-tag claims that depend on them (e.g. "12 product phases," `v0.1`–`v2.0`) are carried over as-is rather than re-verified here.

---

## 1. The Core Operating Principle: Tight Learn→Build Loops, Not Learn-Then-Build

The single biggest way this project fails isn't a bad architecture decision — it's spending eight months front-loading all fifteen learning phases before writing a line of `loomd`, and losing momentum before Product Phase 1 ever ships. The learning roadmap was already designed to prevent this (that's the entire point of moving the GPU/NVML primer up to Learning Phase 3), but it's worth stating the operating principle explicitly, because it governs every week of this plan: **learn exactly enough to unblock the next concrete build task, then build it, then learn the next thing that task's follow-on needs.** Never learn more than one phase ahead of what you're currently building.

Here's the dependency map that results, merging both roadmaps into one sequence — this is the actual order you'll move through, not the two documents' independent numbering:

| Step | Learning Phase(s) | Unlocks Product Phase | What ships |
|---|---|---|---|
| 1 | L1 — Advanced Modern C++ | P0 — Simulator | RAII device/allocation handles, `loom-sim` |
| 2 | L2 — Linux Systems Programming | P1 (part 1) — daemon skeleton | Daemonized `loomd` shell, UDS+`epoll` IPC |
| 3 | L3 — GPU Architecture & NVML Primer | P1 (part 2) — device monitoring | NVML-backed `loomctl status` |
| 4 | **New split: Enforcement Primer** (see below) | P2 (part 1) — HAMi-core spike | Isolation enforcement proven working, standalone |
| 5 | L4 — Computer Architecture, L5 — OS Internals | P2 (part 2) — Resource Manager | WAL-backed ledger, admission control |
| 6 | L6 — Advanced Concurrency | P3 (part 1) — Scheduler internals | Concurrent job queue, thread pool |
| 7 | L7 — Performance Engineering | P3 (part 2) + retroactive benchmark harness for P0–P2 | Shared benchmark infra, real numbers on everything so far |
| 8 | L10 — Scheduling Algorithms | P3 (part 3) — policies | Fair-share + gang scheduling, benchmarked vs. Phase 0 |
| 9 | L8 — CUDA Deep Dive, L9 — NVIDIA Runtime Tech (full) | P4 — Optimization Engine | Fragmentation/co-location heuristics, occupancy-informed |
| 10 | (telemetry needs no new learning phase — L7's tooling covers it) | P5 — Telemetry | Metrics, event bus, dashboards |
| 11 | L11 — Docker & Container Runtime | P6 — Containers | OCI hook, containerd/Docker integration |
| 12 | L12 — Multi-GPU Systems | P7 — Multi-GPU | Topology-aware placement |
| 13 | L13 — Distributed Systems | P8 — Distributed Runtime | Multi-node cluster, Raft HA |
| 14+ | L14 — Go, L15 — Kubernetes (only if Section 9's validation succeeds) | P9 — Kubernetes | Deferred, optional — see the final product plan, Section 7 |

**One new split, not in either original document, worth calling out explicitly:** the final product plan's Section 6 finding — that HAMi-core is a standalone `LD_PRELOAD` library with no Kubernetes dependency — means Product Phase 2 needs *just enough* MPS/cgroups/HAMi-core knowledge to integrate it, weeks before Learning Phase 9's full NVIDIA Runtime Technologies phase was originally scheduled to arrive (position 9 of 15). Resolve this the same way the learning roadmap already resolved the GPU Architecture conflict: pull a light **Enforcement Primer** forward — just cgroups v2 device rules (already covered in Learning Phase 2) plus reading HAMi-core's own integration docs and running its `LD_PRELOAD` demo — before Product Phase 2 starts. The deep MPS/MIG/DCGM material in Learning Phase 9 still lands in its originally-scoped position, later, once Phase 8's CUDA depth actually supports understanding it.

---

## 2. Day 0 — Project Setup Checklist

Do this before Week 1's learning content, in one sitting:

**Repository layout:**
```
loom/
  include/        # Public headers
  src/            # Library implementation + loomd daemon entry point
  cli/            # loomctl client
  sim/            # Offline simulator (can be its own CMake target)
  bench/
    results/       # bench/results/phase-N.md — raw numbers + methodology, per Section 7
  tests/           # GoogleTest tests, mirroring include/, src/, cli/, sim/
  docs/
    architecture.md  # the single living technical-architecture doc — see Section 7's phase closeout template
    adr/              # one short ADR per design decision, per Section 3's Definition of Done
    devlog/           # dated markdown entries, started Day 0 per this section
  .github/workflows/
  CMakeLists.txt
  README.md
  LICENSE
```
*(`docs/architecture.md` doesn't need to be complete on Day 0 — a one-paragraph skeleton naming the planned components from the master roadmap is enough. What matters is that the file exists from commit 1, so Section 7's phase closeout step "update `docs/architecture.md`" has something concrete to update rather than being invented mid-project.)*

**Toolchain, pinned now so it's never a mid-project decision:** CMake (with sanitizer build types wired in from the start — `-DSANITIZE=address`, `-DSANITIZE=thread` as CMake presets, not something you remember to add later), a recent GCC or Clang with C++20, Google Benchmark and GoogleTest as CMake `FetchContent` dependencies, `clang-format` and `clang-tidy` configs committed on day one so style never becomes a later argument with yourself.

**CI from commit 1, not "once it's working":** a GitHub Actions workflow that builds, runs the (initially empty) test suite, and runs an ASan build — even with zero tests, having the pipeline green from the first commit means every future commit either keeps it green or breaks it visibly, instead of "I'll add CI later" quietly never happening.

**License decision, made once, deliberately:** Apache 2.0 or MPL 2.0 — the license family HAMi-core, HAMi itself, and dstack currently use — and avoid GPL for anything that touches CUDA/driver interop. Decide this now; changing a project's license after contributors show up is a real headache later. Don't treat HAMi-core's own license as permanently settled just because it's Apache 2.0 today: the final product plan's Section 7 item 1 is right to flag this as something the Phase 2 spike re-confirms against the actual dependency (exact version pinned, license file as shipped) before Loom depends on it commercially, not something this Day 0 decision can finalize on its own.

**README written honestly, from day one, per the final product plan's Section 7 adjustment 5:** name dstack, SkyPilot, HAMi, KAI, and Slurm directly, and state the provisioning-vs-contention-resolution distinction in the first paragraph. Nobody will read this in week one, but it costs nothing to get right now and saves having to retrofit honest positioning onto a project that's already attracted the wrong expectations.

**GitHub Milestones created up front, matching the product roadmap's version tags exactly** (`v0.1` through `v2.0`, per the master roadmap's twelve phases) — even though `v0.9` through `v2.0` are a year away, having them exist as empty milestones makes progress visible and makes it obvious which issues belong to which phase.

**A devlog, started now, not once there's something impressive to show.** This directly addresses the "reach" risk named in the final product plan — the people with this problem aren't reading CNCF landscape pages, and a public record of real build decisions (including false starts) is what eventually reaches them. A `docs/devlog/` folder with dated markdown entries is enough; it doesn't need a platform.

---

## 3. Engineering Workflow Standards (Apply for the Whole Project)

**Branching:** trunk-based, short-lived feature branches (a few days at most), merged back to `main` once CI is green. Solo projects don't benefit from GitFlow-style long-lived branches — they add ceremony with no corresponding benefit when there's no team to coordinate merges with.

**Commit discipline:** conventional-commit-style prefixes (`feat:`, `fix:`, `bench:`, `docs:`) cost nothing and make `git log` into a usable project history later, including for anyone reviewing the repo as a portfolio piece.

**Definition of Done, per phase — this is the actual gate, not a vibe check.** Before tagging a phase's milestone, all of the following must be true, mirroring the master roadmap's twelve-part structure so nothing gets skipped:
- The design decisions for this phase are written down *before* the bulk of the implementation, not reconstructed afterward — a short ADR (Architecture Decision Record) in `docs/adr/`, even three paragraphs, forces the trade-off reasoning to happen deliberately instead of accidentally.
- Code compiles clean under both ASan and TSan builds where relevant, with zero warnings under `clang-tidy`'s default checks.
- The phase's specified concurrency/chaos/fuzz tests (from the master roadmap's "Testing Strategy" section for that phase) actually exist and pass, not just unit tests for the happy path.
- The phase's specified benchmark (from the master roadmap's "Benchmarks" section) has been run and the numbers are recorded in `bench/results/`, compared against the previous phase's baseline where one exists.
- Documentation listed in that phase's "Documentation" section exists in `docs/`.
- A git tag matching the milestone version is cut, and the devlog gets a closing entry for the phase.

**Time-boxed spikes for anything uncertain, tracked as their own issues, separate from the phase's main work.** The HAMi-core integration, the Raft library choice (Product Phase 8), and the containerd shim (Product Phase 6) are all explicitly flagged in the roadmaps as "evaluate before committing" — give each of these a hard time box (a few days, not open-ended), write the outcome as a short ADR regardless of which way it goes, and only then start the phase's real implementation work. An open-ended spike is how weeks disappear on a solo project with no one to notice. The HAMi-core spike specifically closes two questions, not one: the go/no-go on integration surface *and* a direct license-compatibility check against the pinned version (final plan Section 7, item 1) — don't let the second one ride along unverified just because the first one looks good.

**Weekly review, every Friday, fifteen minutes, written down:** what actually shipped this week, what's blocked and why, what next week's concrete target is. This is the single cheapest form of accountability available to a solo builder, and skipping it is the first sign of drift.

**Phase-gate review, at the end of every phase, before moving on:** check the outcome against that phase's "How to Know I'm Ready" criteria (learning roadmap) and "Deliverables" (product roadmap) explicitly, not just "does it feel done." If a phase-gate review reveals gaps, close them before starting the next phase's learning content — carrying technical debt forward compounds badly in a project this dependency-chained.

---

## 4. The First 90 Days — Week by Week

This is the concrete, no-ambiguity start. Each week names the learning focus, the build target, and what "done" looks like.

| Week | Learning focus | Build target | Done looks like |
|---|---|---|---|
| 1 | Day 0 setup (Section 2) + start L1 (RAII, move semantics) | — | CI green on an empty project; RAII wrapper class skeleton compiling |
| 2 | Finish L1 | Begin `loom-sim` (P0): Trace Loader, Sim Clock | Trace loader parses one public dataset correctly, unit-tested |
| 3 | L2 begins (processes, signals, sockets) | Continue P0: GPU Model, Policy Interface (FCFS) | FCFS policy runs against loaded trace end-to-end |
| 4 | Finish L2 core (epoll, UDS) | P0 close-out: SJF + weighted-fair policies, comparison report | `v0.1` tagged — Phase 0 Definition of Done met in full |
| 5 | L2 cgroups v2 deep-dive + L3 (GPU/NVML primer) | Begin P1: daemon skeleton reused from L2's exercise | Daemon daemonizes correctly, handles `SIGTERM`, serves a trivial IPC ping |
| 6 | Finish L3 | P1: NVML Adapter, Device Manager | `loomctl status` returns real device state as JSON |
| 7 | — (build week, no new learning content) | P1 close-out: benchmarks (polling overhead, IPC latency), docs | `v0.2` tagged |
| 8 | **Enforcement Primer** (Section 1's new split): cgroups device rules revisited + HAMi-core docs/demo | HAMi-core spike (time-boxed, per Section 3) | Spike ADR written: go/no-go on HAMi-core as the Phase 2 enforcement primitive, with your own measured isolation numbers *and* the pinned version's license confirmed clean against Loom's chosen license |
| 9 | L4 (Computer Architecture): cache lines, false sharing, NUMA basics | Begin P2: Resource Ledger data structures, informed by L4's cache-conscious layout | Ledger passes single-threaded correctness tests |
| 10 | L5 (OS Internals): CFS/vruntime, memory management | P2: WAL implementation, crash-recovery path | `kill -9` mid-allocation, restart, ledger recovers correctly — first version of this test |
| 11 | Finish L5 | P2: Admission Control, Quota Engine, HAMi-core integration (if spike said go) | Concurrent allocation requests correctly admitted/rejected under quota |
| 12 | — (build/hardening week) | P2 close-out: concurrency stress tests, WAL benchmarks, isolation documentation (now claiming real hard-isolation per the final plan's Section 6) | `v0.3` tagged |
| 13 | L6 begins (mutex, atomics, memory ordering) | Start P3: job queue skeleton | Basic thread-safe queue compiles, first TSan pass |

By day 90, Product Phases 0–2 are complete and tagged, Product Phase 3 has started, and six of the fifteen learning phases (including the new Enforcement Primer split) are behind you. That's a real, benchmarked, three-milestone-deep project in three months — the pace the rest of this plan assumes.

---

## 5. Months 4–12 — Phase Cadence

Past the detailed 90-day view, the same weekly rhythm (one buildable learning phase, then the product work it unblocks, then a close-out week) continues at roughly this cadence. Treat these as target windows, not hard deadlines — a phase that needs an extra two weeks because a chaos test keeps finding real bugs is time well spent; a phase padded out to fill its window because nothing else is ready is a signal to move faster.

| Month | Learning phase(s) in progress | Product phase in progress | Target milestone by month's end |
|---|---|---|---|
| 4 | L6 (finish), L7 begins | P3 (Scheduler: queue, preemption controller, gang scheduling) | Mid-P3 — job queue + thread pool hardened, TSan-clean |
| 5 | L7 (finish), L10 begins | P3 continued + policy work informed by L10 | `v0.4` tagged — scheduler alive, fair-share and gang policies benchmarked against Phase 0 baselines |
| 6 | L8 begins (CUDA deep dive) | P4 (Optimization Engine) | Fragmentation/co-location heuristics implemented, A/B benchmark harness working |
| 7 | L8 (finish), L9 (full NVIDIA runtime tech) | P4 close-out, P5 begins (Telemetry) | `v0.5` tagged; telemetry event bus and Prometheus exporter underway |
| 8 | — (consolidation; this is a good point for Section 9's validation-plan design-partner outreach to start in earnest) | P5 close-out | `v0.6` tagged — dashboards live, first real utilization-improvement numbers from dogfooding |
| 9 | L11 (Docker/container internals) | P6 (Container integration) | `v0.7` tagged |
| 10 | L12 (Multi-GPU) | P7 (Multi-GPU support) — only if you have or can rent multi-GPU hardware for the required benchmarks | `v0.8` tagged |
| 11 | L13 (Distributed systems) | P8 begins (Distributed runtime) | Raft spike complete, control plane skeleton up |
| 12 | L13 (finish) | P8 close-out | `v0.9` tagged — standalone distributed core complete |

At the twelve-month mark, per the final product plan's Section 7 adjustment 3, **Product Phase 9 (Kubernetes) and Learning Phases 14–15 (Go, Kubernetes) are deliberately not on this timeline.** That's not a gap — it's the point. Everything that makes Loom a real, usable product for its actual target segment (Section 3 of the final plan) is complete at Phase 8. Whether to spend a thirteenth month on Kubernetes depends entirely on what Section 9's validation work has told you by then, not on a predetermined schedule.

---

## 6. Solo-Builder Practices Specific to This Project

**Time-box the temptation to over-learn before building.** CUDA and distributed systems are both genuinely deep enough to read about indefinitely without writing a line of Loom code. The learning roadmap's "Hands-On Exercises" sections exist precisely to force a stopping point — if a learning phase's reading list is tempting you past two weeks without a corresponding build artifact, that's the signal to stop reading and start the phase's practical-skills project, even if you don't feel fully ready. You rarely do, and the build work itself teaches the remaining 20% faster than more reading would.

**Ship something visible every two to four weeks, independent of which phase you're mid-way through.** A benchmark number, a devlog entry, a short demo clip — this is what Section 9 of the final product plan's validation work depends on, and waiting until a "impressive enough" milestone means going quiet for months at a time, which kills both external interest and your own momentum.

**Actively resist scope creep toward Kubernetes or hyperscale inference features "to be taken seriously."** This is named explicitly as a risk in the final product plan's Section 10, and it's worth repeating here because it's the single most likely way this plan gets derailed — the pull to add a feature because a competitor has it is strong, and the entire positioning argument in the final plan is that Loom doesn't need to win on that ground.

**When learning-phase depth and product-phase deadlines conflict, working code that unblocks the next phase wins.** The learning roadmap is thorough by design, but its "How to Know I'm Ready" bars are aspirational mastery checkpoints, not hard gates — if Learning Phase 8's CUDA depth is 80% absorbed and Product Phase 4's optimization heuristics are ready to build, build them. Return to the remaining 20% of theory later if a real bug or benchmark result demands it; that's a more efficient use of time than blocking on completionism.

**Build in public accountability since there's no team to provide it.** The devlog from Section 2, a weekly commit summary, or even just posting benchmark results to a relevant community as they land — any of these substitute for the code-review and stand-up pressure a team provides, and they double as the distribution work Section 10 of the final plan already says matters as much as the engineering.

---

## 7. Milestone & Progress Tracking

**GitHub Milestones = the twelve product-phase version tags**, already defined in the master roadmap (`v0.1` through `v2.0`). Every issue gets assigned to exactly one milestone; an issue that doesn't obviously belong to the current milestone is either scope creep (defer it) or a sign the phase boundary needs revisiting (rare, but worth noticing when it happens repeatedly).

**Label issues by type**, not just by phase: `learning`, `build`, `spike`, `bench`, `chaos-test`, `docs` — this makes it possible to see at a glance, at any point, whether a phase is behind because of unfinished learning, unfinished implementation, or unfinished hardening, which are three different problems with three different fixes.

**Every benchmark result gets committed, not just eyeballed and discarded.** A `bench/results/phase-N.md` file per phase, with the raw numbers and the methodology (per Learning Phase 7's statistical-rigor standard — warm-up runs, distributions not single points, build type noted) turns the project's benchmark history into a real artifact over time, and makes phase-over-phase regressions visible immediately rather than discovered months later.

**Phase closeout is a template, not a fresh decision each time:** update `bench/results/`, write or finalize the phase's ADR(s) in `docs/adr/`, update `docs/architecture.md` if the phase changed the design it describes, write a closing devlog entry, cut the git tag. Doing this consistently is what makes the eventual project history legible to an outside reader — a hiring manager, a potential design partner, or future you six months from now trying to remember why a decision was made. `docs/architecture.md` is meant to describe Loom as it actually is at the current tag, not the aspirational end state — if a phase's implementation diverged from what the doc said going in, the doc is what should move.

---

## 8. Concrete Next Actions — This Week

No ambiguity about where to start:

1. **Today:** create the repo, the directory layout from Section 2 (including the `docs/architecture.md` skeleton), and the CI workflow — get a green pipeline on an empty project before writing any real code.
2. **Today or tomorrow:** write the honest README per Section 2's positioning guidance — this takes an hour and never needs redoing later.
3. **This week:** start Learning Phase 1's RAII exercises (Section 1, row 1) — the move-only handle class from scratch, not `std::unique_ptr` yet, per the learning roadmap's Phase 1 exercises.
4. **By end of week:** the first real commit to `sim/` — even just the Trace Loader's skeleton and a unit test for it — so Week 2 has something concrete to build on rather than starting cold.
5. **Friday:** first weekly review, per Section 3 — even in week one, write down what shipped and what next week's target is. Starting the habit on day one is easier than adding it once the project has momentum and feels like it doesn't need it yet.
