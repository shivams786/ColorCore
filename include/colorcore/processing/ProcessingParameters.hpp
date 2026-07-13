#pragma once

#include "colorcore/core/Error.hpp"
#include "colorcore/processing/Curve.hpp"
#include "colorcore/processing/Lut.hpp"

#include <optional>

namespace colorcore::processing {

struct ProcessingParameters final {
    bool exposureEnabled = true;
    float exposureStops = 0.0F;

    bool contrastEnabled = true;
    float contrast = 1.0F;
    float contrastPivot = 0.5F;

    bool curvesEnabled = false;
    ColorCurves curves;

    bool saturationEnabled = true;
    float saturation = 1.0F;

    bool lutEnabled = false;
    std::optional<CubeLut> lut;
    float lutStrength = 1.0F;

    bool gammaEnabled = true;
    float gamma = 1.0F;

    bool grayscaleEnabled = false;

    [[nodiscard]] bool isIdentity() const noexcept;
};

[[nodiscard]] std::optional<core::Error> validateProcessingParameters(const ProcessingParameters& parameters);

} // namespace colorcore::processing
