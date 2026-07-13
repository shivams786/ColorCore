#include "colorcore/export/ExportManager.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"
#include "colorcore/memory/FramePool.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"
#include "colorcore/processing/ProcessingWorkspace.hpp"

#include <gtest/gtest.h>

extern "C" {
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
}

#include <atomic>
#include <cstdint>
#include <filesystem>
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

[[nodiscard]] colorcore::processing::Frame makePatternFrame(colorcore::processing::FrameDimensions dimensions) {
    colorcore::processing::Frame frame(dimensions);
    auto pixels = frame.mutablePixels();
    for (std::size_t index = 0; index < pixels.size(); index += colorcore::processing::rgbaChannelCount) {
        const float seed = static_cast<float>((index / colorcore::processing::rgbaChannelCount) % 257U) / 257.0F;
        pixels[index] = seed;
        pixels[index + 1U] = 1.0F - seed;
        pixels[index + 2U] = seed * 0.25F;
        pixels[index + 3U] = 1.0F;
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
            frame[index] = static_cast<std::uint8_t>((index + frameIndex * 31U) % 255U);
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

} // namespace

TEST(StressTests, RepeatedParameterChangesReuseWorkspace) {
    const auto input = makePatternFrame(colorcore::processing::FrameDimensions{256U, 144U});
    colorcore::processing::ProcessingGraph graph;
    colorcore::processing::ProcessingWorkspace workspace;
    std::size_t maximumAllocatedBytes = 0;

    for (int iteration = 0; iteration < 300; ++iteration) {
        colorcore::processing::ProcessingParameters parameters;
        parameters.exposureStops = static_cast<float>((iteration % 21) - 10) / 10.0F;
        parameters.contrast = 0.5F + (static_cast<float>(iteration % 80) / 80.0F);
        parameters.saturation = 0.5F + (static_cast<float>(iteration % 100) / 100.0F);
        parameters.gamma = 0.8F + (static_cast<float>(iteration % 60) / 100.0F);

        const auto result = graph.process(input.view(), parameters, workspace);
        ASSERT_TRUE(result) << result.error().message();
        maximumAllocatedBytes = std::max(maximumAllocatedBytes, workspace.allocatedBytes());
    }

    EXPECT_EQ(workspace.allocatedBytes(), maximumAllocatedBytes);
}

TEST(StressTests, ProcessesLargeFrameWithoutGrowingWorkspaceAcrossRuns) {
    const auto input = makePatternFrame(colorcore::processing::FrameDimensions{3840U, 2160U});
    colorcore::processing::ProcessingParameters parameters;
    parameters.exposureStops = 0.25F;
    parameters.contrast = 1.1F;
    parameters.saturation = 0.9F;

    colorcore::processing::ProcessingGraph graph;
    colorcore::processing::ProcessingWorkspace workspace;
    const auto first = graph.process(input.view(), parameters, workspace);
    ASSERT_TRUE(first) << first.error().message();
    const std::size_t allocatedAfterFirstRun = workspace.allocatedBytes();

    const auto second = graph.process(input.view(), parameters, workspace);
    ASSERT_TRUE(second) << second.error().message();

    EXPECT_EQ(workspace.allocatedBytes(), allocatedAfterFirstRun);
}

TEST(StressTests, RepeatedVideoOpenAndCloseShutsDownCleanly) {
    TempFile source("colorcore_stress_repeated_open.nut");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 32, 18, 3U));

    for (int iteration = 0; iteration < 8; ++iteration) {
        auto sessionResult = colorcore::media::VideoPlaybackSession::open(source.path());
        ASSERT_TRUE(sessionResult) << sessionResult.error().message();
        auto session = std::move(sessionResult).value();
        session->play();
        session->stop();
    }
}

TEST(StressTests, RepeatedExportCancellationLeavesNoTemporaryFiles) {
    TempFile source("colorcore_stress_export_cancel_source.nut");
    TempFile output("colorcore_stress_export_cancel.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 5U));

    for (int iteration = 0; iteration < 3; ++iteration) {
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
}
