#include "colorcore/media/ProxyManager.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"

#include <gtest/gtest.h>

extern "C" {
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
}

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

class TempFile final {
public:
    explicit TempFile(std::string filename)
        : path_(std::filesystem::current_path() / std::move(filename))
    {
        std::error_code error;
        std::filesystem::remove(path_, error);
        std::filesystem::remove(temporaryPath(), error);
    }

    ~TempFile()
    {
        std::error_code error;
        std::filesystem::remove(path_, error);
        std::filesystem::remove(temporaryPath(), error);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept
    {
        return path_;
    }

    [[nodiscard]] std::filesystem::path temporaryPath() const
    {
        std::filesystem::path temporary = path_;
        temporary += ".tmp";
        return temporary;
    }

private:
    std::filesystem::path path_;
};

bool writeTinyRawVideo(
    const std::filesystem::path& path,
    int width,
    int height,
    std::size_t frameCount)
{
    AVFormatContext* rawFormat = nullptr;
    const std::string pathString = path.string();
    if (avformat_alloc_output_context2(&rawFormat, nullptr, "nut", pathString.c_str()) < 0 || rawFormat == nullptr) {
        return false;
    }

    struct FormatCleanup final {
        AVFormatContext* context = nullptr;
        ~FormatCleanup()
        {
            if (context != nullptr) {
                if ((context->oformat->flags & AVFMT_NOFILE) == 0 && context->pb != nullptr) {
                    avio_closep(&context->pb);
                }
                avformat_free_context(context);
            }
        }
    } cleanup { rawFormat };

    AVStream* stream = avformat_new_stream(rawFormat, nullptr);
    if (stream == nullptr) {
        return false;
    }

    stream->time_base = AVRational { 1, 12 };
    stream->avg_frame_rate = AVRational { 12, 1 };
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

        AVPacket packet {};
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

TEST(ProxyManagerTests, RecommendsProxyForLargeOrDifficultMedia)
{
    colorcore::media::VideoStreamInfo info;
    info.dimensions = { 3840U, 2160U };
    info.frameRate = { 60, 1 };
    info.bitrate = 40'000'000;
    info.codecName = "hevc";

    const auto recommendation = colorcore::media::recommendProxy(info, 18.0);

    EXPECT_TRUE(recommendation.recommended);
    EXPECT_EQ(recommendation.suggestedResolution, colorcore::media::ProxyResolution::P720);
    EXPECT_FALSE(recommendation.reason.empty());
}

TEST(ProxyManagerTests, ComputesAspectPreservingEvenDimensions)
{
    const auto dimensions = colorcore::media::proxyDimensionsFor(
        colorcore::media::ImageDimensions { 3840U, 2160U },
        colorcore::media::ProxyResolution::P720);

    EXPECT_EQ(dimensions.width, 1280U);
    EXPECT_EQ(dimensions.height, 720U);
}

TEST(ProxyManagerTests, KeepsProxyForPreviewAndOriginalForExport)
{
    colorcore::media::ProxySelection selection;
    selection.originalPath = "original.mp4";

    const auto missingProxyError = colorcore::media::setPreviewSource(
        selection,
        colorcore::media::PreviewMediaSource::Proxy);
    ASSERT_TRUE(missingProxyError.has_value());

    colorcore::media::ProxyMetadata metadata;
    metadata.originalPath = selection.originalPath;
    metadata.proxyPath = "proxy.mp4";
    colorcore::media::attachProxy(selection, metadata);

    EXPECT_FALSE(colorcore::media::setPreviewSource(selection, colorcore::media::PreviewMediaSource::Proxy));
    EXPECT_EQ(colorcore::media::previewSourcePath(selection), std::filesystem::path("proxy.mp4"));
    EXPECT_EQ(colorcore::media::exportSourcePath(selection), std::filesystem::path("original.mp4"));
}

TEST(ProxyManagerTests, GeneratesRelinksDeletesAndRegeneratesProxy)
{
    TempFile source("colorcore_proxy_source.nut");
    TempFile proxy("colorcore_proxy_output.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 8U));

    std::vector<colorcore::media::ProxyGenerationProgress> progress;
    const colorcore::media::ProxyGenerationSettings settings {
        source.path(),
        proxy.path(),
        colorcore::media::ProxyResolution::P360
    };

    auto firstResult = colorcore::media::generateProxy(settings, {}, [&progress](const auto& value) {
        progress.push_back(value);
    });
    ASSERT_TRUE(firstResult) << firstResult.error().message();
    EXPECT_TRUE(std::filesystem::exists(proxy.path()));
    EXPECT_GT(firstResult.value().proxySizeBytes, 0U);
    EXPECT_EQ(firstResult.value().originalPath, source.path());
    EXPECT_EQ(firstResult.value().proxyPath, proxy.path());
    EXPECT_EQ(firstResult.value().proxyDimensions.height, 36U);
    EXPECT_GE(firstResult.value().generatedFrameCount, 1U);
    ASSERT_FALSE(progress.empty());
    EXPECT_TRUE(progress.back().complete);

    auto relinkResult = colorcore::media::relinkProxy(source.path(), proxy.path());
    ASSERT_TRUE(relinkResult) << relinkResult.error().message();
    EXPECT_EQ(relinkResult.value().proxyPath, proxy.path());

    auto secondResult = colorcore::media::generateProxy(settings);
    ASSERT_TRUE(secondResult) << secondResult.error().message();
    EXPECT_TRUE(std::filesystem::exists(proxy.path()));

    const auto deleteError = colorcore::media::deleteProxy(secondResult.value());
    EXPECT_FALSE(deleteError.has_value());
    EXPECT_FALSE(std::filesystem::exists(proxy.path()));
}

TEST(ProxyManagerTests, CancellationRemovesPartialProxy)
{
    TempFile source("colorcore_proxy_cancel_source.nut");
    TempFile proxy("colorcore_proxy_cancel.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 8U));

    std::stop_source stopSource;
    stopSource.request_stop();

    const colorcore::media::ProxyGenerationSettings settings {
        source.path(),
        proxy.path(),
        colorcore::media::ProxyResolution::P360
    };

    const auto result = colorcore::media::generateProxy(settings, stopSource.get_token());

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::ProcessingCancelledError);
    EXPECT_FALSE(std::filesystem::exists(proxy.path()));
    EXPECT_FALSE(std::filesystem::exists(proxy.temporaryPath()));
}

TEST(ProxyManagerTests, BackgroundJobReportsResult)
{
    TempFile source("colorcore_proxy_job_source.nut");
    TempFile proxy("colorcore_proxy_job.mp4");
    ASSERT_TRUE(writeTinyRawVideo(source.path(), 64, 36, 6U));

    colorcore::media::ProxyGenerationJob job(colorcore::media::ProxyGenerationSettings {
        source.path(),
        proxy.path(),
        colorcore::media::ProxyResolution::P360
    });
    job.wait();

    EXPECT_FALSE(job.isRunning());
    const auto result = job.result();
    ASSERT_TRUE(result.has_value());
    ASSERT_TRUE(result->metadata.has_value()) << (result->error ? result->error->message() : "missing metadata");
    EXPECT_TRUE(std::filesystem::exists(proxy.path()));
}
