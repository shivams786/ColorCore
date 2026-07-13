#include "colorcore/diagnostics/CpuFeatures.hpp"
#include "colorcore/processing/ProcessingBackend.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/SimdProcessor.hpp"

#include <gtest/gtest.h>

#include <cstddef>

namespace {

[[nodiscard]] colorcore::processing::Frame makePatternFrame() {
    colorcore::processing::Frame frame(colorcore::processing::FrameDimensions{9U, 5U});
    auto pixels = frame.mutablePixels();
    for (std::size_t index = 0; index < pixels.size(); index += colorcore::processing::rgbaChannelCount) {
        const float seed = static_cast<float>((index / colorcore::processing::rgbaChannelCount) % 17U) / 17.0F;
        pixels[index] = seed;
        pixels[index + 1U] = 1.0F - seed;
        pixels[index + 2U] = seed * 0.25F;
        pixels[index + 3U] = 1.0F;
    }
    return frame;
}

[[nodiscard]] colorcore::processing::ProcessingParameters makeParameters() {
    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 0.75F;
    parameters.contrast = 1.25F;
    parameters.saturation = 0.8F;
    parameters.gamma = 1.15F;
    parameters.grayscaleEnabled = false;
    return parameters;
}

void expectFramesNear(const colorcore::processing::Frame& expected, const colorcore::processing::Frame& actual) {
    const auto expectedPixels = expected.pixels();
    const auto actualPixels = actual.pixels();
    ASSERT_EQ(expectedPixels.size(), actualPixels.size());
    for (std::size_t index = 0; index < expectedPixels.size(); ++index) {
        EXPECT_NEAR(expectedPixels[index], actualPixels[index], 0.0001F);
    }
}

} // namespace

TEST(SimdTests, AutomaticFallsBackToScalarWhenNoFeaturesAreAvailable) {
    const auto input = makePatternFrame();
    const auto parameters = makeParameters();
    const colorcore::processing::ProcessingGraph graph;
    const auto scalar = graph.process(input.view(), parameters);
    ASSERT_TRUE(scalar) << scalar.error().message();

    const auto automatic = colorcore::processing::processFrameWithBackend(
        input.view(), parameters, colorcore::processing::ProcessingBackend::Automatic,
        colorcore::diagnostics::CpuFeatures(false, false));

    ASSERT_TRUE(automatic) << automatic.error().message();
    expectFramesNear(scalar.value(), automatic.value());
}

TEST(SimdTests, ExplicitUnsupportedBackendsFallBackSafely) {
    const auto input = makePatternFrame();
    const auto parameters = makeParameters();

    const auto avx2 = colorcore::processing::processFrameWithBackend(input.view(), parameters,
                                                                     colorcore::processing::ProcessingBackend::AVX2,
                                                                     colorcore::diagnostics::CpuFeatures(false, false));

    ASSERT_TRUE(avx2) << avx2.error().message();
}

TEST(SimdTests, AutomaticPrefersMeasuredStableSSEWhenBothSimdBackendsAreAvailable) {
    const auto selected = colorcore::processing::selectBackend(colorcore::processing::ProcessingBackend::Automatic,
                                                               colorcore::diagnostics::CpuFeatures(true, true));

    EXPECT_EQ(selected, colorcore::processing::ProcessingBackend::SSE41);
}

TEST(SimdTests, CpuFeatureDetectionDoesNotThrow) {
    const auto features = colorcore::diagnostics::detectCpuFeatures();
    static_cast<void>(features.supportsSSE41());
    static_cast<void>(features.supportsAVX2());
}

TEST(SimdTests, SupportedSimdBackendsMatchScalar) {
    const auto features = colorcore::diagnostics::detectCpuFeatures();
    const auto input = makePatternFrame();
    const auto parameters = makeParameters();
    const colorcore::processing::ProcessingGraph graph;
    const auto scalar = graph.process(input.view(), parameters);
    ASSERT_TRUE(scalar) << scalar.error().message();

    if (features.supportsSSE41()) {
        const auto sse = colorcore::processing::processFrameWithBackend(
            input.view(), parameters, colorcore::processing::ProcessingBackend::SSE41, features);
        ASSERT_TRUE(sse) << sse.error().message();
        expectFramesNear(scalar.value(), sse.value());
    }

    if (features.supportsAVX2()) {
        const auto avx2 = colorcore::processing::processFrameWithBackend(
            input.view(), parameters, colorcore::processing::ProcessingBackend::AVX2, features);
        ASSERT_TRUE(avx2) << avx2.error().message();
        expectFramesNear(scalar.value(), avx2.value());
    }
}
