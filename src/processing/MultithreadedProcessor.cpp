#include "colorcore/processing/MultithreadedProcessor.hpp"

#include "colorcore/core/Error.hpp"
#include "colorcore/processing/ScalarOperations.hpp"

#include <cstddef>
#include <exception>
#include <future>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace colorcore::processing {
namespace {

[[nodiscard]] core::Result<Frame> frameError(core::ErrorCode code, std::string message, std::string detail)
{
    return core::Result<Frame>::failure(core::Error(code, std::move(message), std::move(detail)));
}

[[nodiscard]] Rgb processPixel(Rgb color, const ProcessingParameters& parameters)
{
    Rgb output = color;

    if (parameters.exposureEnabled && parameters.exposureStops != 0.0F) {
        output.r = applyExposureValue(output.r, parameters.exposureStops);
        output.g = applyExposureValue(output.g, parameters.exposureStops);
        output.b = applyExposureValue(output.b, parameters.exposureStops);
    }

    if (parameters.contrastEnabled && (parameters.contrast != 1.0F || parameters.contrastPivot != 0.5F)) {
        output.r = applyContrastValue(output.r, parameters.contrast, parameters.contrastPivot);
        output.g = applyContrastValue(output.g, parameters.contrast, parameters.contrastPivot);
        output.b = applyContrastValue(output.b, parameters.contrast, parameters.contrastPivot);
    }

    if (parameters.curvesEnabled && !parameters.curves.isIdentity()) {
        output = applyColorCurves(output, parameters.curves);
    }

    if (parameters.saturationEnabled && parameters.saturation != 1.0F) {
        output = applySaturation(output, parameters.saturation);
    }

    if (parameters.lutEnabled && parameters.lut) {
        output = parameters.lut->apply(output, parameters.lutStrength);
    }

    if (parameters.gammaEnabled && parameters.gamma != 1.0F) {
        output.r = applyGammaValue(output.r, parameters.gamma);
        output.g = applyGammaValue(output.g, parameters.gamma);
        output.b = applyGammaValue(output.b, parameters.gamma);
    }

    if (parameters.grayscaleEnabled) {
        output = applyGrayscale(output);
    }

    return output;
}

void processTile(
    FrameView input,
    MutableFrameView output,
    threading::Tile tile,
    const ProcessingParameters& parameters,
    std::stop_token stopToken)
{
    for (std::uint32_t y = tile.y; y < tile.y + tile.height; ++y) {
        if (stopToken.stop_requested()) {
            throw std::runtime_error("processing cancelled");
        }

        const float* source = input.row(y);
        float* destination = output.row(y);
        for (std::uint32_t x = tile.x; x < tile.x + tile.width; ++x) {
            const std::size_t offset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const Rgb color { source[offset], source[offset + 1U], source[offset + 2U] };
            const Rgb processed = processPixel(color, parameters);

            destination[offset] = processed.r;
            destination[offset + 1U] = processed.g;
            destination[offset + 2U] = processed.b;
            destination[offset + 3U] = source[offset + 3U];
        }
    }
}

} // namespace

core::Result<Frame> processFrameMultithreaded(
    FrameView input,
    const ProcessingParameters& parameters,
    threading::ThreadPool& threadPool,
    threading::TileSize tileSize,
    std::stop_token stopToken)
{
    if (input.dimensions.width == 0U || input.dimensions.height == 0U || input.pixels == nullptr) {
        return frameError(
            core::ErrorCode::InvalidImageError,
            "Cannot process an empty frame.",
            {});
    }

    if (stopToken.stop_requested()) {
        return frameError(
            core::ErrorCode::ProcessingCancelledError,
            "Processing was cancelled before it started.",
            {});
    }

    if (const auto error = validateProcessingParameters(parameters)) {
        return core::Result<Frame>::failure(*error);
    }

    const auto tilesResult = threading::generateTiles(
        threading::GridDimensions { input.dimensions.width, input.dimensions.height },
        tileSize);
    if (!tilesResult) {
        return frameError(tilesResult.error().code(), tilesResult.error().message(), tilesResult.error().detail());
    }

    Frame output(input.dimensions);
    MutableFrameView outputView = output.mutableView();
    std::vector<std::future<void>> futures;
    futures.reserve(tilesResult.value().size());

    try {
        for (const auto tile : tilesResult.value()) {
            futures.push_back(threadPool.submit([input, outputView, tile, parameters, stopToken]() mutable {
                processTile(input, outputView, tile, parameters, stopToken);
            }));
        }
    } catch (const std::exception& exception) {
        for (auto& future : futures) {
            if (future.valid()) {
                try {
                    future.get();
                } catch (...) {
                }
            }
        }

        return frameError(
            core::ErrorCode::ProcessingCancelledError,
            "Multithreaded processing could not submit all tile work.",
            exception.what());
    }

    std::string firstFailure;
    for (auto& future : futures) {
        try {
            future.get();
        } catch (const std::exception& exception) {
            if (firstFailure.empty()) {
                firstFailure = exception.what();
            }
        }
    }

    if (!firstFailure.empty()) {
        if (stopToken.stop_requested()) {
            return frameError(
                core::ErrorCode::ProcessingCancelledError,
                "Processing was cancelled.",
                firstFailure);
        }

        return frameError(
            core::ErrorCode::InvalidParameterError,
            "Multithreaded processing failed.",
            firstFailure);
    }

    return core::Result<Frame>::success(std::move(output));
}

} // namespace colorcore::processing
