#include "colorcore/processing/Frame.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>

namespace colorcore::processing {

const float* FrameView::row(std::uint32_t y) const noexcept
{
    assert(pixels != nullptr);
    assert(y < dimensions.height);
    return pixels + (static_cast<std::size_t>(y) * strideFloats);
}

float* MutableFrameView::row(std::uint32_t y) const noexcept
{
    assert(pixels != nullptr);
    assert(y < dimensions.height);
    return pixels + (static_cast<std::size_t>(y) * strideFloats);
}

Frame::Frame(FrameDimensions dimensions)
    : dimensions_(dimensions)
    , strideFloats_(dimensions.width * rgbaChannelCount)
    , pixels_(static_cast<std::size_t>(strideFloats_) * dimensions.height, 0.0F)
{
}

FrameView Frame::view() const noexcept
{
    return FrameView {
        dimensions_,
        strideFloats_,
        pixels_.data()
    };
}

MutableFrameView Frame::mutableView() noexcept
{
    return MutableFrameView {
        dimensions_,
        strideFloats_,
        pixels_.data()
    };
}

FrameDimensions Frame::dimensions() const noexcept
{
    return dimensions_;
}

std::uint32_t Frame::strideFloats() const noexcept
{
    return strideFloats_;
}

std::span<const float> Frame::pixels() const noexcept
{
    return pixels_;
}

std::span<float> Frame::mutablePixels() noexcept
{
    return pixels_;
}

std::size_t Frame::sizeBytes() const noexcept
{
    return pixels_.size() * sizeof(float);
}

void copyFrame(FrameView input, MutableFrameView output)
{
    assert(input.dimensions.width == output.dimensions.width);
    assert(input.dimensions.height == output.dimensions.height);

    const std::size_t rowFloats = static_cast<std::size_t>(input.dimensions.width) * rgbaChannelCount;
    for (std::uint32_t y = 0; y < input.dimensions.height; ++y) {
        std::copy_n(input.row(y), rowFloats, output.row(y));
    }
}

} // namespace colorcore::processing
