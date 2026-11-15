#include "Simulator.hpp"

#include <benchmark/benchmark.h>

#include <cstdint>
#include <string>
#include <vector>

namespace
{

constexpr std::uint32_t kWorkloadSize = 256;
constexpr std::uint64_t kBaseDurationSeconds = 20;
constexpr std::uint32_t kDurationStride = 13;
constexpr std::uint32_t kDurationRange = 180;
constexpr std::uint32_t kGpuRequestRange = 4;
constexpr std::uint32_t kWeightRange = 3;
constexpr std::uint32_t kSimulatorGpuCapacity = 8;

const std::vector<loom::sim::TraceJob> &Workload()
{
    static const std::vector<loom::sim::TraceJob> jobs = []
    {
        std::vector<loom::sim::TraceJob> generated;
        generated.reserve(kWorkloadSize);
        for (std::uint32_t index = 0; index < kWorkloadSize; ++index)
        {
            generated.push_back(loom::sim::TraceJob{
                .job_id = "job-" + std::to_string(index),
                .submit_time_seconds = index / 4,
                .duration_seconds =
                    kBaseDurationSeconds + ((index * kDurationStride) % kDurationRange),
                .gpu_request_hundredths =
                    (1 + (index % kGpuRequestRange)) * loom::sim::kGpuRequestUnitsPerGpu,
                .worker_count = 1,
                .weight = 1 + (index % kWeightRange),
            });
        }
        return generated;
    }();
    return jobs;
}

void BenchmarkPolicy(benchmark::State &state, loom::sim::SchedulingPolicy policy)
{
    const auto &jobs = Workload();
    for (auto state_iteration : state)
    {
        static_cast<void>(state_iteration);
        const auto result = loom::sim::RunSimulation(jobs, kSimulatorGpuCapacity, policy);
        benchmark::DoNotOptimize(result.jobs.data());
        benchmark::ClobberMemory();
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(jobs.size()));
}

void BM_SimulatorFCFS(benchmark::State &state)
{
    BenchmarkPolicy(state, loom::sim::SchedulingPolicy::Fcfs);
}

void BM_SimulatorSJF(benchmark::State &state)
{
    BenchmarkPolicy(state, loom::sim::SchedulingPolicy::Sjf);
}

void BM_SimulatorWeightedFair(benchmark::State &state)
{
    BenchmarkPolicy(state, loom::sim::SchedulingPolicy::WeightedFair);
}

BENCHMARK(BM_SimulatorFCFS);         // NOLINT: Google Benchmark registration macro.
BENCHMARK(BM_SimulatorSJF);          // NOLINT: Google Benchmark registration macro.
BENCHMARK(BM_SimulatorWeightedFair); // NOLINT: Google Benchmark registration macro.

} // namespace
