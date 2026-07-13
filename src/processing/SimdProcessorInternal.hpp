#pragma once

#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/ScalarOperations.hpp"

namespace colorcore::processing::simd_detail {

[[nodiscard]] inline Rgb processRgbScalarLike(Rgb color, const ProcessingParameters& parameters)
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

Frame processFrameSSE41Unchecked(FrameView input, const ProcessingParameters& parameters);
Frame processFrameAVX2Unchecked(FrameView input, const ProcessingParameters& parameters);

} // namespace colorcore::processing::simd_detail
