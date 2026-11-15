#ifndef LOOM_SIM_TRACELOADER_HPP
#define LOOM_SIM_TRACELOADER_HPP

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

namespace loom::sim
{

inline constexpr std::uint32_t kGpuRequestUnitsPerGpu = 100;

struct TraceJob
{
    std::string job_id;
    std::uint64_t submit_time_seconds;
    std::uint64_t duration_seconds;
    std::uint32_t gpu_request_hundredths;
    std::uint32_t worker_count;
    std::uint32_t weight = 1;
};

class TraceParseError : public std::runtime_error
{
  public:
    TraceParseError(std::size_t line, const std::string &message);

    [[nodiscard]] std::size_t line() const noexcept;

  private:
    std::size_t line_;
};

// Loads Alibaba's public Spot GPU job_info_df.csv schema. Required columns are
// selected by name, so the file may contain additional or reordered columns.
std::vector<TraceJob> LoadAlibabaSpotTrace(std::istream &input);

} // namespace loom::sim

#endif // LOOM_SIM_TRACELOADER_HPP
