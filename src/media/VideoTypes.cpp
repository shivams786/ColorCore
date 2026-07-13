#include "colorcore/media/VideoTypes.hpp"

#include <cmath>
#include <limits>

namespace colorcore::media {

double rationalToDouble(Rational value) noexcept
{
    if (value.denominator == 0) {
        return 0.0;
    }

    return static_cast<double>(value.numerator) / static_cast<double>(value.denominator);
}

double timestampToSeconds(VideoTimestamp timestamp) noexcept
{
    return static_cast<double>(timestamp.value) * rationalToDouble(timestamp.timeBase);
}

std::chrono::microseconds timestampToMicroseconds(VideoTimestamp timestamp) noexcept
{
    const double seconds = timestampToSeconds(timestamp);
    if (!std::isfinite(seconds)) {
        return std::chrono::microseconds {};
    }

    const double micros = seconds * 1'000'000.0;
    if (micros <= static_cast<double>(std::numeric_limits<std::int64_t>::min())) {
        return std::chrono::microseconds::min();
    }
    if (micros >= static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
        return std::chrono::microseconds::max();
    }

    return std::chrono::microseconds(static_cast<std::int64_t>(std::llround(micros)));
}

bool isFrameFromGeneration(const VideoFrame& frame, std::uint64_t generation) noexcept
{
    return frame.generation == generation;
}

} // namespace colorcore::media
