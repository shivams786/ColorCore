#include "SimdProcessorInternal.hpp"

#include <immintrin.h>

#include <cstddef>

namespace colorcore::processing::simd_detail {
namespace {

[[nodiscard]] __m256 processTwoPixelsAVX(__m256 pixels, const ProcessingParameters& parameters)
{
    __m256 output = pixels;

    if (parameters.exposureEnabled && parameters.exposureStops != 0.0F) {
        const float factor = applyExposureValue(1.0F, parameters.exposureStops);
        output = _mm256_mul_ps(output, _mm256_set_ps(1.0F, factor, factor, factor, 1.0F, factor, factor, factor));
    }

    if (parameters.contrastEnabled && (parameters.contrast != 1.0F || parameters.contrastPivot != 0.5F)) {
        const __m256 pivot = _mm256_set_ps(
            0.0F,
            parameters.contrastPivot,
            parameters.contrastPivot,
            parameters.contrastPivot,
            0.0F,
            parameters.contrastPivot,
            parameters.contrastPivot,
            parameters.contrastPivot);
        const __m256 contrast = _mm256_set_ps(
            1.0F,
            parameters.contrast,
            parameters.contrast,
            parameters.contrast,
            1.0F,
            parameters.contrast,
            parameters.contrast,
            parameters.contrast);
        output = _mm256_add_ps(_mm256_mul_ps(_mm256_sub_ps(output, pivot), contrast), pivot);
    }

    alignas(32) float values[8] {};
    _mm256_store_ps(values, output);

    for (std::size_t pixel = 0; pixel < 2U; ++pixel) {
        const std::size_t offset = pixel * rgbaChannelCount;
        const Rgb processed = processRgbScalarLike(
            Rgb { values[offset], values[offset + 1U], values[offset + 2U] },
            [&parameters]() {
                ProcessingParameters remaining = parameters;
                remaining.exposureEnabled = false;
                remaining.exposureStops = 0.0F;
                remaining.contrastEnabled = false;
                remaining.contrast = 1.0F;
                remaining.contrastPivot = 0.5F;
                return remaining;
            }());
        values[offset] = processed.r;
        values[offset + 1U] = processed.g;
        values[offset + 2U] = processed.b;
    }

    return _mm256_load_ps(values);
}

} // namespace

Frame processFrameAVX2Unchecked(FrameView input, const ProcessingParameters& parameters)
{
    Frame output(input.dimensions);
    MutableFrameView outputView = output.mutableView();

    for (std::uint32_t y = 0; y < input.dimensions.height; ++y) {
        const float* source = input.row(y);
        float* destination = outputView.row(y);
        std::uint32_t x = 0;
        for (; x + 1U < input.dimensions.width; x += 2U) {
            const std::size_t offset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const __m256 pixels = _mm256_loadu_ps(source + offset);
            _mm256_storeu_ps(destination + offset, processTwoPixelsAVX(pixels, parameters));
        }

        for (; x < input.dimensions.width; ++x) {
            const std::size_t offset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const Rgb processed = processRgbScalarLike(
                Rgb { source[offset], source[offset + 1U], source[offset + 2U] },
                parameters);
            destination[offset] = processed.r;
            destination[offset + 1U] = processed.g;
            destination[offset + 2U] = processed.b;
            destination[offset + 3U] = source[offset + 3U];
        }
    }

    return output;
}

} // namespace colorcore::processing::simd_detail
