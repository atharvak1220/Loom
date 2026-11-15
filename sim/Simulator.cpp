#include "Simulator.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <string>
#include <utility>

namespace loom::sim
{

SimClock::SimClock(std::uint64_t initial_time) noexcept : now_(initial_time) {}

std::uint64_t SimClock::Now() const noexcept { return now_; }

void SimClock::AdvanceTo(std::uint64_t time)
{
    if (time < now_)
    {
        throw std::invalid_argument("simulation clock cannot move backwards");
    }
    now_ = time;
}

GpuModel::GpuModel(std::uint32_t gpu_count) : capacity_hundredths_(0), available_hundredths_(0)
{
    if (gpu_count == 0)
    {
        throw std::invalid_argument("GPU capacity must be greater than zero");
    }
    if (gpu_count > std::numeric_limits<std::uint32_t>::max() / kGpuRequestUnitsPerGpu)
    {
        throw std::invalid_argument("GPU capacity exceeds the supported range");
    }
    capacity_hundredths_ = gpu_count * kGpuRequestUnitsPerGpu;
    available_hundredths_ = capacity_hundredths_;
}

std::uint32_t GpuModel::CapacityHundredths() const noexcept { return capacity_hundredths_; }

std::uint32_t GpuModel::AvailableHundredths() const noexcept { return available_hundredths_; }

bool GpuModel::CanAllocateHundredths(std::uint32_t gpu_hundredths) const noexcept
{
    return gpu_hundredths > 0 && gpu_hundredths <= available_hundredths_;
}

void GpuModel::AllocateHundredths(std::uint32_t gpu_hundredths)
{
    if (!CanAllocateHundredths(gpu_hundredths))
    {
        throw std::invalid_argument("requested GPU allocation exceeds available capacity");
    }
    available_hundredths_ -= gpu_hundredths;
}

void GpuModel::ReleaseHundredths(std::uint32_t gpu_hundredths)
{
    if (gpu_hundredths == 0 || gpu_hundredths > capacity_hundredths_ - available_hundredths_)
    {
        throw std::invalid_argument("GPU release exceeds currently allocated capacity");
    }
    available_hundredths_ += gpu_hundredths;
}

std::string_view PolicyName(SchedulingPolicy policy) noexcept
{
    switch (policy)
    {
    case SchedulingPolicy::Fcfs:
        return "FCFS";
    case SchedulingPolicy::Sjf:
        return "SJF";
    case SchedulingPolicy::WeightedFair:
        return "Weighted fair";
    }
    return "Unknown";
}

namespace
{

constexpr long double kPercentScale = 100.0L;

struct RuntimeJob
{
    std::uint64_t start_time = 0;
};

struct CompletionEvent
{
    std::uint64_t finish_time;
    std::size_t job_index;
};

struct CompletionLater
{
    bool operator()(const CompletionEvent &left, const CompletionEvent &right) const noexcept
    {
        if (left.finish_time != right.finish_time)
        {
            return left.finish_time > right.finish_time;
        }
        return left.job_index > right.job_index;
    }
};

struct SimulationTotals
{
    std::size_t completed_count = 0;
    long double total_wait = 0.0L;
    long double total_turnaround = 0.0L;
    long double allocated_gpu_seconds = 0.0L;
};

bool EarlierByPolicy(const TraceJob &left, std::size_t left_index, const TraceJob &right,
                     std::size_t right_index, SchedulingPolicy policy)
{
    switch (policy)
    {
    case SchedulingPolicy::Fcfs:
        if (left.submit_time_seconds != right.submit_time_seconds)
        {
            return left.submit_time_seconds < right.submit_time_seconds;
        }
        break;
    case SchedulingPolicy::Sjf:
        if (left.duration_seconds != right.duration_seconds)
        {
            return left.duration_seconds < right.duration_seconds;
        }
        if (left.submit_time_seconds != right.submit_time_seconds)
        {
            return left.submit_time_seconds < right.submit_time_seconds;
        }
        break;
    case SchedulingPolicy::WeightedFair:
    {
        const long double left_service = static_cast<long double>(left.duration_seconds) *
                                         static_cast<long double>(left.gpu_request_hundredths) /
                                         static_cast<long double>(left.weight);
        const long double right_service = static_cast<long double>(right.duration_seconds) *
                                          static_cast<long double>(right.gpu_request_hundredths) /
                                          static_cast<long double>(right.weight);
        if (left_service != right_service)
        {
            return left_service < right_service;
        }
        if (left.submit_time_seconds != right.submit_time_seconds)
        {
            return left.submit_time_seconds < right.submit_time_seconds;
        }
        break;
    }
    }
    return left_index < right_index;
}

struct JobPriority
{
    const std::vector<TraceJob> *jobs;
    SchedulingPolicy policy;

    bool operator()(std::size_t left_index, std::size_t right_index) const
    {
        return left_index != right_index &&
               !EarlierByPolicy((*jobs)[left_index], left_index, (*jobs)[right_index], right_index,
                                policy);
    }
};

using ReadyQueue = std::priority_queue<std::size_t, std::vector<std::size_t>, JobPriority>;
using ReadyQueues = std::map<std::uint32_t, ReadyQueue>;
using CompletionQueue =
    std::priority_queue<CompletionEvent, std::vector<CompletionEvent>, CompletionLater>;

std::uint64_t ValidateJobs(const std::vector<TraceJob> &jobs, const GpuModel &gpu)
{
    std::uint64_t first_submit_time = std::numeric_limits<std::uint64_t>::max();
    for (const TraceJob &job : jobs)
    {
        if (job.duration_seconds == 0 || job.gpu_request_hundredths == 0 || job.weight == 0)
        {
            throw std::invalid_argument(
                "jobs must have positive duration, GPU request, and weight");
        }
        if (job.gpu_request_hundredths > gpu.CapacityHundredths())
        {
            throw std::invalid_argument("job '" + job.job_id +
                                        "' requests more GPUs than capacity");
        }
        if (job.submit_time_seconds >
            std::numeric_limits<std::uint64_t>::max() - job.duration_seconds)
        {
            throw std::overflow_error("job finish time overflows simulation clock");
        }
        first_submit_time = std::min(first_submit_time, job.submit_time_seconds);
    }
    return first_submit_time;
}

void AddArrivals(const std::vector<TraceJob> &jobs, const std::vector<std::size_t> &arrival_order,
                 std::size_t &next_arrival, std::uint64_t now, SchedulingPolicy policy,
                 ReadyQueues &ready_queues)
{
    while (next_arrival < arrival_order.size() &&
           jobs[arrival_order[next_arrival]].submit_time_seconds <= now)
    {
        const std::size_t index = arrival_order[next_arrival++];
        const std::uint32_t request = jobs[index].gpu_request_hundredths;
        auto [queue, inserted] =
            ready_queues.try_emplace(request, JobPriority{.jobs = &jobs, .policy = policy});
        static_cast<void>(inserted);
        queue->second.push(index);
    }
}

void CompleteFinishedJobs(const std::vector<TraceJob> &jobs, std::vector<RuntimeJob> &runtime,
                          std::uint64_t now, GpuModel &gpu, SimulationResult &result,
                          CompletionQueue &completions, SimulationTotals &totals,
                          bool collect_job_details)
{
    while (!completions.empty() && completions.top().finish_time <= now)
    {
        const CompletionEvent event = completions.top();
        completions.pop();
        const TraceJob &job = jobs[event.job_index];
        gpu.ReleaseHundredths(job.gpu_request_hundredths);
        ++totals.completed_count;

        const std::uint64_t turnaround = event.finish_time - job.submit_time_seconds;
        const std::uint64_t wait = runtime[event.job_index].start_time - job.submit_time_seconds;
        if (collect_job_details)
        {
            result.jobs[event.job_index] = JobResult{
                .job_id = job.job_id,
                .submit_time_seconds = job.submit_time_seconds,
                .start_time_seconds = runtime[event.job_index].start_time,
                .finish_time_seconds = event.finish_time,
                .wait_time_seconds = wait,
                .turnaround_time_seconds = turnaround,
                .gpu_request_hundredths = job.gpu_request_hundredths,
            };
        }
        totals.total_wait += static_cast<long double>(wait);
        totals.total_turnaround += static_cast<long double>(turnaround);
        totals.allocated_gpu_seconds += static_cast<long double>(job.gpu_request_hundredths) *
                                        static_cast<long double>(job.duration_seconds);
    }
}

std::size_t SelectReadyJob(const std::vector<TraceJob> &jobs, const ReadyQueues &ready_queues,
                           const GpuModel &gpu, SchedulingPolicy policy)
{
    std::size_t selected = jobs.size();
    for (const auto &[request, queue] : ready_queues)
    {
        if (request > gpu.AvailableHundredths() || queue.empty())
        {
            continue;
        }
        const std::size_t candidate = queue.top();
        if (selected == jobs.size() ||
            EarlierByPolicy(jobs[candidate], candidate, jobs[selected], selected, policy))
        {
            selected = candidate;
        }
    }
    return selected;
}

void DispatchReadyJobs(const std::vector<TraceJob> &jobs, std::vector<RuntimeJob> &runtime,
                       SimClock &clock, GpuModel &gpu, SchedulingPolicy policy,
                       ReadyQueues &ready_queues, CompletionQueue &completions)
{
    while (gpu.AvailableHundredths() > 0)
    {
        const std::size_t selected = SelectReadyJob(jobs, ready_queues, gpu, policy);
        if (selected == jobs.size())
        {
            return;
        }
        const TraceJob &job = jobs[selected];
        if (clock.Now() > std::numeric_limits<std::uint64_t>::max() - job.duration_seconds)
        {
            throw std::overflow_error("job finish time overflows simulation clock");
        }
        ready_queues.at(job.gpu_request_hundredths).pop();
        gpu.AllocateHundredths(job.gpu_request_hundredths);
        runtime[selected].start_time = clock.Now();
        completions.push(CompletionEvent{
            .finish_time = clock.Now() + job.duration_seconds,
            .job_index = selected,
        });
    }
}

std::uint64_t FindNextEvent(const std::vector<TraceJob> &jobs,
                            const std::vector<std::size_t> &arrival_order, std::size_t next_arrival,
                            const CompletionQueue &completions)
{
    std::uint64_t next_event = std::numeric_limits<std::uint64_t>::max();
    if (!completions.empty())
    {
        next_event = completions.top().finish_time;
    }
    if (next_arrival < arrival_order.size())
    {
        next_event = std::min(next_event, jobs[arrival_order[next_arrival]].submit_time_seconds);
    }
    if (next_event == std::numeric_limits<std::uint64_t>::max())
    {
        throw std::logic_error("simulation has unfinished jobs but no future event");
    }
    return next_event;
}

} // namespace

static SimulationResult RunSimulationImpl(const std::vector<TraceJob> &jobs,
                                          std::uint32_t gpu_capacity, SchedulingPolicy policy,
                                          bool collect_job_details)
{
    GpuModel gpu(gpu_capacity);
    SimulationResult result{.policy = policy, .jobs = {}};
    if (jobs.empty())
    {
        return result;
    }

    const std::uint64_t first_submit_time = ValidateJobs(jobs, gpu);

    SimClock clock(first_submit_time);
    std::vector<RuntimeJob> runtime(jobs.size());
    std::vector<std::size_t> arrival_order(jobs.size());
    std::iota(arrival_order.begin(), arrival_order.end(), 0);
    std::ranges::sort(arrival_order,
                      [&jobs](std::size_t left, std::size_t right)
                      {
                          if (jobs[left].submit_time_seconds != jobs[right].submit_time_seconds)
                          {
                              return jobs[left].submit_time_seconds <
                                     jobs[right].submit_time_seconds;
                          }
                          return left < right;
                      });
    if (collect_job_details)
    {
        result.jobs.resize(jobs.size());
    }
    SimulationTotals totals;
    ReadyQueues ready_queues;
    CompletionQueue completions;
    std::size_t next_arrival = 0;

    while (totals.completed_count < jobs.size())
    {
        CompleteFinishedJobs(jobs, runtime, clock.Now(), gpu, result, completions, totals,
                             collect_job_details);
        AddArrivals(jobs, arrival_order, next_arrival, clock.Now(), policy, ready_queues);
        DispatchReadyJobs(jobs, runtime, clock, gpu, policy, ready_queues, completions);

        if (totals.completed_count == jobs.size())
        {
            break;
        }

        clock.AdvanceTo(FindNextEvent(jobs, arrival_order, next_arrival, completions));
    }

    result.makespan_seconds = clock.Now() - first_submit_time;
    const auto job_count = static_cast<long double>(jobs.size());
    result.average_wait_seconds = static_cast<double>(totals.total_wait / job_count);
    result.average_turnaround_seconds = static_cast<double>(totals.total_turnaround / job_count);
    if (result.makespan_seconds != 0)
    {
        const long double available_gpu_seconds =
            static_cast<long double>(gpu.CapacityHundredths()) *
            static_cast<long double>(result.makespan_seconds);
        result.gpu_utilization_percent = static_cast<double>(
            kPercentScale * totals.allocated_gpu_seconds / available_gpu_seconds);
    }
    return result;
}

SimulationResult RunSimulation(const std::vector<TraceJob> &jobs, std::uint32_t gpu_capacity,
                               SchedulingPolicy policy)
{
    return RunSimulationImpl(jobs, gpu_capacity, policy, true);
}

std::vector<SimulationResult> ComparePolicies(const std::vector<TraceJob> &jobs,
                                              std::uint32_t gpu_capacity)
{
    return {
        RunSimulationImpl(jobs, gpu_capacity, SchedulingPolicy::Fcfs, false),
        RunSimulationImpl(jobs, gpu_capacity, SchedulingPolicy::Sjf, false),
        RunSimulationImpl(jobs, gpu_capacity, SchedulingPolicy::WeightedFair, false),
    };
}

} // namespace loom::sim
