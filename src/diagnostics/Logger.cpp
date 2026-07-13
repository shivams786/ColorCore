#include "colorcore/diagnostics/Logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <string>

namespace colorcore::diagnostics {
namespace {

[[nodiscard]] std::string_view toString(LogLevel level) noexcept
{
    switch (level) {
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    }

    return "unknown";
}

[[nodiscard]] std::tm localTime(std::time_t value) noexcept
{
    std::tm timeParts {};
#if defined(_WIN32)
    localtime_s(&timeParts, &value);
#else
    localtime_r(&value, &timeParts);
#endif
    return timeParts;
}

[[nodiscard]] std::string timestamp()
{
    const auto now = std::chrono::system_clock::now();
    const auto timeValue = std::chrono::system_clock::to_time_t(now);
    const auto timeParts = localTime(timeValue);

    std::ostringstream stream;
    stream << std::put_time(&timeParts, "%Y-%m-%dT%H:%M:%S%z");
    return stream.str();
}

[[nodiscard]] std::string quote(std::string_view value)
{
    std::string output;
    output.reserve(value.size() + 2U);
    output.push_back('"');

    for (const char character : value) {
        switch (character) {
        case '\\':
            output.append("\\\\");
            break;
        case '"':
            output.append("\\\"");
            break;
        case '\n':
            output.append("\\n");
            break;
        case '\r':
            output.append("\\r");
            break;
        case '\t':
            output.append("\\t");
            break;
        default:
            output.push_back(character);
            break;
        }
    }

    output.push_back('"');
    return output;
}

} // namespace

Logger::Logger(std::ostream& output) noexcept
    : output_(output)
{
}

void Logger::log(LogLevel level, std::string_view event, std::initializer_list<LogField> fields)
{
    const std::lock_guard lock(mutex_);
    output_ << "ts=" << quote(timestamp())
            << " level=" << quote(toString(level))
            << " event=" << quote(event);

    for (const LogField field : fields) {
        output_ << ' ' << field.key << '=' << quote(field.value);
    }

    output_ << '\n';
}

void Logger::debug(std::string_view event, std::initializer_list<LogField> fields)
{
    log(LogLevel::Debug, event, fields);
}

void Logger::info(std::string_view event, std::initializer_list<LogField> fields)
{
    log(LogLevel::Info, event, fields);
}

void Logger::warning(std::string_view event, std::initializer_list<LogField> fields)
{
    log(LogLevel::Warning, event, fields);
}

void Logger::error(std::string_view event, std::initializer_list<LogField> fields)
{
    log(LogLevel::Error, event, fields);
}

} // namespace colorcore::diagnostics
