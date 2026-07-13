#include "colorcore/export/ExportManager.hpp"
#include "colorcore/media/ProxyManager.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"

#include <gtest/gtest.h>

#include <opencv2/imgcodecs.hpp>

extern "C" {
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
}

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stop_token>
#include <string>
#include <system_error>
#include <vector>

namespace {

class TempFile final {
public:
    explicit TempFile(std::string filename) : path_(std::filesystem::current_path() / std::move(filename)) {
        cleanup();
    }

    ~TempFile() {
        cleanup();
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

    [[nodiscard]] std::filesystem::path temporaryPath() const {
        std::filesystem::path temporary = path_;
        temporary += ".tmp";
        return temporary;
    }

private:
    void cleanup() const {
        std::error_code error;
        std::filesystem::remove(path_, error);
        std::filesystem::remove(temporaryPath(), error);
    }

    std::filesystem::path path_;
};

[[nodiscard]] colorcore::processing::Frame makeSolidFrame(std::uint32_t width, std::uint32_t height,
                                                          std::array<float, 4> color) {
    colorcore::processing::Frame frame(colorcore::processing::FrameDimensions{width, height});
    auto pixels = frame.mutablePixels();
    const std::size_t pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t pixel = 0; pixel < pixelCount; ++pixel) {
        const std::size_t offset = pixel * colorcore::processing::rgbaChannelCount;
        pixels[offset] = color[0];
        pixels[offset + 1U] = color[1];
        pixels[offset + 2U] = color[2];
        pixels[offset + 3U] = color[3];
    }
    return frame;
}

bool writeTinyRawVideo(const std::filesystem::path& path, int width, int height, std::size_t frameCount) {
    AVFormatContext* rawFormat = nullptr;
    const std::string pathString = path.string();
    if (avformat_alloc_output_context2(&rawFormat, nullptr, "nut", pathString.c_str()) < 0 || rawFormat == nullptr) {
        return false;
    }

    struct FormatCleanup final {
        AVFormatContext* context = nullptr;
        ~FormatCleanup() {
            if (context != nullptr) {
                if ((context->oformat->flags & AVFMT_NOFILE) == 0 && context->pb != nullptr) {
                    avio_closep(&context->pb);
                }
                avformat_free_context(context);
            }
        }
    } cleanup{rawFormat};

    AVStream* stream = avformat_new_stream(rawFormat, nullptr);
    if (stream == nullptr) {
        return false;
    }

    stream->time_base = AVRational{1, 12};
    stream->avg_frame_rate = AVRational{12, 1};
    stream->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
    stream->codecpar->codec_id = AV_CODEC_ID_RAWVIDEO;
    stream->codecpar->format = AV_PIX_FMT_BGR24;
    stream->codecpar->width = width;
    stream->codecpar->height = height;

    if ((rawFormat->oformat->flags & AVFMT_NOFILE) == 0) {
        if (avio_open(&rawFormat->pb, pathString.c_str(), AVIO_FLAG_WRITE) < 0) {
            return false;
        }
    }

    if (avformat_write_header(rawFormat, nullptr) < 0) {
        return false;
    }

    const std::size_t frameBytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3U;
    std::vector<std::uint8_t> frame(frameBytes, 0U);

    for (std::size_t frameIndex = 0; frameIndex < frameCount; ++frameIndex) {
        for (std::size_t index = 0; index < frame.size(); ++index) {
            frame[index] = static_cast<std::uint8_t>((index + frameIndex * 17U) % 255U);
        }

        AVPacket packet{};
        packet.data = frame.data();
        packet.size = static_cast<int>(frame.size());
        packet.stream_index = stream->index;
        packet.pts = static_cast<std::int64_t>(frameIndex);
        packet.dts = static_cast<std::int64_t>(frameIndex);
        packet.duration = 1;
        packet.flags = AV_PKT_FLAG_KEY;

        if (av_interleaved_write_frame(rawFormat, &packet) < 0) {
            return false;
        }
    }

    return av_write_trailer(rawFormat) >= 0;
}

void skipIfH264Unavailable(const colorcore::core::Error& error) {
    if (error.code() == colorcore::core::ErrorCode::VideoEncodeError &&
        error.message().find("H.264 encoder") != std::string::npos) {
        GTEST_SKIP() << error.message();
    }
}

[[nodiscard]] bool hasExrWriter() {
    try {
        return cv::haveImageWriter(".exr");
    } catch (const cv::Exception&) {
        return false;
    }
}

} // namespace

TEST(ImageExportTests, RecognizesExrExtension) {
    const auto format = colorcore::exporting::imageExportFormatFromPath("output.exr");

    ASSERT_TRUE(format.has_value());
    EXPECT_EQ(*format, colorcore::exporting::ImageExportFormat::Exr);
}

TEST(ImageExportTests, WritesProcessedPng) {
    TempFile output("colorcore_export_processed.png");
    colorcore::processing::Frame input = makeSolidFrame(1U, 1U, {0.25F, 0.0F, 0.0F, 1.0F});

    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 1.0F;
    colorcore::processing::ProcessingGraph graph;
    auto processedResult = graph.process(input.view(), parameters);
    ASSERT_TRUE(processedResult) << processedResult.error().message();

    const auto exportResult = colorcore::exporting::exportImage(
        processedResult.value().view(),
        colorcore::exporting::ImageExportSettings{output.path(), colorcore::exporting::ImageExportFormat::Png, 95, true,
                                                  std::nullopt});

    ASSERT_TRUE(exportResult) << exportResult.error().message();
    const cv::Mat image = cv::imread(output.path().string(), cv::IMREAD_UNCHANGED);
    ASSERT_FALSE(image.empty());
    ASSERT_EQ(image.cols, 1);
    ASSERT_EQ(image.rows, 1);
    ASSERT_EQ(image.channels(), 4);
    const cv::Vec4b pixel = image.at<cv::Vec4b>(0, 0);
    EXPECT_NEAR(pixel[2], 128, 1);
    EXPECT_EQ(exportResult.value().dimensions.width, 1U);
    EXPECT_EQ(exportResult.value().dimensions.height, 1U);
}

TEST(ImageExportTests, WritesFloatExrWhenCodecIsAvailable) {
    if (!hasExrWriter()) {
        GTEST_SKIP() << "OpenCV EXR writer is unavailable in this environment";
    }

    TempFile output("colorcore_export_float.exr");
    colorcore::processing::Frame input = makeSolidFrame(1U, 1U, {1.25F, 0.5F, 0.125F, 1.0F});

    const auto exportResult = colorcore::exporting::exportImage(
        input.view(), colorcore::exporting::ImageExportSettings{
                          output.path(), colorcore::exporting::ImageExportFormat::Exr, 95, true, std::nullopt});

    ASSERT_TRUE(exportResult) << exportResult.error().message();
    const cv::Mat image = cv::imread(output.path().string(), cv::IMREAD_UNCHANGED);
    ASSERT_FALSE(image.empty());
    ASSERT_EQ(image.cols, 1);
    ASSERT_EQ(image.rows, 1);
    ASSERT_EQ(image.channels(), 3);
    ASSERT_EQ(image.depth(), CV_32F);

    const cv::Vec3f pixel = image.at<cv::Vec3f>(0, 0);
    EXPECT_NEAR(pixel[2], 1.25F, 0.001F);
    EXPECT_NEAR(pixel[1], 0.5F, 0.001F);
    EXPECT_NEAR(pixel[0], 0.125F, 0.001F);
    EXPECT_EQ(exportResult.value().dimensions.width, 1U);
    EXPECT_EQ(exportResult.value().dimensions.height, 1U);
}

TEST(ImageExportTests, ResizesOutputDimensions) {
    TempFile output("colorcore_export_resized.png");
    colorcore::processing::Frame input = makeSolidFrame(2U, 2U, {0.2F, 0.4F, 0.6F, 1.0F});

    const auto exportResult = colorcore::exporting::exportImage(
        input.view(),
        colorcore::exporting::ImageExportSettings{output.path(), colorcore::exporting::ImageExportFormat::Png, 95, true,
                                                  colorcore::processing::FrameDimensions{4U, 2U}});

    ASSERT_TRUE(exportResult) << exportResult.error().message();
    const cv::Mat image = cv::imread(output.path().string(), cv::IMREAD_UNCHANGED);
    ASSERT_FALSE(image.empty());
    EXPECT_EQ(image.cols, 4);
    EXPECT_EQ(image.rows, 2);
    EXPECT_EQ(exportResult.value().dimensions.width, 4U);
    EXPECT_EQ(exportResult.value().dimensions.height, 2U);
}

TEST(ImageExportTests, RejectsInvalidPathAndOverwriteWithoutPermission) {
    TempFile output("colorcore_export_overwrite.png");
    colorcore::processing::Frame input = makeSolidFrame(1U, 1U, {0.0F, 0.0F, 0.0F, 1.0F});
    {
        std::ofstream existing(output.path(), std::ios::binary);
        existing << "occupied";
    }

    const auto overwriteResult = colorcore::exporting::exportImage(
        input.view(), colorcore::exporting::ImageExportSettings{
                          output.path(), colorcore::exporting::ImageExportFormat::Png, 95, false, std::nullopt});
    ASSERT_FALSE(overwriteResult);
    EXPECT_EQ(overwriteResult.error().code(), colorcore::core::ErrorCode::FileOpenError);

    const auto invalidResult =
        colorcore::exporting::exportImage(input.view(), colorcore::exporting::ImageExportSettings{});
    ASSERT_FALSE(invalidResult);
    EXPECT_EQ(invalidResult.error().code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(VideoExportTests, WritesOpenableH264Mp4AndReportsFrameCount) {
    TempFile source("colorcore_export_source.nut");
    TempFile output("colorcore_export_output.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 5U));

    std::vector<colorcore::exporting::VideoExportProgress> progress;
    colorcore::exporting::VideoExportSettings settings;
    settings.sourcePath = source.path();
    settings.outputPath = output.path();
    settings.allowOverwrite = true;
    settings.crf = 30;
    settings.processingParameters.grayscaleEnabled = true;

    const auto result =
        colorcore::exporting::exportVideo(settings, {}, [&progress](const auto& value) { progress.push_back(value); });
    if (!result) {
        skipIfH264Unavailable(result.error());
    }
    ASSERT_TRUE(result) << result.error().message();

    EXPECT_TRUE(std::filesystem::exists(output.path()));
    EXPECT_EQ(result.value().processedFrameCount, 5U);
    EXPECT_EQ(result.value().dimensions.width, 64U);
    EXPECT_EQ(result.value().dimensions.height, 36U);
    ASSERT_FALSE(progress.empty());
    EXPECT_TRUE(progress.back().complete);

    const auto infoResult = colorcore::media::readVideoInfo(output.path());
    ASSERT_TRUE(infoResult) << infoResult.error().message();
    EXPECT_EQ(infoResult.value().dimensions.width, 64U);
    EXPECT_EQ(infoResult.value().dimensions.height, 36U);
}

TEST(VideoExportTests, WritesCustomOutputDimensions) {
    TempFile source("colorcore_export_resize_source.nut");
    TempFile output("colorcore_export_resize_output.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 3U));

    colorcore::exporting::VideoExportSettings settings;
    settings.sourcePath = source.path();
    settings.outputPath = output.path();
    settings.allowOverwrite = true;
    settings.crf = 30;
    settings.outputDimensions = colorcore::media::ImageDimensions{32U, 18U};

    const auto result = colorcore::exporting::exportVideo(settings);
    if (!result) {
        skipIfH264Unavailable(result.error());
    }
    ASSERT_TRUE(result) << result.error().message();

    EXPECT_TRUE(std::filesystem::exists(output.path()));
    EXPECT_EQ(result.value().processedFrameCount, 3U);
    EXPECT_EQ(result.value().dimensions.width, 32U);
    EXPECT_EQ(result.value().dimensions.height, 18U);

    const auto infoResult = colorcore::media::readVideoInfo(output.path());
    ASSERT_TRUE(infoResult) << infoResult.error().message();
    EXPECT_EQ(infoResult.value().dimensions.width, 32U);
    EXPECT_EQ(infoResult.value().dimensions.height, 18U);
}

TEST(VideoExportTests, CancellationRemovesTemporaryOutput) {
    TempFile source("colorcore_export_cancel_source.nut");
    TempFile output("colorcore_export_cancel.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 5U));

    std::stop_source stopSource;
    stopSource.request_stop();

    colorcore::exporting::VideoExportSettings settings;
    settings.sourcePath = source.path();
    settings.outputPath = output.path();
    settings.allowOverwrite = true;

    const auto result = colorcore::exporting::exportVideo(settings, stopSource.get_token());
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::ProcessingCancelledError);
    EXPECT_FALSE(std::filesystem::exists(output.path()));
    EXPECT_FALSE(std::filesystem::exists(output.temporaryPath()));
}

TEST(VideoExportTests, RejectsInvalidOutputPathAndOverwriteWithoutPermission) {
    TempFile source("colorcore_export_validation_source.nut");
    TempFile output("colorcore_export_existing.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 2U));
    {
        std::ofstream existing(output.path(), std::ios::binary);
        existing << "occupied";
    }

    colorcore::exporting::VideoExportSettings overwriteSettings;
    overwriteSettings.sourcePath = source.path();
    overwriteSettings.outputPath = output.path();
    overwriteSettings.allowOverwrite = false;

    const auto overwriteResult = colorcore::exporting::exportVideo(overwriteSettings);
    ASSERT_FALSE(overwriteResult);
    EXPECT_EQ(overwriteResult.error().code(), colorcore::core::ErrorCode::FileOpenError);

    colorcore::exporting::VideoExportSettings invalidSettings;
    invalidSettings.sourcePath = source.path();

    const auto invalidResult = colorcore::exporting::exportVideo(invalidSettings);
    ASSERT_FALSE(invalidResult);
    EXPECT_EQ(invalidResult.error().code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(VideoExportTests, ProxySelectionStillExportsOriginalMedia) {
    colorcore::media::ProxySelection selection;
    selection.originalPath = "original_source.mp4";

    colorcore::media::ProxyMetadata metadata;
    metadata.originalPath = selection.originalPath;
    metadata.proxyPath = "preview_proxy.mp4";
    colorcore::media::attachProxy(selection, metadata);
    const auto previewError =
        colorcore::media::setPreviewSource(selection, colorcore::media::PreviewMediaSource::Proxy);

    ASSERT_FALSE(previewError.has_value()) << previewError->message();
    EXPECT_EQ(colorcore::media::previewSourcePath(selection), std::filesystem::path("preview_proxy.mp4"));
    EXPECT_EQ(colorcore::media::exportSourcePath(selection), std::filesystem::path("original_source.mp4"));
}
