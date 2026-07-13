#pragma once

#include <string>
#include <string_view>

namespace colorcore::core {

enum class ErrorCode {
    FileOpenError,
    UnsupportedFormatError,
    ImageDecodeError,
    VideoDecodeError,
    VideoEncodeError,
    InvalidImageError,
    InvalidParameterError,
    LutParseError,
    OutOfMemoryError,
    ProcessingCancelledError
};

[[nodiscard]] std::string_view toString(ErrorCode code) noexcept;

class Error final {
public:
    Error(ErrorCode code, std::string message, std::string detail = {});

    [[nodiscard]] ErrorCode code() const noexcept;
    [[nodiscard]] const std::string& message() const noexcept;
    [[nodiscard]] const std::string& detail() const noexcept;

private:
    ErrorCode code_;
    std::string message_;
    std::string detail_;
};

} // namespace colorcore::core
