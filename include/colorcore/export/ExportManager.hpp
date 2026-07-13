#pragma once

#include "colorcore/core/Error.hpp"
#include "colorcore/core/Result.hpp"
#include "colorcore/media/LoadedImage.hpp"
#include "colorcore/media/VideoTypes.hpp"
#include "colorcore/processing/Frame.hpp"
#include "colorcore/processing/ProcessingParameters.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace colorcore::exporting {

enum class ImageExportFormat { Png, Jpeg, Tiff, Exr };

struct ImageExportSettings final {
    std::filesystem::path outputPath;
    ImageExportFormat format = ImageExportFormat::Png;
    int quality = 95;
    bool allowOverwrite = false;
    std::optional<processing::FrameDimensions> resizeDimensions;
};

struct ImageExportResult final {
    std::filesystem::path outputPath;
    processing::FrameDimensions dimensions{};
    std::uintmax_t outputSizeBytes = 0;
};

struct VideoExportSettings final {
    std::filesystem::path sourcePath;
    std::filesystem::path outputPath;
    processing::ProcessingParameters processingParameters{};
    std::optional<media::ImageDimensions> outputDimensions;
    std::optional<media::Rational> frameRate;
    int crf = 23;
    std::int64_t bitrateBitsPerSecond = 0;
    bool allowOverwrite = false;
};

struct VideoExportProgress final {
    std::uint64_t processedFrameCount = 0;
    std::uint64_t estimatedFrameCount = 0;
    double percent = 0.0;
    double exportFramesPerSecond = 0.0;
    bool complete = false;
    bool cancelled = false;
};

struct VideoExportResult final {
    std::filesystem::path outputPath;
    media::ImageDimensions dimensions{};
    media::Rational frameRate{};
    std::uint64_t processedFrameCount = 0;
    std::chrono::microseconds duration{};
    std::uintmax_t outputSizeBytes = 0;
};

struct VideoExportJobResult final {
    std::optional<VideoExportResult> exportedVideo;
    std::optional<core::Error> error;
};

using VideoExportProgressCallback = std::function<void(const VideoExportProgress&)>;

[[nodiscard]] std::optional<ImageExportFormat> imageExportFormatFromPath(const std::filesystem::path& path);
[[nodiscard]] core::Result<ImageExportResult> exportImage(processing::FrameView frame,
                                                          const ImageExportSettings& settings);
[[nodiscard]] core::Result<VideoExportResult> exportVideo(const VideoExportSettings& settings,
                                                          std::stop_token stopToken = {},
                                                          VideoExportProgressCallback progressCallback = {});

class VideoExportJob final {
public:
    explicit VideoExportJob(VideoExportSettings settings);
    ~VideoExportJob();

    VideoExportJob(const VideoExportJob&) = delete;
    VideoExportJob& operator=(const VideoExportJob&) = delete;
    VideoExportJob(VideoExportJob&&) = delete;
    VideoExportJob& operator=(VideoExportJob&&) = delete;

    void cancel();
    void wait();
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] VideoExportProgress progress() const;
    [[nodiscard]] std::optional<VideoExportJobResult> result() const;

private:
    void run(std::stop_token stopToken);

    VideoExportSettings settings_;
    std::jthread worker_;
    mutable std::mutex mutex_;
    VideoExportProgress progress_;
    std::optional<VideoExportJobResult> result_;
    std::atomic<bool> running_ = false;
};

} // namespace colorcore::exporting
