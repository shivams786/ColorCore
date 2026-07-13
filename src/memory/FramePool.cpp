#include "colorcore/memory/FramePool.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace colorcore::memory {
namespace {

[[nodiscard]] std::size_t expectedFrameBytes(processing::FrameDimensions dimensions)
{
    constexpr std::size_t bytesPerChannel = sizeof(float);
    const std::size_t width = static_cast<std::size_t>(dimensions.width);
    const std::size_t height = static_cast<std::size_t>(dimensions.height);
    if (width == 0U || height == 0U) {
        return 0U;
    }

    const std::size_t channels = processing::rgbaChannelCount;
    if (width > (std::numeric_limits<std::size_t>::max() / channels)) {
        return std::numeric_limits<std::size_t>::max();
    }
    const std::size_t rowValues = width * channels;
    if (height > (std::numeric_limits<std::size_t>::max() / rowValues)) {
        return std::numeric_limits<std::size_t>::max();
    }
    const std::size_t values = rowValues * height;
    if (values > (std::numeric_limits<std::size_t>::max() / bytesPerChannel)) {
        return std::numeric_limits<std::size_t>::max();
    }
    return values * bytesPerChannel;
}

[[nodiscard]] bool sameDimensions(processing::FrameDimensions lhs, processing::FrameDimensions rhs) noexcept
{
    return lhs.width == rhs.width && lhs.height == rhs.height;
}

[[nodiscard]] core::Result<std::shared_ptr<processing::Frame>> poolError(
    core::ErrorCode code,
    std::string message,
    std::string detail)
{
    return core::Result<std::shared_ptr<processing::Frame>>::failure(
        core::Error(code, std::move(message), std::move(detail)));
}

} // namespace

FramePool::State::State(std::size_t maximumBytesValue)
    : maximumBytes(maximumBytesValue)
{
}

core::Result<std::shared_ptr<processing::Frame>> FramePool::State::acquire(processing::FrameDimensions dimensions)
{
    const std::size_t requiredBytes = expectedFrameBytes(dimensions);
    if (requiredBytes == 0U || requiredBytes == std::numeric_limits<std::size_t>::max()) {
        return poolError(
            core::ErrorCode::InvalidParameterError,
            "Frame dimensions are invalid for pool acquisition.",
            std::to_string(dimensions.width) + "x" + std::to_string(dimensions.height));
    }

    std::unique_ptr<processing::Frame> frame;
    {
        const std::lock_guard lock(mutex);
        const auto frameIt = std::ranges::find_if(availableFrames, [dimensions](const auto& candidate) {
            return sameDimensions(candidate->dimensions(), dimensions);
        });

        if (frameIt != availableFrames.end()) {
            frame = std::move(*frameIt);
            availableFrames.erase(frameIt);
        } else {
            if (requiredBytes > maximumBytes || allocatedBytes > (maximumBytes - requiredBytes)) {
                return poolError(
                    core::ErrorCode::OutOfMemoryError,
                    "The frame pool memory budget is exhausted.",
                    std::to_string(requiredBytes) + " bytes requested");
            }

            frame = std::make_unique<processing::Frame>(dimensions);
            allocatedBytes += frame->sizeBytes();
        }
    }

    auto state = shared_from_this();
    auto deleter = [state](processing::Frame* rawFrame) {
        state->release(std::unique_ptr<processing::Frame>(rawFrame));
    };

    return core::Result<std::shared_ptr<processing::Frame>>::success(
        std::shared_ptr<processing::Frame>(frame.release(), std::move(deleter)));
}

void FramePool::State::release(std::unique_ptr<processing::Frame> frame)
{
    if (!frame) {
        return;
    }

    const std::lock_guard lock(mutex);
    availableFrames.push_back(std::move(frame));
}

void FramePool::State::trim()
{
    const std::lock_guard lock(mutex);
    for (const auto& frame : availableFrames) {
        allocatedBytes -= frame->sizeBytes();
    }
    availableFrames.clear();
}

FramePool::FramePool(std::size_t maximumBytes)
    : state_(std::make_shared<State>(maximumBytes))
{
}

core::Result<std::shared_ptr<processing::Frame>> FramePool::acquire(processing::FrameDimensions dimensions)
{
    return state_->acquire(dimensions);
}

void FramePool::trim()
{
    state_->trim();
}

std::size_t FramePool::maximumBytes() const noexcept
{
    return state_->maximumBytes;
}

std::size_t FramePool::allocatedBytes() const noexcept
{
    const std::lock_guard lock(state_->mutex);
    return state_->allocatedBytes;
}

std::size_t FramePool::availableFrameCount() const noexcept
{
    const std::lock_guard lock(state_->mutex);
    return state_->availableFrames.size();
}

} // namespace colorcore::memory
