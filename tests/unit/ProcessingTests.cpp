#include "colorcore/core/Error.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/MultithreadedProcessor.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/ProcessingWorkspace.hpp"
#include "colorcore/processing/ScalarOperations.hpp"
#include "colorcore/threading/ThreadPool.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>

namespace {

[[nodiscard]] colorcore::processing::Frame makeOnePixelFrame(float r, float g, float b, float a = 1.0F)
{
    colorcore::processing::Frame frame(colorcore::processing::FrameDimensions { 1U, 1U });
    auto pixels = frame.mutablePixels();
    pixels[0] = r;
    pixels[1] = g;
    pixels[2] = b;
    pixels[3] = a;
    return frame;
}

} // namespace

TEST(ProcessingTests, ExposureUsesStopsFormula)
{
    EXPECT_FLOAT_EQ(colorcore::processing::applyExposureValue(0.25F, 2.0F), 1.0F);
    EXPECT_FLOAT_EQ(colorcore::processing::applyExposureValue(0.5F, -1.0F), 0.25F);
}

TEST(ProcessingTests, ContrastUsesPivotFormula)
{
    EXPECT_FLOAT_EQ(colorcore::processing::applyContrastValue(0.75F, 2.0F, 0.5F), 1.0F);
    EXPECT_FLOAT_EQ(colorcore::processing::applyContrastValue(0.25F, 2.0F, 0.5F), 0.0F);
}

TEST(ProcessingTests, SaturationUsesDocumentedLuminance)
{
    const colorcore::processing::Rgb input { 1.0F, 0.0F, 0.0F };
    const auto output = colorcore::processing::applySaturation(input, 0.0F);

    EXPECT_NEAR(output.r, 0.2126F, 0.0001F);
    EXPECT_NEAR(output.g, 0.2126F, 0.0001F);
    EXPECT_NEAR(output.b, 0.2126F, 0.0001F);
}

TEST(ProcessingTests, GammaHandlesZeroAndNegativeValuesSafely)
{
    EXPECT_FLOAT_EQ(colorcore::processing::applyGammaValue(0.0F, 2.2F), 0.0F);
    EXPECT_FLOAT_EQ(colorcore::processing::applyGammaValue(-0.25F, 2.2F), -0.25F);
    EXPECT_NEAR(colorcore::processing::applyGammaValue(0.25F, 2.0F), 0.5F, 0.0001F);
}

TEST(ProcessingTests, GrayscaleUsesLuminance)
{
    const colorcore::processing::Rgb input { 0.0F, 1.0F, 0.0F };
    const auto output = colorcore::processing::applyGrayscale(input);

    EXPECT_NEAR(output.r, 0.7152F, 0.0001F);
    EXPECT_NEAR(output.g, 0.7152F, 0.0001F);
    EXPECT_NEAR(output.b, 0.7152F, 0.0001F);
}

TEST(ProcessingTests, IdentityParametersPreserveFrame)
{
    const auto input = makeOnePixelFrame(0.2F, 0.4F, 0.6F, 0.8F);
    const colorcore::processing::ProcessingParameters parameters;
    const colorcore::processing::ProcessingGraph graph;

    const auto result = graph.process(input.view(), parameters);

    ASSERT_TRUE(result) << result.error().message();
    const auto pixels = result.value().pixels();
    EXPECT_FLOAT_EQ(pixels[0], 0.2F);
    EXPECT_FLOAT_EQ(pixels[1], 0.4F);
    EXPECT_FLOAT_EQ(pixels[2], 0.6F);
    EXPECT_FLOAT_EQ(pixels[3], 0.8F);
}

TEST(ProcessingTests, InvalidGammaIsReported)
{
    const auto input = makeOnePixelFrame(0.2F, 0.4F, 0.6F);
    colorcore::processing::ProcessingParameters parameters;
    parameters.gamma = 0.0F;
    const colorcore::processing::ProcessingGraph graph;

    const auto result = graph.process(input.view(), parameters);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(ProcessingTests, RepeatedProcessingIsDeterministic)
{
    const auto input = makeOnePixelFrame(0.2F, 0.4F, 0.6F);
    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 1.0F;
    parameters.contrast = 1.2F;
    parameters.saturation = 0.75F;
    parameters.gamma = 1.1F;
    const colorcore::processing::ProcessingGraph graph;

    const auto first = graph.process(input.view(), parameters);
    const auto second = graph.process(input.view(), parameters);

    ASSERT_TRUE(first) << first.error().message();
    ASSERT_TRUE(second) << second.error().message();
    const auto firstPixels = first.value().pixels();
    const auto secondPixels = second.value().pixels();
    ASSERT_EQ(firstPixels.size(), secondPixels.size());
    for (std::size_t index = 0; index < firstPixels.size(); ++index) {
        EXPECT_FLOAT_EQ(firstPixels[index], secondPixels[index]);
    }
}

TEST(ProcessingTests, WorkspaceReusesBuffersForSameDimensions)
{
    const auto input = makeOnePixelFrame(0.2F, 0.4F, 0.6F);
    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 1.0F;
    const colorcore::processing::ProcessingGraph graph;
    colorcore::processing::ProcessingWorkspace workspace;

    const auto first = graph.process(input.view(), parameters, workspace);
    ASSERT_TRUE(first) << first.error().message();
    const std::size_t bytesAfterFirstRun = workspace.allocatedBytes();

    const auto second = graph.process(input.view(), parameters, workspace);
    ASSERT_TRUE(second) << second.error().message();

    EXPECT_EQ(workspace.allocatedBytes(), bytesAfterFirstRun);
}

TEST(ProcessingTests, MultithreadedScalarMatchesScalarGraph)
{
    colorcore::processing::Frame input(colorcore::processing::FrameDimensions { 17U, 9U });
    auto pixels = input.mutablePixels();
    for (std::size_t index = 0; index < pixels.size(); index += colorcore::processing::rgbaChannelCount) {
        const float base = static_cast<float>(index % 23U) / 23.0F;
        pixels[index] = base;
        pixels[index + 1U] = base * 0.5F;
        pixels[index + 2U] = 1.0F - base;
        pixels[index + 3U] = 1.0F;
    }

    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 0.5F;
    parameters.contrast = 1.3F;
    parameters.saturation = 0.7F;
    parameters.gamma = 1.2F;
    parameters.grayscaleEnabled = true;

    const colorcore::processing::ProcessingGraph graph;
    const auto scalar = graph.process(input.view(), parameters);
    ASSERT_TRUE(scalar) << scalar.error().message();

    colorcore::threading::ThreadPool pool(2U, 16U);
    const auto threaded = colorcore::processing::processFrameMultithreaded(
        input.view(),
        parameters,
        pool,
        colorcore::threading::TileSize { 5U, 4U });
    ASSERT_TRUE(threaded) << threaded.error().message();

    const auto scalarPixels = scalar.value().pixels();
    const auto threadedPixels = threaded.value().pixels();
    ASSERT_EQ(scalarPixels.size(), threadedPixels.size());
    for (std::size_t index = 0; index < scalarPixels.size(); ++index) {
        EXPECT_NEAR(scalarPixels[index], threadedPixels[index], 0.00001F);
    }
}
