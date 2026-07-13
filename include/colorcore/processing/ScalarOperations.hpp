#pragma once

#include "colorcore/processing/ImageOperation.hpp"
#include "colorcore/processing/Rgb.hpp"

#include <memory>
#include <vector>

namespace colorcore::processing {

[[nodiscard]] float applyExposureValue(float value, float exposureStops) noexcept;
[[nodiscard]] float applyContrastValue(float value, float contrast, float pivot) noexcept;
[[nodiscard]] float luminance(Rgb color) noexcept;
[[nodiscard]] Rgb applySaturation(Rgb color, float saturation) noexcept;
[[nodiscard]] float applyGammaValue(float value, float gamma) noexcept;
[[nodiscard]] Rgb applyGrayscale(Rgb color) noexcept;

[[nodiscard]] std::vector<std::unique_ptr<ImageOperation>> createDefaultScalarOperations();

} // namespace colorcore::processing
