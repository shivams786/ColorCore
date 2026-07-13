#include "SimdProcessorInternal.hpp"

#include <smmintrin.h>

#include <cstddef>

namespace colorcore::processing::simd_detail {
namespace {

[[nodiscard]] __m128 blendAlphaFromOriginal(__m128 processed, __m128 original) noexcept
{
    return _mm_blend_ps(processed, original, 0b1000);
}

[[nodiscard]] __m128 processPixelSSE(__m128 pixel, const ProcessingParameters& parameters)
{
    __m128 output = pixel;

    if (parameters.exposureEnabled && parameters.exposureStops != 0.0F) {
        const float factor = applyExposureValue(1.0F, parameters.exposureStops);
        output = _mm_mul_ps(output, _mm_set_ps(1.0F, factor, factor, factor));
    }

    if (parameters.contrastEnabled && (parameters.contrast != 1.0F || parameters.contrastPivot != 0.5F)) {
        const __m128 pivot = _mm_set_ps(0.0F, parameters.contrastPivot, parameters.contrastPivot, parameters.contrastPivot);
        const __m128 contrast = _mm_set_ps(1.0F, parameters.contrast, parameters.contrast, parameters.contrast);
        output = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(output, pivot), contrast), pivot);
    }

    if ((parameters.curvesEnabled && !parameters.curves.isIdentity()) || (parameters.lutEnabled && parameters.lut)) {
        alignas(16) float values[4] {};
        _mm_store_ps(values, output);
        const Rgb processed = processRgbScalarLike(
            Rgb { values[0], values[1], values[2] },
            ProcessingParameters {
                false,
                0.0F,
                false,
                1.0F,
                0.5F,
                true,
                parameters.curves,
                parameters.saturationEnabled,
                parameters.saturation,
                parameters.lutEnabled,
                parameters.lut,
                parameters.lutStrength,
                parameters.gammaEnabled,
                parameters.gamma,
                parameters.grayscaleEnabled });
        output = _mm_set_ps(values[3], processed.b, processed.g, processed.r);
        return output;
    }

    if (parameters.saturationEnabled && parameters.saturation != 1.0F) {
        alignas(16) float values[4] {};
        _mm_store_ps(values, output);
        const float gray = luminance(Rgb { values[0], values[1], values[2] });
        const __m128 grayVector = _mm_set_ps(values[3], gray, gray, gray);
        const __m128 saturation = _mm_set_ps(1.0F, parameters.saturation, parameters.saturation, parameters.saturation);
        output = blendAlphaFromOriginal(_mm_add_ps(grayVector, _mm_mul_ps(saturation, _mm_sub_ps(output, grayVector))), pixel);
    }

    if (parameters.gammaEnabled && parameters.gamma != 1.0F) {
        alignas(16) float values[4] {};
        _mm_store_ps(values, output);
        values[0] = applyGammaValue(values[0], parameters.gamma);
        values[1] = applyGammaValue(values[1], parameters.gamma);
        values[2] = applyGammaValue(values[2], parameters.gamma);
        output = _mm_load_ps(values);
    }

    if (parameters.grayscaleEnabled) {
        alignas(16) float values[4] {};
        _mm_store_ps(values, output);
        const float gray = luminance(Rgb { values[0], values[1], values[2] });
        output = _mm_set_ps(values[3], gray, gray, gray);
    }

    return output;
}

} // namespace

Frame processFrameSSE41Unchecked(FrameView input, const ProcessingParameters& parameters)
{
    Frame output(input.dimensions);
    MutableFrameView outputView = output.mutableView();

    for (std::uint32_t y = 0; y < input.dimensions.height; ++y) {
        const float* source = input.row(y);
        float* destination = outputView.row(y);
        for (std::uint32_t x = 0; x < input.dimensions.width; ++x) {
            const std::size_t offset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const __m128 pixel = _mm_loadu_ps(source + offset);
            _mm_storeu_ps(destination + offset, processPixelSSE(pixel, parameters));
        }
    }

    return output;
}

} // namespace colorcore::processing::simd_detail
