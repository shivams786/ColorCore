#include "colorcore/scopes/ScopeAnalyzer.hpp"

#include "colorcore/core/Error.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <future>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace colorcore::scopes {
namespace {

constexpr float luminanceRed = 0.2126F;
constexpr float luminanceGreen = 0.7152F;
constexpr float luminanceBlue = 0.0722F;

[[nodiscard]] core::Result<Histogram> histogramError(std::string message, std::string detail = {})
{
    return core::Result<Histogram>::failure(
        core::Error(core::ErrorCode::InvalidParameterError, std::move(message), std::move(detail)));
}

[[nodiscard]] core::Result<ScopeRaster> rasterError(std::string message, std::string detail = {})
{
    return core::Result<ScopeRaster>::failure(
        core::Error(core::ErrorCode::InvalidParameterError, std::move(message), std::move(detail)));
}

[[nodiscard]] core::Error cancelledError()
{
    return core::Error(
        core::ErrorCode::ProcessingCancelledError,
        "Scope analysis was cancelled.",
        {});
}

[[nodiscard]] bool isSupportedBinCount(std::uint32_t bins) noexcept
{
    return bins == 256U || bins == 512U || bins == 1024U;
}

[[nodiscard]] core::Result<Histogram> validateHistogramInput(processing::FrameView frame, const ScopeSettings& settings)
{
    if (frame.dimensions.width == 0U || frame.dimensions.height == 0U || frame.pixels == nullptr) {
        return histogramError("Scope analysis requires a non-empty frame.");
    }

    if (frame.strideFloats < frame.dimensions.width * processing::rgbaChannelCount) {
        return histogramError("Frame stride is smaller than the visible row width.");
    }

    if (!isSupportedBinCount(settings.histogramBins)) {
        return histogramError("Histogram bins must be 256, 512, or 1024.", std::to_string(settings.histogramBins));
    }

    if (settings.maximumAnalysisWidth == 0U || settings.maximumAnalysisHeight == 0U) {
        return histogramError("Analysis dimensions must be non-zero.");
    }

    return core::Result<Histogram>::success(Histogram {});
}

[[nodiscard]] core::Result<ScopeRaster> validateRasterInput(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::uint32_t width,
    std::uint32_t height)
{
    if (frame.dimensions.width == 0U || frame.dimensions.height == 0U || frame.pixels == nullptr) {
        return rasterError("Scope raster generation requires a non-empty frame.");
    }

    if (frame.strideFloats < frame.dimensions.width * processing::rgbaChannelCount) {
        return rasterError("Frame stride is smaller than the visible row width.");
    }

    if (settings.maximumAnalysisWidth == 0U || settings.maximumAnalysisHeight == 0U) {
        return rasterError("Analysis dimensions must be non-zero.");
    }

    if (width == 0U || height == 0U) {
        return rasterError("Scope raster dimensions must be non-zero.");
    }

    if (width < 3U) {
        return rasterError("Scope raster width must be at least 3 pixels.");
    }

    return core::Result<ScopeRaster>::success(ScopeRaster {});
}

[[nodiscard]] std::uint32_t analysisStep(std::uint32_t source, std::uint32_t maximum) noexcept
{
    return std::max<std::uint32_t>(1U, (source + maximum - 1U) / maximum);
}

[[nodiscard]] std::vector<std::uint32_t> sampledRows(processing::FrameView frame, const ScopeSettings& settings)
{
    const std::uint32_t stepY = analysisStep(frame.dimensions.height, settings.maximumAnalysisHeight);
    std::vector<std::uint32_t> rows;
    rows.reserve(static_cast<std::size_t>((frame.dimensions.height + stepY - 1U) / stepY));
    for (std::uint32_t y = 0; y < frame.dimensions.height; y += stepY) {
        rows.push_back(y);
    }
    return rows;
}

[[nodiscard]] float clampUnit(float value) noexcept
{
    if (!std::isfinite(value)) {
        return 0.0F;
    }

    return std::clamp(value, 0.0F, 1.0F);
}

[[nodiscard]] float luminance(float red, float green, float blue) noexcept
{
    return (red * luminanceRed) + (green * luminanceGreen) + (blue * luminanceBlue);
}

[[nodiscard]] std::uint32_t binIndex(float value, std::uint32_t bins) noexcept
{
    const float clamped = clampUnit(value);
    const auto index = static_cast<std::uint32_t>(clamped * static_cast<float>(bins));
    return std::min<std::uint32_t>(index, bins - 1U);
}

[[nodiscard]] std::uint32_t mappedX(std::uint32_t sourceX, std::uint32_t sourceWidth, std::uint32_t targetWidth) noexcept
{
    const auto numerator = static_cast<std::uint64_t>(sourceX) * static_cast<std::uint64_t>(targetWidth);
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(numerator / sourceWidth, targetWidth - 1U));
}

[[nodiscard]] std::uint32_t mappedY(float value, std::uint32_t targetHeight) noexcept
{
    const float clamped = clampUnit(value);
    const auto scaled = static_cast<std::uint32_t>(std::lround(clamped * static_cast<float>(targetHeight - 1U)));
    return (targetHeight - 1U) - std::min<std::uint32_t>(scaled, targetHeight - 1U);
}

[[nodiscard]] Histogram makeHistogram(std::uint32_t bins)
{
    return Histogram {
        std::vector<std::uint64_t>(static_cast<std::size_t>(bins), 0U),
        std::vector<std::uint64_t>(static_cast<std::size_t>(bins), 0U),
        std::vector<std::uint64_t>(static_cast<std::size_t>(bins), 0U),
        std::vector<std::uint64_t>(static_cast<std::size_t>(bins), 0U)
    };
}

void accumulateHistogramPixel(Histogram& histogram, float red, float green, float blue)
{
    const auto bins = static_cast<std::uint32_t>(histogram.luminance.size());
    ++histogram.red[binIndex(red, bins)];
    ++histogram.green[binIndex(green, bins)];
    ++histogram.blue[binIndex(blue, bins)];
    ++histogram.luminance[binIndex(luminance(red, green, blue), bins)];
}

void mergeHistogram(Histogram& target, const Histogram& source)
{
    for (std::size_t index = 0; index < target.luminance.size(); ++index) {
        target.luminance[index] += source.luminance[index];
        target.red[index] += source.red[index];
        target.green[index] += source.green[index];
        target.blue[index] += source.blue[index];
    }
}

[[nodiscard]] Histogram computeHistogramForRows(
    processing::FrameView frame,
    const ScopeSettings& settings,
    const std::vector<std::uint32_t>& rows,
    std::size_t begin,
    std::size_t end,
    std::stop_token stopToken)
{
    Histogram histogram = makeHistogram(settings.histogramBins);
    const std::uint32_t stepX = analysisStep(frame.dimensions.width, settings.maximumAnalysisWidth);

    for (std::size_t rowIndex = begin; rowIndex < end; ++rowIndex) {
        if (stopToken.stop_requested()) {
            return histogram;
        }

        const float* row = frame.row(rows[rowIndex]);
        for (std::uint32_t x = 0; x < frame.dimensions.width; x += stepX) {
            const std::size_t pixelIndex = static_cast<std::size_t>(x) * processing::rgbaChannelCount;
            accumulateHistogramPixel(histogram, row[pixelIndex], row[pixelIndex + 1U], row[pixelIndex + 2U]);
        }
    }

    return histogram;
}

void normalizeRaster(ScopeRaster& raster, ScopeScale scale)
{
    const auto maximum = std::max_element(raster.intensity.begin(), raster.intensity.end());
    if (maximum == raster.intensity.end() || *maximum <= 0.0F) {
        return;
    }

    const float maxValue = *maximum;
    if (scale == ScopeScale::Logarithmic) {
        const float divisor = std::log1p(maxValue);
        if (divisor <= 0.0F) {
            return;
        }

        for (float& value : raster.intensity) {
            value = std::log1p(value) / divisor;
        }
        return;
    }

    for (float& value : raster.intensity) {
        value /= maxValue;
    }
}

[[nodiscard]] std::uint32_t paradeRegionWidth(std::uint32_t totalWidth, std::uint32_t channel) noexcept
{
    const std::uint32_t base = std::max<std::uint32_t>(1U, totalWidth / 3U);
    if (channel == 2U) {
        return totalWidth - (base * 2U);
    }
    return base;
}

[[nodiscard]] std::uint32_t paradeRegionStart(std::uint32_t totalWidth, std::uint32_t channel) noexcept
{
    const std::uint32_t base = std::max<std::uint32_t>(1U, totalWidth / 3U);
    return std::min(totalWidth - 1U, base * channel);
}

[[nodiscard]] core::Result<ScopeResult> scopeResultError(core::Error error)
{
    return core::Result<ScopeResult>::failure(std::move(error));
}

} // namespace

std::uint64_t Histogram::sampleCount() const noexcept
{
    return std::accumulate(luminance.begin(), luminance.end(), std::uint64_t { 0U });
}

float ScopeRaster::valueAt(std::uint32_t x, std::uint32_t y) const noexcept
{
    return intensity[(static_cast<std::size_t>(y) * width) + x];
}

float& ScopeRaster::valueAt(std::uint32_t x, std::uint32_t y) noexcept
{
    return intensity[(static_cast<std::size_t>(y) * width) + x];
}

core::Result<Histogram> computeHistogramScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken)
{
    if (stopToken.stop_requested()) {
        return core::Result<Histogram>::failure(cancelledError());
    }

    auto validation = validateHistogramInput(frame, settings);
    if (!validation) {
        return validation;
    }

    const std::vector<std::uint32_t> rows = sampledRows(frame, settings);
    Histogram histogram = computeHistogramForRows(frame, settings, rows, 0U, rows.size(), stopToken);
    if (stopToken.stop_requested()) {
        return core::Result<Histogram>::failure(cancelledError());
    }

    return core::Result<Histogram>::success(std::move(histogram));
}

core::Result<Histogram> computeHistogramThreaded(
    processing::FrameView frame,
    const ScopeSettings& settings,
    threading::ThreadPool& threadPool,
    std::stop_token stopToken)
{
    if (stopToken.stop_requested()) {
        return core::Result<Histogram>::failure(cancelledError());
    }

    auto validation = validateHistogramInput(frame, settings);
    if (!validation) {
        return validation;
    }

    const std::vector<std::uint32_t> rows = sampledRows(frame, settings);
    if (rows.empty()) {
        return core::Result<Histogram>::success(makeHistogram(settings.histogramBins));
    }

    const std::size_t workerCount = std::max<std::size_t>(1U, threadPool.workerCount());
    const std::size_t taskCount = std::min<std::size_t>(workerCount, rows.size());
    const std::size_t rowsPerTask = (rows.size() + taskCount - 1U) / taskCount;

    std::vector<std::future<Histogram>> futures;
    futures.reserve(taskCount);
    for (std::size_t taskIndex = 0; taskIndex < taskCount; ++taskIndex) {
        const std::size_t begin = taskIndex * rowsPerTask;
        const std::size_t end = std::min(rows.size(), begin + rowsPerTask);
        if (begin >= end) {
            break;
        }

        futures.push_back(threadPool.submit([frame, settings, rows, begin, end, stopToken]() {
            return computeHistogramForRows(frame, settings, rows, begin, end, stopToken);
        }));
    }

    Histogram histogram = makeHistogram(settings.histogramBins);
    for (auto& future : futures) {
        mergeHistogram(histogram, future.get());
    }

    if (stopToken.stop_requested()) {
        return core::Result<Histogram>::failure(cancelledError());
    }

    return core::Result<Histogram>::success(std::move(histogram));
}

core::Result<ScopeRaster> computeWaveformScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken)
{
    if (stopToken.stop_requested()) {
        return core::Result<ScopeRaster>::failure(cancelledError());
    }

    auto validation = validateRasterInput(frame, settings, settings.waveformWidth, settings.waveformHeight);
    if (!validation) {
        return validation;
    }

    ScopeRaster raster {
        settings.waveformWidth,
        settings.waveformHeight,
        std::vector<float>(static_cast<std::size_t>(settings.waveformWidth) * settings.waveformHeight, 0.0F)
    };

    const std::uint32_t stepX = analysisStep(frame.dimensions.width, settings.maximumAnalysisWidth);
    const std::uint32_t stepY = analysisStep(frame.dimensions.height, settings.maximumAnalysisHeight);
    for (std::uint32_t y = 0; y < frame.dimensions.height; y += stepY) {
        if (stopToken.stop_requested()) {
            return core::Result<ScopeRaster>::failure(cancelledError());
        }

        const float* row = frame.row(y);
        for (std::uint32_t x = 0; x < frame.dimensions.width; x += stepX) {
            const std::size_t pixelIndex = static_cast<std::size_t>(x) * processing::rgbaChannelCount;
            const float value = luminance(row[pixelIndex], row[pixelIndex + 1U], row[pixelIndex + 2U]);
            raster.valueAt(
                mappedX(x, frame.dimensions.width, settings.waveformWidth),
                mappedY(value, settings.waveformHeight)) += 1.0F;
        }
    }

    normalizeRaster(raster, settings.scale);
    return core::Result<ScopeRaster>::success(std::move(raster));
}

core::Result<ScopeRaster> computeRgbParadeScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken)
{
    if (stopToken.stop_requested()) {
        return core::Result<ScopeRaster>::failure(cancelledError());
    }

    auto validation = validateRasterInput(frame, settings, settings.paradeWidth, settings.paradeHeight);
    if (!validation) {
        return validation;
    }

    ScopeRaster raster {
        settings.paradeWidth,
        settings.paradeHeight,
        std::vector<float>(static_cast<std::size_t>(settings.paradeWidth) * settings.paradeHeight, 0.0F)
    };

    const std::uint32_t stepX = analysisStep(frame.dimensions.width, settings.maximumAnalysisWidth);
    const std::uint32_t stepY = analysisStep(frame.dimensions.height, settings.maximumAnalysisHeight);
    for (std::uint32_t y = 0; y < frame.dimensions.height; y += stepY) {
        if (stopToken.stop_requested()) {
            return core::Result<ScopeRaster>::failure(cancelledError());
        }

        const float* row = frame.row(y);
        for (std::uint32_t x = 0; x < frame.dimensions.width; x += stepX) {
            const std::size_t pixelIndex = static_cast<std::size_t>(x) * processing::rgbaChannelCount;
            const float channels[] = {
                row[pixelIndex],
                row[pixelIndex + 1U],
                row[pixelIndex + 2U]
            };

            for (std::uint32_t channel = 0; channel < 3U; ++channel) {
                const std::uint32_t regionStart = paradeRegionStart(settings.paradeWidth, channel);
                const std::uint32_t regionWidth = paradeRegionWidth(settings.paradeWidth, channel);
                const std::uint32_t xInRegion = mappedX(x, frame.dimensions.width, regionWidth);
                raster.valueAt(regionStart + xInRegion, mappedY(channels[channel], settings.paradeHeight)) += 1.0F;
            }
        }
    }

    normalizeRaster(raster, settings.scale);
    return core::Result<ScopeRaster>::success(std::move(raster));
}

core::Result<ScopeResult> analyzeScopesScalar(
    processing::FrameView frame,
    const ScopeSettings& settings,
    std::stop_token stopToken)
{
    const auto start = std::chrono::steady_clock::now();

    auto histogram = computeHistogramScalar(frame, settings, stopToken);
    if (!histogram) {
        return scopeResultError(std::move(histogram).error());
    }

    auto waveform = computeWaveformScalar(frame, settings, stopToken);
    if (!waveform) {
        return scopeResultError(std::move(waveform).error());
    }

    auto parade = computeRgbParadeScalar(frame, settings, stopToken);
    if (!parade) {
        return scopeResultError(std::move(parade).error());
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start);

    return core::Result<ScopeResult>::success(ScopeResult {
        std::move(histogram).value(),
        std::move(waveform).value(),
        std::move(parade).value(),
        settings,
        elapsed
    });
}

core::Result<ScopeResult> analyzeScopesThreaded(
    processing::FrameView frame,
    const ScopeSettings& settings,
    threading::ThreadPool& threadPool,
    std::stop_token stopToken)
{
    const auto start = std::chrono::steady_clock::now();

    auto histogram = computeHistogramThreaded(frame, settings, threadPool, stopToken);
    if (!histogram) {
        return scopeResultError(std::move(histogram).error());
    }

    auto waveform = computeWaveformScalar(frame, settings, stopToken);
    if (!waveform) {
        return scopeResultError(std::move(waveform).error());
    }

    auto parade = computeRgbParadeScalar(frame, settings, stopToken);
    if (!parade) {
        return scopeResultError(std::move(parade).error());
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start);

    return core::Result<ScopeResult>::success(ScopeResult {
        std::move(histogram).value(),
        std::move(waveform).value(),
        std::move(parade).value(),
        settings,
        elapsed
    });
}

} // namespace colorcore::scopes
