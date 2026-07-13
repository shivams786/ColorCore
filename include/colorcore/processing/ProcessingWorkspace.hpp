#pragma once

#include "colorcore/processing/Frame.hpp"

#include <cstddef>
#include <optional>

namespace colorcore::processing {

class ProcessingWorkspace final {
public:
    [[nodiscard]] Frame& firstBuffer(FrameDimensions dimensions);
    [[nodiscard]] Frame& secondBuffer(FrameDimensions dimensions);
    [[nodiscard]] std::size_t allocatedBytes() const noexcept;
    void reset();

private:
    static Frame& ensureFrame(std::optional<Frame>& frame, FrameDimensions dimensions);

    std::optional<Frame> firstBuffer_;
    std::optional<Frame> secondBuffer_;
};

} // namespace colorcore::processing
