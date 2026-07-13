#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/processing/Frame.hpp"

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

namespace colorcore::memory {

class FramePool final {
public:
    explicit FramePool(std::size_t maximumBytes);

    [[nodiscard]] core::Result<std::shared_ptr<processing::Frame>> acquire(processing::FrameDimensions dimensions);
    void trim();

    [[nodiscard]] std::size_t maximumBytes() const noexcept;
    [[nodiscard]] std::size_t allocatedBytes() const noexcept;
    [[nodiscard]] std::size_t availableFrameCount() const noexcept;

private:
    struct State final : std::enable_shared_from_this<State> {
        explicit State(std::size_t maximumBytesValue);

        [[nodiscard]] core::Result<std::shared_ptr<processing::Frame>> acquire(processing::FrameDimensions dimensions);
        void release(std::unique_ptr<processing::Frame> frame);
        void trim();

        const std::size_t maximumBytes;
        mutable std::mutex mutex;
        std::vector<std::unique_ptr<processing::Frame>> availableFrames;
        std::size_t allocatedBytes = 0;
    };

    std::shared_ptr<State> state_;
};

} // namespace colorcore::memory
