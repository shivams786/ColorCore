#include "colorcore/media/VideoPlaybackSession.hpp"
#include "colorcore/media/VideoTypes.hpp"

#include <gtest/gtest.h>

extern "C" {
#include <libavcodec/codec_id.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
}

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

class TempFile final {
public:
    explicit TempFile(std::string filename)
        : path_(std::filesystem::current_path() / std::move(filename))
    {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    ~TempFile()
    {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept
    {
        return path_;
    }

private:
    std::filesystem::path path_;
};

void writeLittleEndian16(std::array<std::uint8_t, 44>& bytes, std::size_t offset, std::uint16_t value)
{
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1U] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
}

void writeLittleEndian32(std::array<std::uint8_t, 44>& bytes, std::size_t offset, std::uint32_t value)
{
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1U] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    bytes[offset + 2U] = static_cast<std::uint8_t>((value >> 16U) & 0xFFU);
    bytes[offset + 3U] = static_cast<std::uint8_t>((value >> 24U) & 0xFFU);
}

void writeTinyWav(const std::filesystem::path& path)
{
    std::array<std::uint8_t, 44> header {};
    const std::array<std::uint8_t, 4> riff { 'R', 'I', 'F', 'F' };
    const std::array<std::uint8_t, 4> wave { 'W', 'A', 'V', 'E' };
    const std::array<std::uint8_t, 4> fmt { 'f', 'm', 't', ' ' };
    const std::array<std::uint8_t, 4> data { 'd', 'a', 't', 'a' };

    std::copy(riff.begin(), riff.end(), header.begin());
    writeLittleEndian32(header, 4U, 36U);
    std::copy(wave.begin(), wave.end(), header.begin() + 8);
    std::copy(fmt.begin(), fmt.end(), header.begin() + 12);
    writeLittleEndian32(header, 16U, 16U);
    writeLittleEndian16(header, 20U, 1U);
    writeLittleEndian16(header, 22U, 1U);
    writeLittleEndian32(header, 24U, 8'000U);
    writeLittleEndian32(header, 28U, 16'000U);
    writeLittleEndian16(header, 32U, 2U);
    writeLittleEndian16(header, 34U, 16U);
    std::copy(data.begin(), data.end(), header.begin() + 36);
    writeLittleEndian32(header, 40U, 0U);

    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
}

bool writeTinyRawVideo(const std::filesystem::path& path)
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

    stream->time_base = AVRational { 1, 2 };
    stream->avg_frame_rate = AVRational { 2, 1 };
    stream->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
    stream->codecpar->codec_id = AV_CODEC_ID_RAWVIDEO;
    stream->codecpar->format = AV_PIX_FMT_BGR24;
    stream->codecpar->width = 2;
    stream->codecpar->height = 2;

    if ((rawFormat->oformat->flags & AVFMT_NOFILE) == 0) {
        if (avio_open(&rawFormat->pb, pathString.c_str(), AVIO_FLAG_WRITE) < 0) {
            return false;
        }
    }

    if (avformat_write_header(rawFormat, nullptr) < 0) {
        return false;
    }

    const std::array<std::array<std::uint8_t, 12>, 3> frames {{
        { 255U, 0U, 0U, 0U, 255U, 0U, 0U, 0U, 255U, 255U, 255U, 255U },
        { 16U, 32U, 48U, 64U, 80U, 96U, 112U, 128U, 144U, 160U, 176U, 192U },
        { 255U, 255U, 0U, 255U, 0U, 255U, 0U, 255U, 255U, 64U, 64U, 64U }
    }};

    for (std::size_t index = 0; index < frames.size(); ++index) {
        AVPacket packet {};
        packet.data = const_cast<std::uint8_t*>(frames[index].data());
        packet.size = static_cast<int>(frames[index].size());
        packet.stream_index = stream->index;
        packet.pts = static_cast<std::int64_t>(index);
        packet.dts = static_cast<std::int64_t>(index);
        packet.duration = 1;
        packet.flags = AV_PKT_FLAG_KEY;

        if (av_interleaved_write_frame(rawFormat, &packet) < 0) {
            return false;
        }
    }

    return av_write_trailer(rawFormat) >= 0;
}

std::vector<colorcore::media::VideoFrame> collectPreviewFrames(
    colorcore::media::VideoPlaybackSession& session,
    std::chrono::milliseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::vector<colorcore::media::VideoFrame> frames;

    while (std::chrono::steady_clock::now() < deadline) {
        while (auto frame = session.tryPopPreviewFrame()) {
            const bool endOfStream = frame->endOfStream;
            frames.push_back(std::move(*frame));
            if (endOfStream) {
                return frames;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    return frames;
}

} // namespace

TEST(VideoTypesTests, ConvertsRationalsAndTimestamps)
{
    EXPECT_DOUBLE_EQ(colorcore::media::rationalToDouble({ 24, 1 }), 24.0);
    EXPECT_DOUBLE_EQ(colorcore::media::rationalToDouble({ 1, 0 }), 0.0);

    const colorcore::media::VideoTimestamp timestamp {
        90'000,
        { 1, 90'000 }
    };

    EXPECT_DOUBLE_EQ(colorcore::media::timestampToSeconds(timestamp), 1.0);
    EXPECT_EQ(colorcore::media::timestampToMicroseconds(timestamp), std::chrono::microseconds(1'000'000));
}

TEST(VideoTypesTests, DetectsStaleGenerations)
{
    colorcore::media::VideoFrame frame;
    frame.generation = 42U;

    EXPECT_TRUE(colorcore::media::isFrameFromGeneration(frame, 42U));
    EXPECT_FALSE(colorcore::media::isFrameFromGeneration(frame, 43U));
}

TEST(VideoMetadataTests, ReportsCorruptedMedia)
{
    TempFile file("colorcore_corrupted_video.bin");
    {
        std::ofstream output(file.path(), std::ios::binary);
        output << "not a video";
    }

    const auto result = colorcore::media::readVideoInfo(file.path());

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::VideoDecodeError);
}

TEST(VideoMetadataTests, ReportsMissingVideoStream)
{
    TempFile file("colorcore_audio_only.wav");
    writeTinyWav(file.path());

    const auto result = colorcore::media::readVideoInfo(file.path());

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::VideoDecodeError);
}

TEST(VideoPlaybackSessionTests, RejectsZeroQueueCapacityBeforeOpeningMedia)
{
    const colorcore::media::VideoPlaybackConfig config {
        0U,
        6U,
        3U
    };

    const auto result = colorcore::media::VideoPlaybackSession::open("missing.mp4", config);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::VideoDecodeError);
}

TEST(VideoPlaybackSessionTests, DecodesTinyVideoSignalsEndOfStreamAndShutsDown)
{
    TempFile file("colorcore_tiny_raw.nut");
    ASSERT_TRUE(writeTinyRawVideo(file.path()));

    auto sessionResult = colorcore::media::VideoPlaybackSession::open(file.path());
    ASSERT_TRUE(sessionResult) << sessionResult.error().message();
    std::unique_ptr<colorcore::media::VideoPlaybackSession> session = std::move(sessionResult).value();

    session->play();
    const auto frames = collectPreviewFrames(*session, std::chrono::seconds(3));

    ASSERT_FALSE(frames.empty());
    EXPECT_TRUE(frames.back().endOfStream);

    std::size_t decodedFrameCount = 0;
    for (const auto& frame : frames) {
        if (!frame.endOfStream) {
            ++decodedFrameCount;
            EXPECT_EQ(frame.dimensions.width, 2U);
            EXPECT_EQ(frame.dimensions.height, 2U);
            EXPECT_EQ(frame.rgbaPixels.size(), 16U);
            EXPECT_TRUE(colorcore::media::isFrameFromGeneration(frame, session->metrics().generation));
        }
    }

    EXPECT_EQ(decodedFrameCount, 3U);
}

TEST(VideoPlaybackSessionTests, RepeatedSeekInvalidatesStaleFrames)
{
    TempFile file("colorcore_tiny_seek.nut");
    ASSERT_TRUE(writeTinyRawVideo(file.path()));

    auto sessionResult = colorcore::media::VideoPlaybackSession::open(file.path());
    ASSERT_TRUE(sessionResult) << sessionResult.error().message();
    std::unique_ptr<colorcore::media::VideoPlaybackSession> session = std::move(sessionResult).value();

    for (int index = 0; index < 3; ++index) {
        const std::optional<colorcore::core::Error> error = session->seek(std::chrono::microseconds {}, true);
        ASSERT_FALSE(error.has_value()) << error->message();
    }

    const std::uint64_t generation = session->metrics().generation;
    session->play();
    const auto frames = collectPreviewFrames(*session, std::chrono::seconds(3));

    ASSERT_FALSE(frames.empty());
    for (const auto& frame : frames) {
        EXPECT_TRUE(colorcore::media::isFrameFromGeneration(frame, generation));
    }
}
