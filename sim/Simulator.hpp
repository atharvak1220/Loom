#ifndef LOOM_SIM_SIMULATOR_HPP
#define LOOM_SIM_SIMULATOR_HPP

#include "TraceLoader.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace loom::sim
{

class SimClock
{
  public:
    explicit SimClock(std::uint64_t initial_time = 0) noexcept;

    [[nodiscard]] std::uint64_t Now() const noexcept;
    void AdvanceTo(std::uint64_t time);

  private:
    std::uint64_t now_;
};

class GpuModel
{
  public:
    explicit GpuModel(std::uint32_t gpu_count);

    [[nodiscard]] std::uint32_t CapacityHundredths() const noexcept;
    [[nodiscard]] std::uint32_t AvailableHundredths() const noexcept;
    [[nodiscard]] bool CanAllocateHundredths(std::uint32_t gpu_hundredths) const noexcept;
    void AllocateHundredths(std::uint32_t gpu_hundredths);
    void ReleaseHundredths(std::uint32_t gpu_hundredths);

  private:
    std::uint32_t capacity_hundredths_;
    std::uint32_t available_hundredths_;
};

enum class SchedulingPolicy
{
    Fcfs,
    Sjf,
    WeightedFair,
};

[[nodiscard]] std::string_view PolicyName(SchedulingPolicy policy) noexcept;

struct JobResult
{
    std::string job_id;
    std::uint64_t submit_time_seconds;
    std::uint64_t start_time_seconds;
    std::uint64_t finish_time_seconds;
    std::uint64_t wait_time_seconds;
    std::uint64_t turnaround_time_seconds;
    std::uint32_t gpu_request_hundredths;
};

struct SimulationResult
{
    SchedulingPolicy policy;
    std::vector<JobResult> jobs;
    double average_wait_seconds = 0.0;
    double average_turnaround_seconds = 0.0;
    std::uint64_t makespan_seconds = 0;
    double gpu_utilization_percent = 0.0;
};

// Simulates non-preemptive jobs. WeightedFair uses weighted shortest
// normalized GPU service (duration * requested GPUs / weight); it is a
// dispatch heuristic, not a continuous fair-share guarantee.
[[nodiscard]] SimulationResult RunSimulation(const std::vector<TraceJob> &jobs,
                                             std::uint32_t gpu_capacity, SchedulingPolicy policy);

// Policy comparisons retain aggregate metrics only; per-job details are omitted
// to avoid duplicating large traces when comparing several policies.
[[nodiscard]] std::vector<SimulationResult> ComparePolicies(const std::vector<TraceJob> &jobs,
                                                            std::uint32_t gpu_capacity);

} // namespace loom::sim

#endif // LOOM_SIM_SIMULATOR_HPP
