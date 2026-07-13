#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

namespace colorcore::scopes {

enum class ScopeScale {
    Linear,
    Logarithmic
};

enum class ScopeRefreshMode {
    EveryFrame,
    EverySecondFrame,
    EveryFourthFrame,
    Fixed10Fps,
    Fixed5Fps
};

struct ScopeSettings final {
    std::uint32_t histogramBins = 256;
    ScopeScale scale = ScopeScale::Linear;
    ScopeRefreshMode refreshMode = ScopeRefreshMode::EveryFrame;
    std::uint32_t maximumAnalysisWidth = 640;
    std::uint32_t maximumAnalysisHeight = 360;
    std::uint32_t waveformWidth = 512;
    std::uint32_t waveformHeight = 256;
    std::uint32_t paradeWidth = 768;
    std::uint32_t paradeHeight = 256;
};

struct Histogram final {
    std::vector<std::uint64_t> luminance;
    std::vector<std::uint64_t> red;
    std::vector<std::uint64_t> green;
    std::vector<std::uint64_t> blue;

    [[nodiscard]] std::uint64_t sampleCount() const noexcept;
};

struct ScopeRaster final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<float> intensity;

    [[nodiscard]] float valueAt(std::uint32_t x, std::uint32_t y) const noexcept;
    [[nodiscard]] float& valueAt(std::uint32_t x, std::uint32_t y) noexcept;
};

struct ScopeResult final {
    Histogram histogram;
    ScopeRaster waveform;
    ScopeRaster rgbParade;
    ScopeSettings settings;
    std::chrono::microseconds computeTime {};
};

} // namespace colorcore::scopes
