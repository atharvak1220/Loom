#include "TraceLoader.hpp"

#include <charconv>
#include <istream>
#include <limits>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace loom::sim
{

namespace
{

constexpr std::uint32_t kHundredthsPerTenth = 10;

std::string MakeErrorMessage(std::size_t line, const std::string &message)
{
    return "trace CSV line " + std::to_string(line) + ": " + message;
}

std::string_view Trim(std::string_view value)
{
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
    {
        value.remove_prefix(1);
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
    {
        value.remove_suffix(1);
    }
    return value;
}

bool IsBlankRecord(const std::vector<std::string> &fields)
{
    return fields.size() == 1 && Trim(fields.front()).empty();
}

bool ConsumeQuotedCharacter(std::string_view line, std::size_t &index, std::string &field)
{
    if (line[index] != '"')
    {
        field.push_back(line[index]);
        return false;
    }
    if (index + 1 < line.size() && line[index + 1] == '"')
    {
        field.push_back('"');
        ++index;
        return false;
    }
    return true;
}

std::vector<std::string> ParseCsvLine(std::string_view line, std::size_t lineNumber)
{
    std::vector<std::string> fields;
    std::string field;
    bool inQuotes = false;
    bool afterQuote = false;

    for (std::size_t index = 0; index < line.size(); ++index)
    {
        const char character = line[index];
        if (inQuotes)
        {
            if (ConsumeQuotedCharacter(line, index, field))
            {
                inQuotes = false;
                afterQuote = true;
            }
            continue;
        }

        if (afterQuote)
        {
            if (character == ',')
            {
                fields.push_back(std::move(field));
                field.clear();
                afterQuote = false;
            }
            else if (character != ' ' && character != '\t')
            {
                throw TraceParseError(lineNumber, "unexpected character after quoted field");
            }
            continue;
        }

        if (character == ',')
        {
            fields.push_back(std::move(field));
            field.clear();
        }
        else if (character == '"')
        {
            if (!field.empty())
            {
                throw TraceParseError(lineNumber, "quote inside an unquoted field");
            }
            inQuotes = true;
        }
        else
        {
            field.push_back(character);
        }
    }

    if (inQuotes)
    {
        throw TraceParseError(lineNumber, "unterminated quoted field");
    }
    fields.push_back(std::move(field));
    return fields;
}

bool ReadCsvRecord(std::istream &input, std::size_t &lineNumber, std::vector<std::string> &fields,
                   std::size_t &recordLine)
{
    std::string line;
    if (!std::getline(input, line))
    {
        if (input.bad())
        {
            throw TraceParseError(lineNumber + 1, "I/O error while reading the file");
        }
        return false;
    }

    recordLine = ++lineNumber;
    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }
    fields = ParseCsvLine(line, recordLine);
    return true;
}

template <typename Integer>
Integer ParseUnsigned(std::string_view value, std::size_t line, std::string_view column)
{
    value = Trim(value);
    const std::size_t decimalPoint = value.find('.');
    if (decimalPoint != std::string_view::npos)
    {
        const std::string_view fraction = value.substr(decimalPoint + 1);
        if (fraction.empty() || fraction.find_first_not_of('0') != std::string_view::npos ||
            value.find('.', decimalPoint + 1) != std::string_view::npos)
        {
            throw TraceParseError(line, "column '" + std::string(column) +
                                            "' must be an integer-valued number");
        }
        value = value.substr(0, decimalPoint);
    }

    Integer result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (value.empty() || error != std::errc{} || end != value.data() + value.size())
    {
        throw TraceParseError(line,
                              "column '" + std::string(column) + "' must be an unsigned integer");
    }
    return result;
}

std::uint32_t ParseGpuRequest(std::string_view value, std::size_t line)
{
    value = Trim(value);
    const std::size_t decimalPoint = value.find('.');
    const std::string_view wholeText = value.substr(0, decimalPoint);
    const std::string_view fractionText = decimalPoint == std::string_view::npos
                                              ? std::string_view{}
                                              : value.substr(decimalPoint + 1);
    if (wholeText.empty() || (decimalPoint != std::string_view::npos &&
                              (fractionText.empty() || fractionText.size() > 2 ||
                               value.find('.', decimalPoint + 1) != std::string_view::npos)))
    {
        throw TraceParseError(
            line, "column 'gpu_request' must be a decimal with at most two fractional digits");
    }

    std::uint32_t whole = 0;
    const auto [wholeEnd, wholeError] =
        std::from_chars(wholeText.data(), wholeText.data() + wholeText.size(), whole);
    std::uint32_t fraction = 0;
    if (!fractionText.empty())
    {
        const auto [fractionEnd, fractionError] = std::from_chars(
            fractionText.data(), fractionText.data() + fractionText.size(), fraction);
        if (fractionError != std::errc{} ||
            fractionEnd != fractionText.data() + fractionText.size())
        {
            throw TraceParseError(
                line, "column 'gpu_request' must be a decimal with at most two fractional digits");
        }
        if (fractionText.size() == 1)
        {
            fraction *= kHundredthsPerTenth;
        }
    }

    if (wholeError != std::errc{} || wholeEnd != wholeText.data() + wholeText.size() ||
        whole > (std::numeric_limits<std::uint32_t>::max() - fraction) / kGpuRequestUnitsPerGpu)
    {
        throw TraceParseError(line, "column 'gpu_request' is outside the supported range");
    }
    return (whole * kGpuRequestUnitsPerGpu) + fraction;
}

std::size_t FindRequiredColumn(const std::vector<std::string> &header, std::size_t headerLine,
                               std::string_view name)
{
    std::size_t found = header.size();
    for (std::size_t index = 0; index < header.size(); ++index)
    {
        if (Trim(header[index]) == name)
        {
            if (found != header.size())
            {
                throw TraceParseError(headerLine,
                                      "duplicate required column '" + std::string(name) + "'");
            }
            found = index;
        }
    }

    if (found == header.size())
    {
        throw TraceParseError(headerLine, "missing required column '" + std::string(name) + "'");
    }
    return found;
}

std::size_t FindOptionalColumn(const std::vector<std::string> &header, std::size_t headerLine,
                               std::string_view name)
{
    std::size_t found = header.size();
    for (std::size_t index = 0; index < header.size(); ++index)
    {
        if (Trim(header[index]) == name)
        {
            if (found != header.size())
            {
                throw TraceParseError(headerLine,
                                      "duplicate optional column '" + std::string(name) + "'");
            }
            found = index;
        }
    }
    return found;
}

} // namespace

TraceParseError::TraceParseError(std::size_t line, const std::string &message)
    : std::runtime_error(MakeErrorMessage(line, message)), line_(line)
{
}

std::size_t TraceParseError::line() const noexcept { return line_; }

std::vector<TraceJob> LoadAlibabaSpotTrace(std::istream &input)
{
    std::size_t lineNumber = 0;
    std::size_t recordLine = 1;
    std::size_t headerLine = 1;
    std::vector<std::string> fields;
    std::vector<std::string> header;

    while (ReadCsvRecord(input, lineNumber, fields, recordLine))
    {
        if (!IsBlankRecord(fields))
        {
            header = fields;
            headerLine = recordLine;
            break;
        }
    }

    if (header.empty())
    {
        throw TraceParseError(1, "file is empty; expected a CSV header");
    }

    const std::size_t jobIdColumn = FindRequiredColumn(header, headerLine, "job_name");
    const std::size_t gpuRequestColumn = FindRequiredColumn(header, headerLine, "gpu_request");
    const std::size_t workerCountColumn = FindRequiredColumn(header, headerLine, "worker_num");
    const std::size_t submitTimeColumn = FindRequiredColumn(header, headerLine, "submit_time");
    const std::size_t durationColumn = FindRequiredColumn(header, headerLine, "duration");
    const std::size_t weightColumn = FindOptionalColumn(header, headerLine, "weight");
    std::vector<TraceJob> jobs;
    std::unordered_set<std::string> jobIds;
    while (ReadCsvRecord(input, lineNumber, fields, recordLine))
    {
        if (IsBlankRecord(fields))
        {
            continue;
        }
        if (fields.size() != header.size())
        {
            throw TraceParseError(recordLine, "row has " + std::to_string(fields.size()) +
                                                  " fields; expected " +
                                                  std::to_string(header.size()));
        }

        const std::string_view jobId = Trim(fields[jobIdColumn]);
        if (jobId.empty())
        {
            throw TraceParseError(recordLine, "column 'job_name' must not be empty");
        }

        TraceJob job{
            .job_id = std::string(jobId),
            .submit_time_seconds =
                ParseUnsigned<std::uint64_t>(fields[submitTimeColumn], recordLine, "submit_time"),
            .duration_seconds =
                ParseUnsigned<std::uint64_t>(fields[durationColumn], recordLine, "duration"),
            .gpu_request_hundredths = ParseGpuRequest(fields[gpuRequestColumn], recordLine),
            .worker_count =
                ParseUnsigned<std::uint32_t>(fields[workerCountColumn], recordLine, "worker_num"),
            .weight =
                weightColumn == header.size()
                    ? 1
                    : ParseUnsigned<std::uint32_t>(fields[weightColumn], recordLine, "weight"),
        };

        if (job.duration_seconds == 0)
        {
            throw TraceParseError(recordLine, "column 'duration' must be greater than zero");
        }
        if (job.gpu_request_hundredths == 0)
        {
            throw TraceParseError(recordLine, "column 'gpu_request' must be greater than zero");
        }
        if (job.worker_count == 0)
        {
            throw TraceParseError(recordLine, "column 'worker_num' must be greater than zero");
        }
        if (job.weight == 0)
        {
            throw TraceParseError(recordLine, "column 'weight' must be greater than zero");
        }
        if (!jobIds.insert(job.job_id).second)
        {
            throw TraceParseError(recordLine, "duplicate job_name '" + job.job_id + "'");
        }
        jobs.push_back(std::move(job));
    }

    return jobs;
}

} // namespace loom::sim
