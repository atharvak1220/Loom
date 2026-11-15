# Phase 0 Simulator Benchmark

Date: 2026-11-15

## Purpose and limits

This microbenchmark measures simulator policy execution, not production GPU
performance. It uses a deterministic synthetic workload to make policy runtime
repeatable. A separate comparison below runs the policies on the full public
Alibaba trace. The trace itself is not checked into this repository.

## Environment

- Hardware: AMD Ryzen 3 2200G with Radeon Vega Graphics, 4 logical CPUs
- OS/kernel: Linux x86_64, kernel 7.3.3-1-cachyos
- Compiler: GCC 16.2.1
- Build: CMake Release
- Workload: 256 jobs; submit times `index / 4`, durations `20 + (index * 13) % 180` seconds, GPU requests 1–4, weights 1–3; simulated GPU capacity 8
- Command: `./build-release/loom-bench --benchmark_filter='BM_Simulator.*' --benchmark_min_time=0.5s --benchmark_repetitions=7 --benchmark_report_aggregates_only=true`
- Note: CPU frequency scaling was enabled during measurement.

## Results

| Policy | Mean CPU time per simulation | Median CPU time | Coefficient of variation |
|---|---:|---:|---:|
| FCFS | 35.595 µs | 35.135 µs | 3.69% |
| SJF | 37.896 µs | 37.903 µs | 0.16% |
| Weighted fair | 52.223 µs | 52.209 µs | 0.08% |

The timings characterize this synthetic microbenchmark only. The extra
ordering work costs more than FCFS on this workload; this does not imply that
FCFS has better scheduling outcomes.

## Public trace comparison

- Source: [Alibaba `cluster-trace-v2026-spot-gpu/job_info_df.csv`](https://raw.githubusercontent.com/alibaba/clusterdata/master/cluster-trace-v2026-spot-gpu/job_info_df.csv)
- Downloaded 2026-11-15; SHA-256: `113ccee4c28f5c3bbaaca974cd164b9280b7d4c39e53b745443b28eea05e03dd`
- Jobs parsed and simulated: 466,867
- Simulated GPU capacity: 8 whole GPUs; fractional trace requests represented in hundredths
- Command: `./build-release/loom-sim /tmp/opencode/job_info_df.csv --gpus 8`

| Policy | Average wait (s) | Average turnaround (s) | Makespan (s) | GPU utilization |
|---|---:|---:|---:|---:|
| FCFS | 7,260,283,114.17 | 7,260,468,505.81 | 13,486,957,548 | 99.97% |
| SJF | 2,507,707,152.62 | 2,507,892,544.25 | 13,495,906,511 | 99.90% |
| Weighted fair | 2,509,714,677.57 | 2,509,900,069.21 | 13,494,442,072 | 99.92% |

These are simulator outputs for this trace and capacity, not claims about
hardware utilization. The synthetic microbenchmark and trace comparison answer
different questions and should not be conflated.

## Aggregate-only comparison memory check

The CLI only reports aggregate metrics, so `ComparePolicies` now skips
per-job `JobResult` allocation and job-ID copies. `RunSimulation` still returns
full per-job details. Before/after runs used the same Release executable setup,
466,867-job CSV, and eight-GPU capacity:

| Version | Elapsed wall time | Peak RSS | Aggregate metrics |
|---|---:|---:|---|
| Before change | 1.920 s | 287,204 KiB | As listed above |
| Aggregate-only comparison | 1.934 s | 69,080 KiB | Identical to values above |

Peak RSS fell by about 76%; elapsed time was effectively unchanged (one run
each, so the 14 ms difference is not evidence of a runtime regression). The
regression test compares all summary fields against detailed runs for all three
policies and verifies comparison results have no per-job entries.
