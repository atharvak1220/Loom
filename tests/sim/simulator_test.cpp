#include "Simulator.hpp"

#include <limits>
#include <stdexcept>
#include <vector>

#include <gtest/gtest.h>

namespace
{

constexpr std::uint32_t kThreeGpuHundredths = 3 * loom::sim::kGpuRequestUnitsPerGpu;

loom::sim::TraceJob Job(const char *job_id, std::uint64_t submit, std::uint64_t duration,
                        std::uint32_t gpus = 1, std::uint32_t weight = 1)
{
    return {
        .job_id = job_id,
        .submit_time_seconds = submit,
        .duration_seconds = duration,
        .gpu_request_hundredths = gpus * loom::sim::kGpuRequestUnitsPerGpu,
        .worker_count = 1,
        .weight = weight,
    };
}

void ExpectSameSummary(const loom::sim::SimulationResult &summary,
                       const loom::sim::SimulationResult &detailed)
{
    EXPECT_DOUBLE_EQ(summary.average_wait_seconds, detailed.average_wait_seconds);
    EXPECT_DOUBLE_EQ(summary.average_turnaround_seconds, detailed.average_turnaround_seconds);
    EXPECT_EQ(summary.makespan_seconds, detailed.makespan_seconds);
    EXPECT_DOUBLE_EQ(summary.gpu_utilization_percent, detailed.gpu_utilization_percent);
}

TEST(SimClockTest, AdvancesAndRejectsTimeTravel)
{
    loom::sim::SimClock clock(4);

    constexpr std::uint64_t kAdvanceTime = 9;
    clock.AdvanceTo(kAdvanceTime);

    EXPECT_EQ(clock.Now(), 9U);
    EXPECT_THROW(clock.AdvanceTo(8), std::invalid_argument);
}

TEST(GpuModelTest, TracksCapacityAndRejectsInvalidAllocations)
{
    loom::sim::GpuModel gpu(4);

    EXPECT_TRUE(gpu.CanAllocateHundredths(kThreeGpuHundredths));
    gpu.AllocateHundredths(kThreeGpuHundredths);
    EXPECT_EQ(gpu.AvailableHundredths(), 100U);
    EXPECT_FALSE(gpu.CanAllocateHundredths(200));
    EXPECT_THROW(gpu.AllocateHundredths(200), std::invalid_argument);
    gpu.ReleaseHundredths(kThreeGpuHundredths);
    EXPECT_EQ(gpu.AvailableHundredths(), 400U);
    EXPECT_THROW(gpu.ReleaseHundredths(1), std::invalid_argument);
}

TEST(GpuModelTest, RejectsZeroCapacity)
{
    EXPECT_THROW(loom::sim::GpuModel(0), std::invalid_argument);
}

TEST(SimulatorTest, RunsReadyJobsConcurrentlyAndReportsUtilization)
{
    const std::vector jobs{Job("a", 0, 10), Job("b", 0, 10)};

    const auto result = loom::sim::RunSimulation(jobs, 2, loom::sim::SchedulingPolicy::Fcfs);

    ASSERT_EQ(result.jobs.size(), 2U);
    EXPECT_EQ(result.jobs[0].start_time_seconds, 0U);
    EXPECT_EQ(result.jobs[1].start_time_seconds, 0U);
    EXPECT_EQ(result.makespan_seconds, 10U);
    EXPECT_DOUBLE_EQ(result.average_wait_seconds, 0.0);
    EXPECT_DOUBLE_EQ(result.average_turnaround_seconds, 10.0);
    EXPECT_DOUBLE_EQ(result.gpu_utilization_percent, 100.0);
}

TEST(SimulatorTest, SchedulesFractionalGpuRequestsWithinCapacity)
{
    const std::vector jobs{
        loom::sim::TraceJob{
            .job_id = "half-a",
            .submit_time_seconds = 0,
            .duration_seconds = 10,
            .gpu_request_hundredths = 50,
            .worker_count = 1,
            .weight = 1,
        },
        loom::sim::TraceJob{
            .job_id = "half-b",
            .submit_time_seconds = 0,
            .duration_seconds = 10,
            .gpu_request_hundredths = 50,
            .worker_count = 1,
            .weight = 1,
        },
    };

    const auto result = loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Fcfs);

    EXPECT_EQ(result.jobs[0].start_time_seconds, 0U);
    EXPECT_EQ(result.jobs[1].start_time_seconds, 0U);
    EXPECT_DOUBLE_EQ(result.gpu_utilization_percent, 100.0);
}

TEST(SimulatorTest, FcfsUsesSubmissionTimeRatherThanInputOrder)
{
    const std::vector jobs{Job("later", 3, 2), Job("earlier", 0, 5)};

    const auto result = loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Fcfs);

    EXPECT_EQ(result.jobs[1].start_time_seconds, 0U);
    EXPECT_EQ(result.jobs[0].start_time_seconds, 5U);
}

TEST(SimulatorTest, SjfReducesWaitingTimeForShortReadyJob)
{
    const std::vector jobs{Job("long", 0, 10), Job("short", 0, 2)};

    const auto fcfs = loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Fcfs);
    const auto sjf = loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Sjf);

    EXPECT_EQ(fcfs.jobs[1].start_time_seconds, 10U);
    EXPECT_EQ(sjf.jobs[1].start_time_seconds, 0U);
    EXPECT_LT(sjf.average_wait_seconds, fcfs.average_wait_seconds);
}

TEST(SimulatorTest, WeightedFairUsesExplicitWeightAndGpuService)
{
    const std::vector jobs{Job("high-weight-long", 0, 10, 1, 10), Job("low-weight-short", 0, 2)};

    const auto result =
        loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::WeightedFair);

    EXPECT_EQ(result.jobs[0].start_time_seconds, 0U);
    EXPECT_EQ(result.jobs[1].start_time_seconds, 10U);
}

TEST(SimulatorTest, SkipsIneligibleOlderJobIfYoungerJobFitsAvailableCapacity)
{
    const std::vector jobs{
        Job("blocker", 0, 2),
        Job("older-needs-two", 1, 5, 2),
        Job("younger-needs-one", 1, 2),
    };

    const auto result = loom::sim::RunSimulation(jobs, 2, loom::sim::SchedulingPolicy::Fcfs);

    EXPECT_EQ(result.jobs[2].start_time_seconds, 1U);
    EXPECT_EQ(result.jobs[1].start_time_seconds, 3U);
}

TEST(SimulatorTest, RejectsJobLargerThanGpuCapacity)
{
    const std::vector jobs{Job("too-large", 0, 5, 2)};

    EXPECT_THROW(
        static_cast<void>(loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Fcfs)),
        std::invalid_argument);
}

TEST(SimulatorTest, RejectsFinishTimeOverflow)
{
    const std::vector jobs{Job("overflow", std::numeric_limits<std::uint64_t>::max(), 1)};

    EXPECT_THROW(
        static_cast<void>(loom::sim::RunSimulation(jobs, 1, loom::sim::SchedulingPolicy::Fcfs)),
        std::overflow_error);
}

TEST(SimulatorTest, EmptyTraceProducesEmptyReport)
{
    const auto result = loom::sim::RunSimulation({}, 1, loom::sim::SchedulingPolicy::WeightedFair);

    EXPECT_TRUE(result.jobs.empty());
    EXPECT_EQ(result.makespan_seconds, 0U);
    EXPECT_DOUBLE_EQ(result.gpu_utilization_percent, 0.0);
}

TEST(SimulatorTest, ComparePoliciesReturnsAllInitialPolicies)
{
    const std::vector jobs{Job("long", 0, 10), Job("short", 1, 2), Job("also-ready", 0, 5)};
    const auto results = loom::sim::ComparePolicies(jobs, 2);

    ASSERT_EQ(results.size(), 3U);
    const std::vector policies{
        loom::sim::SchedulingPolicy::Fcfs,
        loom::sim::SchedulingPolicy::Sjf,
        loom::sim::SchedulingPolicy::WeightedFair,
    };
    for (std::size_t index = 0; index < policies.size(); ++index)
    {
        const auto detailed = loom::sim::RunSimulation(jobs, 2, policies[index]);

        EXPECT_EQ(results[index].policy, policies[index]);
        EXPECT_TRUE(results[index].jobs.empty());
        EXPECT_EQ(detailed.jobs.size(), jobs.size());
        ExpectSameSummary(results[index], detailed);
    }
}

} // namespace
