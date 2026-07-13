#pragma once

#include <initializer_list>
#include <iosfwd>
#include <mutex>
#include <string_view>

namespace colorcore::diagnostics {

enum class LogLevel {
    Debug,
    Info,
    Warning,
    Error
};

struct LogField final {
    std::string_view key;
    std::string_view value;
};

class Logger final {
public:
    explicit Logger(std::ostream& output) noexcept;

    void log(LogLevel level, std::string_view event, std::initializer_list<LogField> fields = {});
    void debug(std::string_view event, std::initializer_list<LogField> fields = {});
    void info(std::string_view event, std::initializer_list<LogField> fields = {});
    void warning(std::string_view event, std::initializer_list<LogField> fields = {});
    void error(std::string_view event, std::initializer_list<LogField> fields = {});

private:
    std::ostream& output_;
    std::mutex mutex_;
};

} // namespace colorcore::diagnostics
