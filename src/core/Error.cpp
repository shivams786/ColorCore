#include "colorcore/core/Error.hpp"

#include <utility>

namespace colorcore::core {

std::string_view toString(ErrorCode code) noexcept
{
    switch (code) {
    case ErrorCode::FileOpenError:
        return "FileOpenError";
    case ErrorCode::UnsupportedFormatError:
        return "UnsupportedFormatError";
    case ErrorCode::ImageDecodeError:
        return "ImageDecodeError";
    case ErrorCode::VideoDecodeError:
        return "VideoDecodeError";
    case ErrorCode::VideoEncodeError:
        return "VideoEncodeError";
    case ErrorCode::InvalidImageError:
        return "InvalidImageError";
    case ErrorCode::InvalidParameterError:
        return "InvalidParameterError";
    case ErrorCode::LutParseError:
        return "LutParseError";
    case ErrorCode::OutOfMemoryError:
        return "OutOfMemoryError";
    case ErrorCode::ProcessingCancelledError:
        return "ProcessingCancelledError";
    }

    return "UnknownError";
}

Error::Error(ErrorCode code, std::string message, std::string detail)
    : code_(code)
    , message_(std::move(message))
    , detail_(std::move(detail))
{
}

ErrorCode Error::code() const noexcept
{
    return code_;
}

const std::string& Error::message() const noexcept
{
    return message_;
}

const std::string& Error::detail() const noexcept
{
    return detail_;
}

} // namespace colorcore::core
