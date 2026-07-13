#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace colorcore::processing {

inline constexpr std::uint32_t rgbaChannelCount = 4U;

struct FrameDimensions final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct FrameView final {
    FrameDimensions dimensions {};
    std::uint32_t strideFloats = 0;
    const float* pixels = nullptr;

    [[nodiscard]] const float* row(std::uint32_t y) const noexcept;
};

struct MutableFrameView final {
    FrameDimensions dimensions {};
    std::uint32_t strideFloats = 0;
    float* pixels = nullptr;

    [[nodiscard]] float* row(std::uint32_t y) const noexcept;
};

class Frame final {
public:
    explicit Frame(FrameDimensions dimensions);

    [[nodiscard]] FrameView view() const noexcept;
    [[nodiscard]] MutableFrameView mutableView() noexcept;
    [[nodiscard]] FrameDimensions dimensions() const noexcept;
    [[nodiscard]] std::uint32_t strideFloats() const noexcept;
    [[nodiscard]] std::span<const float> pixels() const noexcept;
    [[nodiscard]] std::span<float> mutablePixels() noexcept;
    [[nodiscard]] std::size_t sizeBytes() const noexcept;

private:
    FrameDimensions dimensions_;
    std::uint32_t strideFloats_ = 0;
    std::vector<float> pixels_;
};

void copyFrame(FrameView input, MutableFrameView output);

} // namespace colorcore::processing
