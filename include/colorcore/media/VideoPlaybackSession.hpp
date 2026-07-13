#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/media/VideoTypes.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>

namespace colorcore::media {

struct VideoPlaybackConfig final {
    std::size_t packetQueueCapacity = 32;
    std::size_t decodedFrameQueueCapacity = 6;
    std::size_t previewFrameQueueCapacity = 3;
};

using VideoFrameProcessor = std::function<core::Result<VideoFrame>(const VideoFrame&)>;

[[nodiscard]] core::Result<VideoStreamInfo> readVideoInfo(const std::filesystem::path& path);

class VideoPlaybackSession final {
public:
    static core::Result<std::unique_ptr<VideoPlaybackSession>> open(
        const std::filesystem::path& path,
        VideoPlaybackConfig config = {});

    ~VideoPlaybackSession();

    VideoPlaybackSession(const VideoPlaybackSession&) = delete;
    VideoPlaybackSession& operator=(const VideoPlaybackSession&) = delete;
    VideoPlaybackSession(VideoPlaybackSession&&) = delete;
    VideoPlaybackSession& operator=(VideoPlaybackSession&&) = delete;

    void play();
    void pause();
    void stop();
    [[nodiscard]] std::optional<core::Error> seek(std::chrono::microseconds timestamp, bool resumePlayback);
    void setLooping(bool enabled) noexcept;
    void setFrameProcessor(VideoFrameProcessor processor);

    [[nodiscard]] std::optional<VideoFrame> tryPopPreviewFrame();
    [[nodiscard]] const VideoStreamInfo& info() const noexcept;
    [[nodiscard]] VideoPlaybackMetrics metrics() const;
    [[nodiscard]] VideoPlaybackConfig config() const noexcept;
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] bool isPaused() const noexcept;

private:
    VideoPlaybackSession(
        std::filesystem::path path,
        VideoStreamInfo info,
        VideoPlaybackConfig config);

    [[nodiscard]] std::optional<core::Error> startWorkers(std::chrono::microseconds startTimestamp, bool startPaused);
    void stopWorkers();
    void demuxLoop(std::stop_token stopToken);
    void decodeLoop(std::stop_token stopToken);
    void processLoop(std::stop_token stopToken);
    void waitWhilePaused(std::stop_token stopToken) const;
    [[nodiscard]] VideoFrame processFrame(const VideoFrame& frame);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace colorcore::media
