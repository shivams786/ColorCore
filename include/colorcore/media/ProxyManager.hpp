#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/media/LoadedImage.hpp"
#include "colorcore/media/VideoTypes.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace colorcore::media {

enum class ProxyResolution {
    P360,
    P540,
    P720
};

enum class PreviewMediaSource {
    Original,
    Proxy
};

struct ProxyRecommendation final {
    bool recommended = false;
    ProxyResolution suggestedResolution = ProxyResolution::P540;
    std::string reason;
};

struct ProxyMetadata final {
    std::filesystem::path originalPath;
    std::filesystem::path proxyPath;
    ImageDimensions originalDimensions {};
    ImageDimensions proxyDimensions {};
    ProxyResolution resolution = ProxyResolution::P540;
    Rational frameRate {};
    std::chrono::microseconds duration {};
    std::int64_t originalBitrate = 0;
    std::uint64_t generatedFrameCount = 0;
    std::uintmax_t proxySizeBytes = 0;
    std::string codecName;
};

struct ProxyGenerationSettings final {
    std::filesystem::path sourcePath;
    std::filesystem::path outputPath;
    ProxyResolution resolution = ProxyResolution::P540;
};

struct ProxyGenerationProgress final {
    std::uint64_t processedFrames = 0;
    std::uint64_t estimatedTotalFrames = 0;
    double percent = 0.0;
    bool complete = false;
    bool cancelled = false;
};

struct ProxyGenerationResult final {
    std::optional<ProxyMetadata> metadata;
    std::optional<core::Error> error;
};

struct ProxySelection final {
    std::filesystem::path originalPath;
    std::optional<ProxyMetadata> proxy;
    PreviewMediaSource previewSource = PreviewMediaSource::Original;
};

using ProxyProgressCallback = std::function<void(const ProxyGenerationProgress&)>;

[[nodiscard]] std::uint32_t proxyTargetHeight(ProxyResolution resolution) noexcept;
[[nodiscard]] std::string proxyResolutionLabel(ProxyResolution resolution);
[[nodiscard]] ImageDimensions proxyDimensionsFor(ImageDimensions source, ProxyResolution resolution) noexcept;
[[nodiscard]] ProxyRecommendation recommendProxy(const VideoStreamInfo& info, double measuredDecodeFps = 0.0);
[[nodiscard]] std::filesystem::path defaultProxyDirectory(const std::filesystem::path& sourcePath);
[[nodiscard]] std::filesystem::path proxyPathFor(
    const std::filesystem::path& sourcePath,
    ProxyResolution resolution,
    const std::filesystem::path& directory);
[[nodiscard]] core::Result<ProxyMetadata> generateProxy(
    const ProxyGenerationSettings& settings,
    std::stop_token stopToken = {},
    ProxyProgressCallback progressCallback = {});
[[nodiscard]] core::Result<ProxyMetadata> relinkProxy(
    const std::filesystem::path& originalPath,
    const std::filesystem::path& proxyPath);
[[nodiscard]] std::optional<core::Error> deleteProxy(const ProxyMetadata& metadata);
void attachProxy(ProxySelection& selection, ProxyMetadata metadata);
void clearProxy(ProxySelection& selection);
[[nodiscard]] std::optional<core::Error> setPreviewSource(
    ProxySelection& selection,
    PreviewMediaSource source);
[[nodiscard]] std::filesystem::path previewSourcePath(const ProxySelection& selection);
[[nodiscard]] std::filesystem::path exportSourcePath(const ProxySelection& selection);

class ProxyGenerationJob final {
public:
    explicit ProxyGenerationJob(ProxyGenerationSettings settings);
    ~ProxyGenerationJob();

    ProxyGenerationJob(const ProxyGenerationJob&) = delete;
    ProxyGenerationJob& operator=(const ProxyGenerationJob&) = delete;
    ProxyGenerationJob(ProxyGenerationJob&&) = delete;
    ProxyGenerationJob& operator=(ProxyGenerationJob&&) = delete;

    void cancel();
    void wait();
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] ProxyGenerationProgress progress() const;
    [[nodiscard]] std::optional<ProxyGenerationResult> result() const;

private:
    void run(std::stop_token stopToken);

    ProxyGenerationSettings settings_;
    std::jthread worker_;
    mutable std::mutex mutex_;
    ProxyGenerationProgress progress_;
    std::optional<ProxyGenerationResult> result_;
    std::atomic<bool> running_ = false;
};

} // namespace colorcore::media
