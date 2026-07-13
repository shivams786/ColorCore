#include "colorcore/media/VideoTypes.hpp"
#include "colorcore/processing/ColorConversion.hpp"
#include "colorcore/scopes/ScopeAnalyzer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stop_token>
#include <vector>

namespace {

void setPixel(colorcore::processing::Frame& frame, std::uint32_t x, std::uint32_t y, float red, float green,
              float blue) {
    auto view = frame.mutableView();
    float* row = view.row(y);
    const std::size_t index = static_cast<std::size_t>(x) * colorcore::processing::rgbaChannelCount;
    row[index] = red;
    row[index + 1U] = green;
    row[index + 2U] = blue;
    row[index + 3U] = 1.0F;
}

void fillFrame(colorcore::processing::Frame& frame, float red, float green, float blue) {
    const auto dimensions = frame.dimensions();
    for (std::uint32_t y = 0; y < dimensions.height; ++y) {
        for (std::uint32_t x = 0; x < dimensions.width; ++x) {
            setPixel(frame, x, y, red, green, blue);
        }
    }
}

[[nodiscard]] colorcore::scopes::ScopeSettings testSettings() {
    colorcore::scopes::ScopeSettings settings{};
    settings.histogramBins = 256U;
    settings.maximumAnalysisWidth = 256U;
    settings.maximumAnalysisHeight = 256U;
    settings.waveformWidth = 32U;
    settings.waveformHeight = 16U;
    settings.paradeWidth = 48U;
    settings.paradeHeight = 16U;
    return settings;
}

[[nodiscard]] bool hasNonZeroInRegion(const colorcore::scopes::ScopeRaster& raster, std::uint32_t xBegin,
                                      std::uint32_t xEnd, std::uint32_t yBegin, std::uint32_t yEnd) {
    for (std::uint32_t y = yBegin; y < yEnd; ++y) {
        for (std::uint32_t x = xBegin; x < xEnd; ++x) {
            if (raster.valueAt(x, y) > 0.0F) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST(Scopes, HistogramCountsSolidColorSamples) {
    colorcore::processing::Frame frame({2U, 2U});
    fillFrame(frame, 1.0F, 0.0F, 0.0F);

    const auto result = colorcore::scopes::computeHistogramScalar(frame.view(), testSettings());

    ASSERT_TRUE(result);
    EXPECT_EQ(result.value().sampleCount(), std::uint64_t{4U});
    EXPECT_EQ(result.value().red[255U], std::uint64_t{4U});
    EXPECT_EQ(result.value().green[0U], std::uint64_t{4U});
    EXPECT_EQ(result.value().blue[0U], std::uint64_t{4U});
}

TEST(Scopes, HistogramSeparatesRgbChannels) {
    colorcore::processing::Frame frame({3U, 1U});
    setPixel(frame, 0U, 0U, 1.0F, 0.0F, 0.0F);
    setPixel(frame, 1U, 0U, 0.0F, 1.0F, 0.0F);
    setPixel(frame, 2U, 0U, 0.0F, 0.0F, 1.0F);

    const auto result = colorcore::scopes::computeHistogramScalar(frame.view(), testSettings());

    ASSERT_TRUE(result);
    EXPECT_EQ(result.value().sampleCount(), std::uint64_t{3U});
    EXPECT_EQ(result.value().red[255U], std::uint64_t{1U});
    EXPECT_EQ(result.value().green[255U], std::uint64_t{1U});
    EXPECT_EQ(result.value().blue[255U], std::uint64_t{1U});
}

TEST(Scopes, HistogramHandlesGrayscaleRamp) {
    colorcore::processing::Frame frame({256U, 1U});
    for (std::uint32_t x = 0; x < 256U; ++x) {
        const float value = static_cast<float>(x) / 255.0F;
        setPixel(frame, x, 0U, value, value, value);
    }

    const auto result = colorcore::scopes::computeHistogramScalar(frame.view(), testSettings());

    ASSERT_TRUE(result);
    EXPECT_EQ(result.value().sampleCount(), std::uint64_t{256U});
    EXPECT_TRUE(std::all_of(result.value().luminance.begin(), result.value().luminance.end(),
                            [](std::uint64_t count) { return count == std::uint64_t{1U}; }));
}

TEST(Scopes, ThreadedHistogramMatchesScalar) {
    colorcore::processing::Frame frame({17U, 11U});
    for (std::uint32_t y = 0; y < frame.dimensions().height; ++y) {
        for (std::uint32_t x = 0; x < frame.dimensions().width; ++x) {
            setPixel(frame, x, y, static_cast<float>(x) / 16.0F, static_cast<float>(y) / 10.0F,
                     static_cast<float>((x + y) % 9U) / 8.0F);
        }
    }

    colorcore::threading::ThreadPool threadPool(2U);
    const auto scalar = colorcore::scopes::computeHistogramScalar(frame.view(), testSettings());
    const auto threaded = colorcore::scopes::computeHistogramThreaded(frame.view(), testSettings(), threadPool);

    ASSERT_TRUE(scalar);
    ASSERT_TRUE(threaded);
    EXPECT_EQ(threaded.value().luminance, scalar.value().luminance);
    EXPECT_EQ(threaded.value().red, scalar.value().red);
    EXPECT_EQ(threaded.value().green, scalar.value().green);
    EXPECT_EQ(threaded.value().blue, scalar.value().blue);
}

TEST(Scopes, VideoFrameFeedsScopeAnalysis) {
    colorcore::media::VideoFrame videoFrame{
        colorcore::media::ImageDimensions{2U, 2U},
        std::vector<std::uint8_t>{
            255U,
            0U,
            0U,
            255U,
            0U,
            255U,
            0U,
            255U,
            0U,
            0U,
            255U,
            255U,
            255U,
            255U,
            255U,
            255U,
        },
        colorcore::media::VideoTimestamp{},
        7U,
        false,
    };

    auto frame = colorcore::processing::videoFrameToFloatFrame(videoFrame);
    ASSERT_TRUE(frame) << frame.error().message();

    const auto scopes = colorcore::scopes::analyzeScopesScalar(frame.value().view(), testSettings());

    ASSERT_TRUE(scopes) << scopes.error().message();
    EXPECT_EQ(scopes.value().histogram.sampleCount(), std::uint64_t{4U});
    EXPECT_EQ(scopes.value().histogram.red[255U], std::uint64_t{2U});
    EXPECT_EQ(scopes.value().histogram.green[255U], std::uint64_t{2U});
    EXPECT_EQ(scopes.value().histogram.blue[255U], std::uint64_t{2U});
}

TEST(Scopes, WaveformRasterStaysWithinBounds) {
    colorcore::processing::Frame frame({4U, 2U});
    fillFrame(frame, 1.0F, 1.0F, 1.0F);

    const auto waveform = colorcore::scopes::computeWaveformScalar(frame.view(), testSettings());

    ASSERT_TRUE(waveform);
    EXPECT_EQ(waveform.value().width, 32U);
    EXPECT_EQ(waveform.value().height, 16U);
    EXPECT_EQ(waveform.value().intensity.size(), std::size_t{512U});
    EXPECT_TRUE(std::all_of(waveform.value().intensity.begin(), waveform.value().intensity.end(),
                            [](float value) { return value >= 0.0F && value <= 1.0F; }));
}

TEST(Scopes, RgbParadePlacesChannelsInSeparateRegions) {
    colorcore::processing::Frame frame({2U, 1U});
    fillFrame(frame, 1.0F, 0.0F, 0.0F);

    const auto parade = colorcore::scopes::computeRgbParadeScalar(frame.view(), testSettings());

    ASSERT_TRUE(parade);
    EXPECT_TRUE(hasNonZeroInRegion(parade.value(), 0U, 16U, 0U, 1U));
    EXPECT_TRUE(hasNonZeroInRegion(parade.value(), 16U, 32U, 15U, 16U));
    EXPECT_TRUE(hasNonZeroInRegion(parade.value(), 32U, 48U, 15U, 16U));
}

TEST(Scopes, CancellationReportsError) {
    colorcore::processing::Frame frame({8U, 8U});
    fillFrame(frame, 0.25F, 0.5F, 0.75F);

    std::stop_source stopSource;
    stopSource.request_stop();
    const auto result = colorcore::scopes::analyzeScopesScalar(frame.view(), testSettings(), stopSource.get_token());

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::ProcessingCancelledError);
}
