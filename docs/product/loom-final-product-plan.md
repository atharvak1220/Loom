# Loom — Final Product Plan

*The definitive version. This synthesizes the product roadmap, the learning roadmap, both prior differentiation analyses, and fresh verification of every major claim in them — including one important correction the last document missed. Read this one first; go to `loom-master-roadmap.md` and `loom-learning-roadmap.md` for execution detail once the positioning below is locked in, and `docs/architecture.md` (in the repo itself, once Day 0 is done) for how the decisions below actually get implemented component by component.*

> **Revision note:** re-verified against current sources — HAMi's CNCF Incubating status (July 2, 2026), HAMi-core's Apache 2.0 licensing, NVIDIA/KAI's adoption of HAMi-core (June 2026), and the SchedMD acquisition (December 2025) all check out as stated below. No factual corrections were needed; the only change in this pass is the architecture.md cross-reference above and in Section 6.

---

## 1. The Verdict

Build it. But the pasted analysis you just gave me, while directionally right about HAMi and llm-d, left one gap in its own gap-analysis: it didn't check whether "lightweight, no-Kubernetes-no-Slurm, multi-vendor" was already taken. I checked. It's partially taken — by a real, funded, actively-developed project called **dstack** — and the honest final positioning has to route around that, not repeat it. What's left after routing around it is narrower than "no Kubernetes" but sharper, more defensible, and — this is the important part — it's a problem dstack's own architecture structurally doesn't solve, not just a problem it hasn't gotten to yet.

---

## 2. The Final Unique Selling Point

**Loom is the fair-share scheduler and hard-isolation layer for a GPU box or small rack a team already owns — not a tool for finding or renting GPUs somewhere, a tool for fairly and safely sharing the ones already sitting in the room.**

That sentence is doing a specific job: it draws a line between two problems that keep getting bundled together under "lightweight GPU orchestration" but are actually different engineering problems with different owners in the current ecosystem:

- **The provisioning problem** — "where do I get a GPU, on which cloud, at what price, and how do I launch my job on it" — is already well-served by dstack and SkyPilot. Real projects, real funding, real production usage, genuinely good at this.
- **The contention-resolution problem** — "five people and a queue of jobs are all pointed at the same four GPUs I already own, right now, simultaneously — who gets what, how is it enforced, and what happens when someone's job tries to take more than its share" — is not what dstack or SkyPilot are built around. It's not what HAMi does either, because HAMi's entire architecture (mutating webhook, scheduler extender, device plugin) is wired into the Kubernetes API server by design. It's not Slurm's job either — Slurm's unit of work is a queued batch job with exclusive node reservation, not continuous fair-share time-slicing of a fixed device pool among simultaneous interactive and batch users.

Loom's whole roadmap — the WAL-backed allocation ledger (Product Phase 2), the vruntime-derived fair-share scheduler (Product Phase 3), the co-location and fragmentation awareness (Product Phase 4) — was always architected around *continuous multi-tenant contention resolution on a fixed pool*, not provisioning. That wasn't originally chosen as a competitive move; it fell out of the "start with a real daemon managing real hardware" build philosophy. It turns out to be the correct wedge anyway.

**Supporting pillars of the USP:**

1. **No cluster of any kind required.** Not Kubernetes, not Slurm's controller/compute-node model. A single binary managing GPUs it can see directly.
2. **Real isolation, not a spreadsheet.** Fair-share scheduling backed by actual memory/compute enforcement — see Section 6 for exactly how, without reinventing a solved problem.
3. **Vendor-neutral by architecture, not by afterthought.** The NVML Adapter boundary (Product Phase 1, Learning Phase 3) was already designed to be swappable — this now has a name and a reason, not just a "nice to have someday."
4. **Honest about what it isn't.** Not a provisioner (that's dstack's job, and Loom should say so, not compete with it). Not a Kubernetes scheduler (that's KAI/DRA/HAMi's job). Not a hyperscale inference-serving stack (that's Dynamo/llm-d's job). A tool that does one thing — fair, safe sharing of GPUs you already have — and does it without dragging in infrastructure you didn't ask for.

---

## 3. The Industrial-Level Problem, Precisely Stated

Every organization in this segment — a 3–20 person AI team, a university lab with a shared GPU workstation, a startup with a rack of owned or long-term-leased GPUs — hits the same operational problem the moment they have more than one person and more than one GPU: **contention with no enforcement mechanism.**

Today, that gets solved one of three ways, and all three cost real money or real risk:

- **Nothing** — first-come-first-served, coordinated over Slack, `nvidia-smi` and hope. This means idle GPU time nobody reclaims, jobs that silently OOM because two people didn't know they'd land on the same card, and no record of who used what — expensive hardware sitting underused or actively contended, with zero audit trail.
- **Stand up Kubernetes just for this.** A control plane, etcd, CRDs, and a platform-engineering skill nobody on a 5-person team necessarily has, to solve a problem that's fundamentally about four GPUs and five people, not about container orchestration at scale.
- **Stand up Slurm just for this.** Decades-mature, but its operational model (a controller daemon, node-level daemons, batch-queue semantics) is built for dedicated HPC clusters with ops staff — a genuine mismatch for a shared workstation or small rack, and industry commentary says as much directly.

This is a real, measurable cost problem, not a hypothetical one: GPUs are the single most expensive line item most of these teams have, and industry survey data already shows infrastructure leaders naming GPU efficiency and shared/fractional compute as a top-12-month priority. The segment paying this cost today either can't justify the operational overhead of the tools built for larger scale, or doesn't know a lighter option exists yet. That's the industrial-level problem: **expensive, contended, unaccountable hardware, in organizations too small for the tools built to manage it.**

---

## 4. The Full Competitive Map (Verified, August 2026)

| Project | Governance / Status | Requires Kubernetes | Requires a controller/cluster of any kind | Core problem it solves | Solves Loom's problem? |
|---|---|---|---|---|---|
| **Kubernetes DRA** | K8s core, GA in 1.34–1.36 | Yes (it *is* Kubernetes) | Yes | Structured device requests inside K8s | No — assumes K8s |
| **KAI Scheduler** | CNCF Sandbox, NVIDIA | Yes | Yes | Batch/training scheduling on K8s | No — assumes K8s |
| **HAMi** | **CNCF Incubating** (confirmed July 2026, hundreds of production orgs, 10+ accelerator vendors) | **Yes — architecturally.** Built as a mutating webhook + scheduler extender + device plugin, all K8s API constructs | Yes | Heterogeneous device virtualization/isolation *inside* K8s | No — same structural gap |
| **llm-d / Dynamo** | CNCF Sandbox (llm-d, March 2026) / NVIDIA (Dynamo, GA March 2026) | Yes | Yes | Disaggregated LLM inference at hyperscale (hundreds–thousands of GPUs) | No — different problem, different scale |
| **Slurm** (NVIDIA/SchedMD) | Decades-mature, NVIDIA-owned since Dec 2025 | No | Yes — controller + compute-node daemons | HPC batch-job scheduling, exclusive reservations | Partially — different unit of work (batch job vs. continuous fair-share) and heavy ops model |
| **dstack** | Open source (MPL 2.0), active, real community | No — explicitly markets against K8s/Slurm | Yes — a dstack server as control plane, provisioning cloud/on-prem capacity | **Provisioning and running workloads across clouds/on-prem** — dev environments, tasks, services | **No — different problem.** Solves "where do I get a GPU," not "how do many people fairly share the ones I already have, enforced" |
| **SkyPilot** | Open source, active | No | Yes — a SkyPilot controller | Cross-cloud cost arbitrage for job placement | No — same category as dstack, different emphasis (cost optimization over dev UX) |
| **ClearML** | Commercial, open-source core | No (multi-backend) | Yes — full platform | Full MLOps lifecycle, orchestration as one module among many | Partially — bundled into a much larger commercial platform, not a focused primitive |
| **Loom (this project)** | Early open source | **No** | **No — a single daemon, not a control plane over infrastructure it doesn't own** | **Fair-share scheduling + hard isolation on a fixed, already-owned GPU pool** | **Yes — this is the design center** |

The load-bearing distinction in that table isn't the "requires Kubernetes" column — dstack already clears that bar. It's the last two columns together: Loom is the only entry whose core problem is *contention resolution on hardware you already own*, running as a single daemon rather than a control plane that provisions or federates infrastructure. That's a narrower claim than "no Kubernetes," and it's the one that actually holds up.

---

## 5. Addressing the Overlap Honestly

dstack is a real, good, well-executed project, and pretending otherwise would undermine everything else in this document. It's worth being specific about where the lines actually are, since a prospective user will ask "isn't this just dstack?" within the first five minutes:

- dstack's primitives are **dev environments, tasks, and services** — things you *declare and launch*. Its mental model is closer to Terraform-for-AI-workloads: you say what you want, dstack finds or provisions where to run it (including across multiple clouds), and runs it.
- Loom's primitive is a **persistent, continuously-running resource ledger and scheduler** for GPUs it directly manages — its job starts *after* the hardware exists and is already claimed, arbitrating ongoing contention among simultaneous users with fairness guarantees and enforced isolation, not launching jobs onto capacity it found elsewhere.
- Concretely: dstack answers "run my training job on the cheapest available H100 right now." Loom answers "there are 4 people trying to use our 4 owned GPUs this afternoon — who gets how much, right now, and what stops one person's job from starving or crashing another's."

These aren't mutually exclusive, and it's worth saying so plainly rather than pretending zero overlap: a team could plausibly use dstack to provision a box and Loom to manage fair sharing of the GPUs on it once it exists. That coexistence framing is more credible than an overclaimed "we replace dstack" pitch would be, and it's honest.

---

## 6. Technical Foundation: Depend on HAMi-core, Don't Reinvent It

This is the single most important technical finding from this round of research, and it directly resolves the open question in Product Phase 2's design decisions about how to get real isolation without MIG hardware. (The concrete integration shape — where the `LD_PRELOAD` injection happens relative to the lease/allocation path — belongs in `docs/architecture.md`'s Enforcement Layer section once Phase 2 starts; this section stays at the "why," not the "how.")

**HAMi-core is not tied to Kubernetes.** It's a standalone shared library (`libvgpu.so`) that intercepts CUDA Driver API and NVML calls via `LD_PRELOAD`, enforcing hard memory and compute (SM) limits per process — entirely in user space, no kernel modifications, no Kubernetes dependency of any kind. Kubernetes-native projects (HAMi itself, Volcano) use it as their enforcement layer, but the library itself has no idea Kubernetes exists — it hooks `cuMemAlloc`, `cuLaunchKernel`, and friends, tracks usage in a shared-memory region, and rejects allocations past a configured limit. NVIDIA's own KAI Scheduler team evaluated building their own equivalent and chose to adopt HAMi-core instead — about as strong a technical endorsement as this space produces.

**The implication for Loom:** the same "don't rebuild solved, security-sensitive problems" principle that already governs the container-device-injection decision (Product Phase 6) and the Raft-library decision (Product Phase 8) applies directly here. Loom's Resource Manager (Product Phase 2) should integrate HAMi-core as its enforcement primitive for processes running directly on the host — `LD_PRELOAD`-inject it via the same lease/allocation mechanism the Resource Manager already grants, rather than hand-rolling CUDA interception logic from scratch. This is a genuine, low-risk shortcut to real hard-isolation (memory and compute limits enforced, not just monitored) months earlier than building it from scratch would allow, and it removes the single biggest technical risk item from the whole roadmap.

This also sharpens the honesty commitment from the original Phase 2 design decision: instead of "Loom offers soft multi-tenancy without MIG," the corrected, stronger claim becomes "Loom offers real hard-isolation without MIG, via the same interception library NVIDIA's own scheduler adopted" — a materially better product claim, earned rather than asserted, and one worth verifying yourself with the same benchmark methodology Learning Phase 9 already has you running (measure it, don't just cite it).

---

## 7. The Final Plan — What Actually Changes

The existing product roadmap (`loom-master-roadmap.md`) does not need a structural rewrite. Phases 0–8 were already standalone-first; that ordering turns out to be exactly right for this positioning, for reasons that keep getting confirmed rather than contradicted as the competitive picture updates. Five concrete changes, consolidated from everything above:

1. **Product Phase 2 (Resource Manager):** integrate HAMi-core as the enforcement primitive per Section 6, in place of (or alongside) the originally-scoped MPS+cgroups-only approach. Budget a time-boxed spike to validate license compatibility (HAMi-core's license needs a direct check before depending on it commercially) and integration surface before committing.
2. **Product Phase 1 (Runtime):** treat the NVML Adapter boundary as load-bearing from day one, not a Phase 11 nicety — write it assuming a second backend (AMD/ROCm) is coming, even though you won't build that backend until later.
3. **Product Phase 9 (Kubernetes):** demote from "required 1.0 milestone" to "optional later bridge for customers who outgrow standalone Loom." Scope it, when you get there, as a thin adapter running existing Loom components inside a cluster — not a from-scratch DRA driver competing with KAI+HAMi's now-combined offering on their own turf.
4. **Product Phase 4 (Optimization Engine):** the inference-QoS-awareness idea from the second differentiation document is now explicitly out of scope as a differentiator — that ground (prefill/decode, KV-cache-aware routing) belongs to Dynamo/llm-d, backed by five of the largest infrastructure companies on earth. Keep Phase 4 focused on what actually matters for the owned-hardware-contention problem: fragmentation, co-location safety, and fair-share tuning.
5. **Positioning and public framing (immediate, costs nothing in engineering time):** any README, pitch, or public description should name dstack, SkyPilot, HAMi, KAI, and Slurm directly and state plainly why Loom isn't competing with them — provisioning vs. contention-resolution, per Section 5. Silence on this invites the "isn't this just X" question repeatedly; addressing it head-on is more credible.

---

## 8. What "Industrial-Grade" Actually Requires

You asked for this explicitly, so here's the concrete bar — none of this is optional if the goal is a tool a stranger trusts with real GPU access, not a demo:

- **Install in one command, no source reading required.** A `.deb`/`.rpm` or a static binary plus a systemd unit, sane config defaults.
- **Crash safety proven in CI, not assumed.** `kill -9` the daemon at any point during a real allocation and it recovers a correct ledger — as an automated chaos test that runs on every commit, not a manual check performed once.
- **No overclaimed guarantees, anywhere.** Every isolation claim ships with the honest boundary of what it covers — this is now easier to get right, since HAMi-core's real hard-isolation replaces what would otherwise have been a "soft multi-tenancy, please read the fine print" caveat.
- **A real upgrade path before v1.0.** On-disk ledger and config formats need versioning and migration, not a forced wipe on every release.
- **A documented threat model, reviewed before anyone runs it with real device access.** A daemon that grants or restricts GPU access is a genuine trust boundary — pull this scrutiny forward from Product Phase 10 rather than deferring it.
- **At least two real hardware vendors actually working and benchmarked**, not just claimed — NVIDIA plus one more (AMD/ROCm is the natural second target, and HAMi's own multi-vendor support is direct evidence there's real demand for it) before "vendor-neutral" appears in any positioning copy.

---

## 9. Validation Plan (Condensed)

1. Dogfood on your own hardware the moment Product Phase 3 (single-node scheduler) is real — not a demo scenario, actual daily use.
2. Find 2–3 real design partners in the target segment — a lab, a small AI team, an indie multi-GPU builder — reachable through the same communities dstack and SkyPilot built their early users from (ML-tooling Discords, r/MachineLearning, local meetups). Give them the Phase 1 CLI monitor as soon as it exists; don't wait for the full scheduler to start getting signal.
3. Track GPU-utilization improvement vs. their prior ad-hoc process — this is already a Phase 4 benchmark, just point it at a real workload instead of synthetic traces.
4. Verify the HAMi-core integration's isolation claims with your own numbers before they appear in any public positioning (same discipline as Learning Phase 9's MPS-vs-MIG experiment, applied to this dependency).
5. Get Loom running against one real non-NVIDIA card before "vendor-neutral" is a headline claim anywhere.

If steps 1–2 don't surface real usage within a few weeks of a working Phase 3 build, that's a signal worth taking seriously in month 4, not discovered in month 14.

---

## 10. Risks, Named Honestly

- **The dstack/SkyPilot overlap is closer than the previous document's competitive table implied.** Section 5's distinction (provisioning vs. contention-resolution) is real and defensible, but it's a distinction Loom will have to keep earning through actual product behavior, not just messaging — if Loom's scheduler ends up doing more provisioning-flavored work over time (renting spot capacity, multi-cloud arbitrage) the line blurs and the differentiation weakens. Resist that scope creep specifically.
- **HAMi-core dependency risk.** It's a third-party, community-maintained interception library reverse-engineering undocumented CUDA/NVML internals across driver versions (its own docs describe active work on cross-version compatibility). This is a real, ongoing maintenance surface Loom would inherit — worth monitoring the project's own compatibility-tracking work rather than treating the integration as "solved and done" after the initial spike.
- **Reach.** The people with this exact problem aren't reading CNCF landscape pages — they're coordinating GPU access over Slack and don't know a lighter tool than Kubernetes or Slurm exists for it. Distribution work (writing about the actual problem, showing up in the same communities dstack grew from) matters as much as the code.
- **The "not big enough to be a company" risk remains honest and unchanged from the prior analysis** — this is a real, sustainable, indie-scale opportunity, not an obviously venture-scale one. That's fine as long as it's the outcome being deliberately optimized for, not discovered disappointingly two years in.

---

## 11. Final Recommendation

Keep the roadmap's build order exactly as it is. Make the five changes in Section 7 — the HAMi-core integration in particular is worth doing early, since it removes real technical risk and upgrades the honest isolation story from "soft multi-tenancy, sorry" to "real hard isolation, verified." Adopt the positioning in Section 2 publicly, by name, against the specific projects in Section 4's table, rather than staying vague about what Loom is and isn't. And treat Section 9 as part of the roadmap, not an afterthought to it — the first real conversation with someone outside this project who has the Section 3 problem is worth more than any further round of competitive research, including this one.
