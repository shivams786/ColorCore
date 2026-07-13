#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/media/LoadedImage.hpp"
#include "colorcore/media/VideoTypes.hpp"
#include "colorcore/processing/Frame.hpp"

#include <cstdint>
#include <vector>

namespace colorcore::processing {

[[nodiscard]] core::Result<Frame> loadedImageToFloatFrame(const media::LoadedImage& image);
[[nodiscard]] core::Result<Frame> videoFrameToFloatFrame(const media::VideoFrame& frame);
[[nodiscard]] core::Result<std::vector<std::uint8_t>> frameToRgba8(FrameView frame);
[[nodiscard]] core::Result<media::VideoFrame> frameToVideoFrame(
    FrameView frame,
    media::VideoTimestamp timestamp,
    std::uint64_t generation);

} // namespace colorcore::processing
