#include "colorcore/processing/ScalarOperations.hpp"

#include <algorithm>
#include <cstddef>
#include <cmath>

namespace colorcore::processing {
namespace {

void processRgbPixels(FrameView input, MutableFrameView output, auto transform)
{
    for (std::uint32_t y = 0; y < input.dimensions.height; ++y) {
        const float* source = input.row(y);
        float* destination = output.row(y);

        for (std::uint32_t x = 0; x < input.dimensions.width; ++x) {
            const std::size_t offset = static_cast<std::size_t>(x) * rgbaChannelCount;
            const Rgb transformed = transform(Rgb { source[offset], source[offset + 1U], source[offset + 2U] });

            destination[offset] = transformed.r;
            destination[offset + 1U] = transformed.g;
            destination[offset + 2U] = transformed.b;
            destination[offset + 3U] = source[offset + 3U];
        }
    }
}

class ExposureOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return Rgb {
                applyExposureValue(color.r, parameters.exposureStops),
                applyExposureValue(color.g, parameters.exposureStops),
                applyExposureValue(color.b, parameters.exposureStops)
            };
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Exposure";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.exposureEnabled && parameters.exposureStops != 0.0F;
    }
};

class ContrastOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return Rgb {
                applyContrastValue(color.r, parameters.contrast, parameters.contrastPivot),
                applyContrastValue(color.g, parameters.contrast, parameters.contrastPivot),
                applyContrastValue(color.b, parameters.contrast, parameters.contrastPivot)
            };
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Contrast";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.contrastEnabled && (parameters.contrast != 1.0F || parameters.contrastPivot != 0.5F);
    }
};

class SaturationOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return applySaturation(color, parameters.saturation);
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Saturation";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.saturationEnabled && parameters.saturation != 1.0F;
    }
};

class CurveOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return applyColorCurves(color, parameters.curves);
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Curves";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.curvesEnabled && !parameters.curves.isIdentity();
    }
};

class GammaOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return Rgb {
                applyGammaValue(color.r, parameters.gamma),
                applyGammaValue(color.g, parameters.gamma),
                applyGammaValue(color.b, parameters.gamma)
            };
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Gamma";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.gammaEnabled && parameters.gamma != 1.0F;
    }
};

class LutOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters& parameters) const override
    {
        processRgbPixels(input, output, [&parameters](Rgb color) {
            return parameters.lut->apply(color, parameters.lutStrength);
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "LUT";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.lutEnabled && parameters.lut.has_value();
    }
};

class GrayscaleOperation final : public ImageOperation {
public:
    void process(FrameView input, MutableFrameView output, const ProcessingParameters&) const override
    {
        processRgbPixels(input, output, [](Rgb color) {
            return applyGrayscale(color);
        });
    }

    [[nodiscard]] std::string_view name() const noexcept override
    {
        return "Grayscale";
    }

    [[nodiscard]] bool enabled(const ProcessingParameters& parameters) const noexcept override
    {
        return parameters.grayscaleEnabled;
    }
};

} // namespace

float applyExposureValue(float value, float exposureStops) noexcept
{
    return value * std::exp2(exposureStops);
}

float applyContrastValue(float value, float contrast, float pivot) noexcept
{
    return ((value - pivot) * contrast) + pivot;
}

float luminance(Rgb color) noexcept
{
    return (color.r * 0.2126F) + (color.g * 0.7152F) + (color.b * 0.0722F);
}

Rgb applySaturation(Rgb color, float saturation) noexcept
{
    const float gray = luminance(color);
    return Rgb {
        gray + (saturation * (color.r - gray)),
        gray + (saturation * (color.g - gray)),
        gray + (saturation * (color.b - gray))
    };
}

float applyGammaValue(float value, float gamma) noexcept
{
    if (value <= 0.0F) {
        return value;
    }

    return std::pow(value, 1.0F / gamma);
}

Rgb applyGrayscale(Rgb color) noexcept
{
    const float gray = luminance(color);
    return Rgb { gray, gray, gray };
}

std::vector<std::unique_ptr<ImageOperation>> createDefaultScalarOperations()
{
    std::vector<std::unique_ptr<ImageOperation>> operations;
    operations.reserve(7U);
    operations.push_back(std::make_unique<ExposureOperation>());
    operations.push_back(std::make_unique<ContrastOperation>());
    operations.push_back(std::make_unique<CurveOperation>());
    operations.push_back(std::make_unique<SaturationOperation>());
    operations.push_back(std::make_unique<LutOperation>());
    operations.push_back(std::make_unique<GammaOperation>());
    operations.push_back(std::make_unique<GrayscaleOperation>());
    return operations;
}

} // namespace colorcore::processing
