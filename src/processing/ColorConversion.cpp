#include "colorcore/processing/ColorConversion.hpp"

#include "colorcore/core/Error.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace colorcore::processing {
namespace {

[[nodiscard]] core::Result<Frame> frameError(core::ErrorCode code, std::string message, std::string detail)
{
    return core::Result<Frame>::failure(core::Error(code, std::move(message), std::move(detail)));
}

[[nodiscard]] core::Result<std::vector<std::uint8_t>> bytesError(core::ErrorCode code, std::string message, std::string detail)
{
    return core::Result<std::vector<std::uint8_t>>::failure(core::Error(code, std::move(message), std::move(detail)));
}

[[nodiscard]] core::Result<media::VideoFrame> videoFrameError(core::ErrorCode code, std::string message, std::string detail)
{
    return core::Result<media::VideoFrame>::failure(core::Error(code, std::move(message), std::move(detail)));
}

[[nodiscard]] std::uint8_t toByte(float value) noexcept
{
    const float clamped = std::clamp(value, 0.0F, 1.0F);
    return static_cast<std::uint8_t>(std::lround(clamped * 255.0F));
}

} // namespace

core::Result<Frame> loadedImageToFloatFrame(const media::LoadedImage& image)
{
    const auto dimensions = image.dimensions();
    if (dimensions.width == 0U || dimensions.height == 0U) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "Cannot create a processing frame from an empty image.",
            image.sourcePath().string());
    }

    const std::size_t pixelCount = static_cast<std::size_t>(dimensions.width) * dimensions.height;
    if (pixelCount > (std::numeric_limits<std::size_t>::max() / rgbaChannelCount)) {
        return frameError(
            core::ErrorCode::OutOfMemoryError,
            "The image is too large to convert into a processing frame.",
            image.sourcePath().string());
    }

    Frame frame(FrameDimensions { dimensions.width, dimensions.height });
    const auto& source = image.rgbaPixels();
    auto destination = frame.mutablePixels();

    const std::size_t expectedByteCount = pixelCount * rgbaChannelCount;
    if (source.size() != expectedByteCount) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "The decoded image buffer does not match its dimensions.",
            image.sourcePath().string());
    }

    for (std::size_t index = 0; index < expectedByteCount; ++index) {
        destination[index] = static_cast<float>(source[index]) / 255.0F;
    }

    return core::Result<Frame>::success(std::move(frame));
}

core::Result<Frame> videoFrameToFloatFrame(const media::VideoFrame& frame)
{
    if (frame.endOfStream) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "Cannot create a processing frame from an end-of-stream marker.",
            {});
    }

    if (frame.dimensions.width == 0U || frame.dimensions.height == 0U) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "Cannot create a processing frame from an empty video frame.",
            {});
    }

    const std::size_t pixelCount = static_cast<std::size_t>(frame.dimensions.width) * frame.dimensions.height;
    if (pixelCount > (std::numeric_limits<std::size_t>::max() / rgbaChannelCount)) {
        return frameError(
            core::ErrorCode::OutOfMemoryError,
            "The video frame is too large to convert into a processing frame.",
            {});
    }

    const std::size_t expectedByteCount = pixelCount * rgbaChannelCount;
    if (frame.rgbaPixels.size() != expectedByteCount) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "The decoded video frame buffer does not match its dimensions.",
            {});
    }

    Frame output(FrameDimensions { frame.dimensions.width, frame.dimensions.height });
    auto destination = output.mutablePixels();
    for (std::size_t index = 0; index < expectedByteCount; ++index) {
        destination[index] = static_cast<float>(frame.rgbaPixels[index]) / 255.0F;
    }

    return core::Result<Frame>::success(std::move(output));
}

core::Result<std::vector<std::uint8_t>> frameToRgba8(FrameView frame)
{
    if (frame.dimensions.width == 0U || frame.dimensions.height == 0U || frame.pixels == nullptr) {
        return bytesError(
            core::ErrorCode::InvalidImageError,
            "Cannot convert an empty processing frame to RGBA8.",
            {});
    }

    const std::size_t rowBytes = static_cast<std::size_t>(frame.dimensions.width) * rgbaChannelCount;
    const std::size_t outputBytes = rowBytes * frame.dimensions.height;
    std::vector<std::uint8_t> output(outputBytes, 0U);

    for (std::uint32_t y = 0; y < frame.dimensions.height; ++y) {
        const float* source = frame.row(y);
        const std::size_t destinationRowOffset = static_cast<std::size_t>(y) * rowBytes;
        for (std::uint32_t x = 0; x < frame.dimensions.width; ++x) {
            const std::size_t sourceOffset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const std::size_t destinationOffset = destinationRowOffset + sourceOffset;
            output[destinationOffset] = toByte(source[sourceOffset]);
            output[destinationOffset + 1U] = toByte(source[sourceOffset + 1U]);
            output[destinationOffset + 2U] = toByte(source[sourceOffset + 2U]);
            output[destinationOffset + 3U] = toByte(source[sourceOffset + 3U]);
        }
    }

    return core::Result<std::vector<std::uint8_t>>::success(std::move(output));
}

core::Result<media::VideoFrame> frameToVideoFrame(
    FrameView frame,
    media::VideoTimestamp timestamp,
    std::uint64_t generation)
{
    auto bytesResult = frameToRgba8(frame);
    if (!bytesResult) {
        return videoFrameError(
            bytesResult.error().code(),
            bytesResult.error().message(),
            bytesResult.error().detail());
    }

    return core::Result<media::VideoFrame>::success(media::VideoFrame {
        media::ImageDimensions {
            frame.dimensions.width,
            frame.dimensions.height
        },
        std::move(bytesResult).value(),
        timestamp,
        generation,
        false
    });
}

} // namespace colorcore::processing
