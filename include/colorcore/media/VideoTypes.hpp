#pragma once

#include "colorcore/media/LoadedImage.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace colorcore::media {

struct Rational final {
    std::int32_t numerator = 0;
    std::int32_t denominator = 1;
};

struct VideoTimestamp final {
    std::int64_t value = 0;
    Rational timeBase {};
};

struct VideoStreamInfo final {
    std::filesystem::path sourcePath;
    ImageDimensions dimensions {};
    Rational timeBase {};
    Rational frameRate {};
    std::chrono::microseconds duration {};
    std::int64_t estimatedFrameCount = 0;
    std::int64_t bitrate = 0;
    std::string codecName;
    std::string pixelFormatName;
};

struct VideoFrame final {
    ImageDimensions dimensions {};
    std::vector<std::uint8_t> rgbaPixels;
    VideoTimestamp timestamp {};
    std::uint64_t generation = 0;
    bool endOfStream = false;
};

struct VideoPlaybackMetrics final {
    std::size_t packetQueueDepth = 0;
    std::size_t decodedQueueDepth = 0;
    std::size_t previewQueueDepth = 0;
    std::uint64_t decodedFrameCount = 0;
    std::uint64_t droppedFrameCount = 0;
    std::chrono::microseconds totalDecodeTime {};
    std::uint64_t generation = 0;
    bool playing = false;
    bool paused = false;
};

[[nodiscard]] double rationalToDouble(Rational value) noexcept;
[[nodiscard]] double timestampToSeconds(VideoTimestamp timestamp) noexcept;
[[nodiscard]] std::chrono::microseconds timestampToMicroseconds(VideoTimestamp timestamp) noexcept;
[[nodiscard]] bool isFrameFromGeneration(const VideoFrame& frame, std::uint64_t generation) noexcept;

} // namespace colorcore::media
