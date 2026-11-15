#include "TraceLoader.hpp"

#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

namespace
{

constexpr std::uint32_t kOneGpuHundredths = loom::sim::kGpuRequestUnitsPerGpu;

constexpr std::string_view kAlibabaSample = "job_name,organization,gpu_model,cpu_request,gpu_"
                                            "request,worker_num,submit_time,duration,job_type\n"
                                            "239255,13,A10,20.0,1.0,1,0.0,2764799.0,HP\n"
                                            "253689,13,A10,8.0,1.0,1,0.0,15897599.0,HP\n";

constexpr std::uint64_t kFirstSampleDurationSeconds = 2764799;
constexpr std::uint64_t kSecondSampleDurationSeconds = 15897599;

struct ExpectedJob
{
    std::string_view id;
    std::uint64_t submit_time_seconds;
    std::uint64_t duration_seconds;
    std::uint32_t gpu_request_hundredths;
    std::uint32_t worker_count;
};

void ExpectJob(const loom::sim::TraceJob &job, const ExpectedJob &expected)
{
    EXPECT_EQ(job.job_id, expected.id);
    EXPECT_EQ(job.submit_time_seconds, expected.submit_time_seconds);
    EXPECT_EQ(job.duration_seconds, expected.duration_seconds);
    EXPECT_EQ(job.gpu_request_hundredths, expected.gpu_request_hundredths);
    EXPECT_EQ(job.worker_count, expected.worker_count);
}

std::optional<loom::sim::TraceParseError> GetParseError(std::string_view csv)
{
    std::istringstream input{std::string(csv)};
    try
    {
        static_cast<void>(loom::sim::LoadAlibabaSpotTrace(input));
    }
    catch (const loom::sim::TraceParseError &error)
    {
        return error;
    }
    return std::nullopt;
}

TEST(TraceLoaderTest, LoadsAlibabaPublicSpotTraceSample)
{
    std::istringstream input{std::string(kAlibabaSample)};

    const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);

    ASSERT_EQ(jobs.size(), 2U);
    ExpectJob(jobs[0], {
                           .id = "239255",
                           .submit_time_seconds = 0,
                           .duration_seconds = kFirstSampleDurationSeconds,
                           .gpu_request_hundredths = kOneGpuHundredths,
                           .worker_count = 1,
                       });
    ExpectJob(jobs[1], {
                           .id = "253689",
                           .submit_time_seconds = 0,
                           .duration_seconds = kSecondSampleDurationSeconds,
                           .gpu_request_hundredths = kOneGpuHundredths,
                           .worker_count = 1,
                       });
}

TEST(TraceLoaderTest, ResolvesRequiredColumnsByNameAndKeepsGpuAndWorkerCountsSeparate)
{
    std::istringstream input("duration,worker_num,job_name,submit_time,gpu_request,job_type\n"
                             "30,16,job-1,12,2,\"training, \"\"multi-node\"\"\"\n");

    const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);

    ASSERT_EQ(jobs.size(), 1U);
    EXPECT_EQ(jobs[0].job_id, "job-1");
    EXPECT_EQ(jobs[0].submit_time_seconds, 12U);
    EXPECT_EQ(jobs[0].duration_seconds, 30U);
    EXPECT_EQ(jobs[0].gpu_request_hundredths, 200U);
    EXPECT_EQ(jobs[0].worker_count, 16U);
}

TEST(TraceLoaderTest, OptionalWeightColumnDefaultsToOneAndLoadsExplicitWeight)
{
    std::istringstream input("job_name,gpu_request,worker_num,submit_time,duration,weight\n"
                             "job-1,1,1,0,5,4\n");

    const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);

    ASSERT_EQ(jobs.size(), 1U);
    EXPECT_EQ(jobs[0].weight, 4U);

    std::istringstream defaultWeightInput("job_name,gpu_request,worker_num,submit_time,duration\n"
                                          "job-2,1,1,0,7\n");
    const auto defaultWeightJobs = loom::sim::LoadAlibabaSpotTrace(defaultWeightInput);
    ASSERT_EQ(defaultWeightJobs.size(), 1U);
    EXPECT_EQ(defaultWeightJobs[0].weight, 1U);
}

TEST(TraceLoaderTest, LoadsFractionalGpuRequestsAsHundredths)
{
    std::istringstream input("job_name,gpu_request,worker_num,submit_time,duration\n"
                             "one-centi,0.01,1,0,5\n"
                             "two-thirds,0.67,1,0,5\n"
                             "one-and-half,1.5,1,0,5\n");

    const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);

    ASSERT_EQ(jobs.size(), 3U);
    EXPECT_EQ(jobs[0].gpu_request_hundredths, 1U);
    EXPECT_EQ(jobs[1].gpu_request_hundredths, 67U);
    EXPECT_EQ(jobs[2].gpu_request_hundredths, 150U);
}

TEST(TraceLoaderTest, AcceptsCrLfRecords)
{
    std::istringstream input("job_name,organization,gpu_request,worker_num,submit_time,duration\r\n"
                             "job-1,\"research group\",1,1,0,5\r\n");

    const auto jobs = loom::sim::LoadAlibabaSpotTrace(input);

    ASSERT_EQ(jobs.size(), 1U);
    EXPECT_EQ(jobs[0].duration_seconds, 5U);
}

TEST(TraceLoaderTest, AllowsHeaderOnlyTraceAndBlankLines)
{
    std::istringstream input("\njob_name,gpu_request,worker_num,submit_time,duration\n\n");

    EXPECT_TRUE(loom::sim::LoadAlibabaSpotTrace(input).empty());
}

TEST(TraceLoaderTest, RejectsMissingRequiredHeader)
{
    const auto error = GetParseError("job_name,gpu_request,worker_num,submit_time\n");

    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line(), 1U);
    EXPECT_NE(std::string(error->what()).find("duration"), std::string::npos);
}

TEST(TraceLoaderTest, RejectsRowsWithWrongFieldCount)
{
    const auto error =
        GetParseError("job_name,gpu_request,worker_num,submit_time,duration\njob-1,1,1,0\n");

    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line(), 2U);
    EXPECT_NE(std::string(error->what()).find("fields"), std::string::npos);
}

TEST(TraceLoaderTest, RejectsInvalidUnsignedNumbersWithSourceLine)
{
    const auto error =
        GetParseError("job_name,gpu_request,worker_num,submit_time,duration\njob-1,1,1,-1,5\n");

    ASSERT_TRUE(error.has_value());
    EXPECT_EQ(error->line(), 2U);
    EXPECT_NE(std::string(error->what()).find("submit_time"), std::string::npos);
}

TEST(TraceLoaderTest, RejectsZeroDurationAndZeroGpuRequest)
{
    for (const std::string_view row : {"job-1,1,1,0,0", "job-1,0,1,0,5"})
    {
        const std::string input =
            "job_name,gpu_request,worker_num,submit_time,duration\n" + std::string(row) + "\n";
        EXPECT_TRUE(GetParseError(input).has_value());
    }
}

TEST(TraceLoaderTest, RejectsDuplicateJobNames)
{
    const auto error = GetParseError("job_name,gpu_request,worker_num,submit_time,duration\n"
                                     "job-1,1,1,0,5\n"
                                     "job-1,1,1,6,5\n");

    EXPECT_TRUE(error.has_value());
}

TEST(TraceLoaderTest, RejectsMalformedQuotedFields)
{
    const auto error =
        GetParseError("job_name,gpu_request,worker_num,submit_time,duration\njob-1,1,1,0,5\"bad\n");

    EXPECT_TRUE(error.has_value());
}

TEST(TraceLoaderTest, RejectsZeroWeight)
{
    const auto error = GetParseError("job_name,gpu_request,worker_num,submit_time,duration,weight\n"
                                     "job-1,1,1,0,5,0\n");

    ASSERT_TRUE(error.has_value());
    EXPECT_NE(std::string(error->what()).find("weight"), std::string::npos);
}

TEST(TraceLoaderTest, RejectsGpuRequestWithMoreThanTwoFractionalDigits)
{
    const auto error = GetParseError("job_name,gpu_request,worker_num,submit_time,duration\n"
                                     "job-1,0.333,1,0,5\n");

    ASSERT_TRUE(error.has_value());
    EXPECT_NE(std::string(error->what()).find("gpu_request"), std::string::npos);
}

} // namespace
