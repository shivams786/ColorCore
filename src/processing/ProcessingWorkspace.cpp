#include "colorcore/processing/ProcessingWorkspace.hpp"

namespace colorcore::processing {
namespace {

[[nodiscard]] bool sameDimensions(FrameDimensions lhs, FrameDimensions rhs) noexcept
{
    return lhs.width == rhs.width && lhs.height == rhs.height;
}

} // namespace

Frame& ProcessingWorkspace::firstBuffer(FrameDimensions dimensions)
{
    return ensureFrame(firstBuffer_, dimensions);
}

Frame& ProcessingWorkspace::secondBuffer(FrameDimensions dimensions)
{
    return ensureFrame(secondBuffer_, dimensions);
}

std::size_t ProcessingWorkspace::allocatedBytes() const noexcept
{
    std::size_t total = 0;
    if (firstBuffer_) {
        total += firstBuffer_->sizeBytes();
    }
    if (secondBuffer_) {
        total += secondBuffer_->sizeBytes();
    }
    return total;
}

void ProcessingWorkspace::reset()
{
    firstBuffer_.reset();
    secondBuffer_.reset();
}

Frame& ProcessingWorkspace::ensureFrame(std::optional<Frame>& frame, FrameDimensions dimensions)
{
    if (!frame || !sameDimensions(frame->dimensions(), dimensions)) {
        frame.emplace(dimensions);
    }

    return *frame;
}

} // namespace colorcore::processing
