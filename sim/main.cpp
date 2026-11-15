#include "Simulator.hpp"
#include "TraceLoader.hpp"

#include <charconv>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

namespace
{

constexpr int kPolicyColumnWidth = 18;
constexpr int kWaitColumnWidth = 16;
constexpr int kTurnaroundColumnWidth = 22;
constexpr int kMakespanColumnWidth = 14;
constexpr int kUtilizationColumnWidth = 14;

} // namespace

int main(int argc, char *argv[])
{
    if (argc != 4 || std::string_view(argv[2]) != "--gpus")
    {
        std::cerr << "Usage: loom-sim <job_info_df.csv> --gpus <count>\n";
        return 2;
    }

    const std::string inputPath = argv[1];
    std::uint32_t gpuCount = 0;
    const std::string_view gpuArgument(argv[3]);
    const auto [end, error] =
        std::from_chars(gpuArgument.data(), gpuArgument.data() + gpuArgument.size(), gpuCount);
    if (gpuArgument.empty() || error != std::errc{} ||
        end != gpuArgument.data() + gpuArgument.size() || gpuCount == 0)
    {
        std::cerr << "loom-sim: GPU count must be a positive unsigned integer\n";
        return 2;
    }

    std::ifstream input(inputPath);
    if (!input)
    {
        std::cerr << "loom-sim: cannot open trace file '" << inputPath << "'\n";
        return 1;
    }

    try
    {
        const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);
        const auto results = loom::sim::ComparePolicies(jobs, gpuCount);
        std::cout << "Loaded " << jobs.size()
                  << " jobs from Alibaba Spot GPU trace; GPU capacity: " << gpuCount << "\n";
        std::cout << std::left << std::setw(kPolicyColumnWidth) << "Policy" << std::right
                  << std::setw(kWaitColumnWidth) << "Avg wait (s)"
                  << std::setw(kTurnaroundColumnWidth) << "Avg turnaround (s)"
                  << std::setw(kMakespanColumnWidth) << "Makespan (s)"
                  << std::setw(kUtilizationColumnWidth) << "GPU util (%)" << '\n';
        for (const auto &result : results)
        {
            std::cout << std::left << std::setw(kPolicyColumnWidth)
                      << loom::sim::PolicyName(result.policy) << std::right << std::fixed
                      << std::setprecision(2) << std::setw(kWaitColumnWidth)
                      << result.average_wait_seconds << std::setw(kTurnaroundColumnWidth)
                      << result.average_turnaround_seconds << std::setw(kMakespanColumnWidth)
                      << result.makespan_seconds << std::setw(kUtilizationColumnWidth)
                      << result.gpu_utilization_percent << '\n';
        }
    }
    catch (const loom::sim::TraceParseError &error)
    {
        std::cerr << "loom-sim: " << error.what() << '\n';
        return 1;
    }
    catch (const std::exception &error)
    {
        std::cerr << "loom-sim: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
