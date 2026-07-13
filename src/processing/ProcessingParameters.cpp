#include "colorcore/processing/ProcessingParameters.hpp"

#include <cmath>
#include <string>

namespace colorcore::processing {

bool ProcessingParameters::isIdentity() const noexcept
{
    return (!exposureEnabled || exposureStops == 0.0F)
        && (!contrastEnabled || (contrast == 1.0F && contrastPivot == 0.5F))
        && (!curvesEnabled || curves.isIdentity())
        && (!saturationEnabled || saturation == 1.0F)
        && (!lutEnabled || !lut)
        && (!gammaEnabled || gamma == 1.0F)
        && !grayscaleEnabled;
}

std::optional<core::Error> validateProcessingParameters(const ProcessingParameters& parameters)
{
    if (!std::isfinite(parameters.exposureStops) || parameters.exposureStops < -5.0F || parameters.exposureStops > 5.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "Exposure must be between -5.0 and 5.0 stops.",
            std::to_string(parameters.exposureStops));
    }

    if (!std::isfinite(parameters.contrast) || parameters.contrast < 0.0F || parameters.contrast > 3.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "Contrast must be between 0.0 and 3.0.",
            std::to_string(parameters.contrast));
    }

    if (!std::isfinite(parameters.contrastPivot) || parameters.contrastPivot < 0.0F || parameters.contrastPivot > 1.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "Contrast pivot must be between 0.0 and 1.0.",
            std::to_string(parameters.contrastPivot));
    }

    if (!std::isfinite(parameters.saturation) || parameters.saturation < 0.0F || parameters.saturation > 3.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "Saturation must be between 0.0 and 3.0.",
            std::to_string(parameters.saturation));
    }

    if (!std::isfinite(parameters.lutStrength) || parameters.lutStrength < 0.0F || parameters.lutStrength > 1.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "LUT strength must be between 0.0 and 1.0.",
            std::to_string(parameters.lutStrength));
    }

    if (!std::isfinite(parameters.gamma) || parameters.gamma <= 0.0F || parameters.gamma > 5.0F) {
        return core::Error(
            core::ErrorCode::InvalidParameterError,
            "Gamma must be greater than 0.0 and no more than 5.0.",
            std::to_string(parameters.gamma));
    }

    return std::nullopt;
}

} // namespace colorcore::processing
