#include "colorcore/media/VideoPlaybackSession.hpp"

#include "colorcore/core/Error.hpp"
#include "colorcore/threading/BoundedQueue.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace colorcore::media {
namespace {

using PacketQueue = threading::BoundedQueue<struct EncodedPacket>;
using FrameQueue = threading::BoundedQueue<VideoFrame>;

struct FormatDeleter final {
    void operator()(AVFormatContext* context) const noexcept
    {
        if (context != nullptr) {
            AVFormatContext* input = context;
            avformat_close_input(&input);
        }
    }
};

struct CodecDeleter final {
    void operator()(AVCodecContext* context) const noexcept
    {
        avcodec_free_context(&context);
    }
};

struct FrameDeleter final {
    void operator()(AVFrame* frame) const noexcept
    {
        av_frame_free(&frame);
    }
};

struct PacketDeleter final {
    void operator()(AVPacket* packet) const noexcept
    {
        av_packet_free(&packet);
    }
};

struct SwsDeleter final {
    void operator()(SwsContext* context) const noexcept
    {
        sws_freeContext(context);
    }
};

using FormatPtr = std::unique_ptr<AVFormatContext, FormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

struct EncodedPacket final {
    PacketPtr packet;
    std::uint64_t generation = 0;
    bool endOfStream = false;

    static EncodedPacket eos(std::uint64_t currentGeneration)
    {
        return EncodedPacket { nullptr, currentGeneration, true };
    }
};

[[nodiscard]] std::string ffmpegError(int code)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] {};
    if (av_strerror(code, buffer, sizeof(buffer)) == 0) {
        return std::string(buffer);
    }
    return "Unknown FFmpeg error";
}

[[nodiscard]] core::Error videoError(std::string message, std::string detail = {})
{
    return core::Error(core::ErrorCode::VideoDecodeError, std::move(message), std::move(detail));
}

template <typename T>
[[nodiscard]] core::Result<T> videoFailure(std::string message, std::string detail = {})
{
    return core::Result<T>::failure(videoError(std::move(message), std::move(detail)));
}

[[nodiscard]] std::string pathToUtf8(const std::filesystem::path& path)
{
#if defined(_WIN32)
    return path.string();
#else
    return path.string();
#endif
}

[[nodiscard]] Rational toRational(AVRational rational) noexcept
{
    return Rational {
        rational.num,
        rational.den == 0 ? 1 : rational.den
    };
}

[[nodiscard]] std::chrono::microseconds durationFromStream(const AVFormatContext& format, const AVStream& stream)
{
    if (stream.duration != AV_NOPTS_VALUE && stream.duration > 0) {
        const auto micros = av_rescale_q(stream.duration, stream.time_base, AVRational { 1, 1'000'000 });
        return std::chrono::microseconds(micros);
    }

    if (format.duration != AV_NOPTS_VALUE && format.duration > 0) {
        return std::chrono::microseconds(format.duration);
    }

    return std::chrono::microseconds {};
}

[[nodiscard]] std::int64_t estimateFrameCount(const AVFormatContext& format, const AVStream& stream)
{
    if (stream.nb_frames > 0) {
        return stream.nb_frames;
    }

    const auto duration = durationFromStream(format, stream);
    const double fps = rationalToDouble(toRational(stream.avg_frame_rate.num == 0 ? stream.r_frame_rate : stream.avg_frame_rate));
    if (duration.count() <= 0 || fps <= 0.0) {
        return 0;
    }

    const double seconds = static_cast<double>(duration.count()) / 1'000'000.0;
    return static_cast<std::int64_t>(seconds * fps);
}

[[nodiscard]] core::Result<FormatPtr> openFormat(const std::filesystem::path& path)
{
    AVFormatContext* rawFormat = nullptr;
    const std::string pathString = pathToUtf8(path);
    const int openResult = avformat_open_input(&rawFormat, pathString.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        return videoFailure<FormatPtr>("Could not open video file.", ffmpegError(openResult));
    }

    FormatPtr format(rawFormat);
    const int infoResult = avformat_find_stream_info(format.get(), nullptr);
    if (infoResult < 0) {
        return videoFailure<FormatPtr>("Could not read video stream information.", ffmpegError(infoResult));
    }

    return core::Result<FormatPtr>::success(std::move(format));
}

[[nodiscard]] int findVideoStream(AVFormatContext& format)
{
    return av_find_best_stream(&format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
}

[[nodiscard]] VideoStreamInfo makeStreamInfo(
    const std::filesystem::path& path,
    const AVFormatContext& format,
    int videoStreamIndex)
{
    const AVStream* stream = format.streams[videoStreamIndex];
    const AVCodecParameters* parameters = stream->codecpar;
    const AVCodecDescriptor* descriptor = avcodec_descriptor_get(parameters->codec_id);
    const char* pixelFormat = av_get_pix_fmt_name(static_cast<AVPixelFormat>(parameters->format));

    VideoStreamInfo info;
    info.sourcePath = path;
    info.dimensions = ImageDimensions {
        static_cast<std::uint32_t>(std::max(parameters->width, 0)),
        static_cast<std::uint32_t>(std::max(parameters->height, 0))
    };
    info.timeBase = toRational(stream->time_base);
    info.frameRate = toRational(stream->avg_frame_rate.num == 0 ? stream->r_frame_rate : stream->avg_frame_rate);
    info.duration = durationFromStream(format, *stream);
    info.estimatedFrameCount = estimateFrameCount(format, *stream);
    info.bitrate = parameters->bit_rate > 0 ? parameters->bit_rate : format.bit_rate;
    info.codecName = descriptor != nullptr ? descriptor->name : avcodec_get_name(parameters->codec_id);
    info.pixelFormatName = pixelFormat != nullptr ? pixelFormat : "unknown";
    return info;
}

class DecoderContext final {
public:
    static core::Result<std::unique_ptr<DecoderContext>> open(
        const std::filesystem::path& path,
        std::chrono::microseconds startTimestamp,
        std::uint64_t generation)
    {
        auto formatResult = openFormat(path);
        if (!formatResult) {
            return videoFailure<std::unique_ptr<DecoderContext>>(
                formatResult.error().message(),
                formatResult.error().detail());
        }

        FormatPtr format = std::move(formatResult).value();
        const int streamIndex = findVideoStream(*format);
        if (streamIndex < 0) {
            return videoFailure<std::unique_ptr<DecoderContext>>(
                "The media file does not contain a supported video stream.",
                path.string());
        }

        const AVStream* stream = format->streams[streamIndex];
        const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (codec == nullptr) {
            return videoFailure<std::unique_ptr<DecoderContext>>(
                "No FFmpeg decoder is available for the video stream.",
                avcodec_get_name(stream->codecpar->codec_id));
        }

        CodecPtr codecContext(avcodec_alloc_context3(codec));
        if (!codecContext) {
            return videoFailure<std::unique_ptr<DecoderContext>>("Could not allocate FFmpeg codec context.");
        }

        const int copyResult = avcodec_parameters_to_context(codecContext.get(), stream->codecpar);
        if (copyResult < 0) {
            return videoFailure<std::unique_ptr<DecoderContext>>(
                "Could not copy video codec parameters.",
                ffmpegError(copyResult));
        }

        const int openResult = avcodec_open2(codecContext.get(), codec, nullptr);
        if (openResult < 0) {
            return videoFailure<std::unique_ptr<DecoderContext>>(
                "Could not open FFmpeg video decoder.",
                ffmpegError(openResult));
        }

        SwsPtr scaler(sws_getContext(
            codecContext->width,
            codecContext->height,
            codecContext->pix_fmt,
            codecContext->width,
            codecContext->height,
            AV_PIX_FMT_RGBA,
            SWS_BILINEAR,
            nullptr,
            nullptr,
            nullptr));
        if (!scaler) {
            return videoFailure<std::unique_ptr<DecoderContext>>("Could not create FFmpeg pixel converter.");
        }

        auto decoder = std::unique_ptr<DecoderContext>(new DecoderContext(
            std::move(format),
            std::move(codecContext),
            std::move(scaler),
            streamIndex,
            generation));

        if (startTimestamp.count() > 0) {
            if (const auto error = decoder->seekTo(startTimestamp)) {
                return videoFailure<std::unique_ptr<DecoderContext>>(error->message(), error->detail());
            }
        }

        return core::Result<std::unique_ptr<DecoderContext>>::success(std::move(decoder));
    }

    [[nodiscard]] core::Result<std::optional<EncodedPacket>> readPacket(std::stop_token stopToken)
    {
        while (!stopToken.stop_requested()) {
            PacketPtr packet(av_packet_alloc());
            if (!packet) {
                return videoFailure<std::optional<EncodedPacket>>("Could not allocate FFmpeg packet.");
            }

            const int readResult = av_read_frame(format_.get(), packet.get());
            if (readResult == AVERROR_EOF) {
                return core::Result<std::optional<EncodedPacket>>::success(std::nullopt);
            }
            if (readResult < 0) {
                return videoFailure<std::optional<EncodedPacket>>(
                    "Could not read a video packet.",
                    ffmpegError(readResult));
            }

            if (packet->stream_index != videoStreamIndex_) {
                continue;
            }

            return core::Result<std::optional<EncodedPacket>>::success(
                EncodedPacket { std::move(packet), generation_, false });
        }

        return videoFailure<std::optional<EncodedPacket>>("Video packet reading was cancelled.");
    }

    [[nodiscard]] core::Result<std::vector<VideoFrame>> decodePacket(const EncodedPacket& packet)
    {
        const int sendResult = packet.endOfStream
            ? avcodec_send_packet(codec_.get(), nullptr)
            : avcodec_send_packet(codec_.get(), packet.packet.get());

        if (sendResult < 0 && sendResult != AVERROR_EOF) {
            return videoFailure<std::vector<VideoFrame>>(
                "Could not submit video packet to FFmpeg decoder.",
                ffmpegError(sendResult));
        }

        std::vector<VideoFrame> frames;
        while (true) {
            FramePtr decodedFrame(av_frame_alloc());
            if (!decodedFrame) {
                return videoFailure<std::vector<VideoFrame>>("Could not allocate FFmpeg decoded frame.");
            }

            const int receiveResult = avcodec_receive_frame(codec_.get(), decodedFrame.get());
            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                break;
            }
            if (receiveResult < 0) {
                return videoFailure<std::vector<VideoFrame>>(
                    "Could not receive a decoded video frame.",
                    ffmpegError(receiveResult));
            }

            auto frameResult = convertFrame(*decodedFrame);
            if (!frameResult) {
                return videoFailure<std::vector<VideoFrame>>(
                    frameResult.error().message(),
                    frameResult.error().detail());
            }
            frames.push_back(std::move(frameResult).value());
        }

        return core::Result<std::vector<VideoFrame>>::success(std::move(frames));
    }

    [[nodiscard]] std::optional<core::Error> seekTo(std::chrono::microseconds timestamp)
    {
        const AVStream* stream = format_->streams[videoStreamIndex_];
        const auto target = av_rescale_q(
            timestamp.count(),
            AVRational { 1, 1'000'000 },
            stream->time_base);
        const int seekResult = av_seek_frame(format_.get(), videoStreamIndex_, target, AVSEEK_FLAG_BACKWARD);
        if (seekResult < 0) {
            return videoError("Could not seek video.", ffmpegError(seekResult));
        }

        avcodec_flush_buffers(codec_.get());
        return std::nullopt;
    }

private:
    DecoderContext(
        FormatPtr format,
        CodecPtr codec,
        SwsPtr scaler,
        int videoStreamIndex,
        std::uint64_t generation)
        : format_(std::move(format))
        , codec_(std::move(codec))
        , scaler_(std::move(scaler))
        , videoStreamIndex_(videoStreamIndex)
        , generation_(generation)
    {
    }

    [[nodiscard]] core::Result<VideoFrame> convertFrame(const AVFrame& decodedFrame)
    {
        const int width = codec_->width;
        const int height = codec_->height;
        if (width <= 0 || height <= 0) {
            return videoFailure<VideoFrame>("Decoded video frame has invalid dimensions.");
        }

        const auto rowBytes = static_cast<std::size_t>(width) * 4U;
        std::vector<std::uint8_t> rgba(rowBytes * static_cast<std::size_t>(height), 0U);
        std::uint8_t* destinationData[4] = { rgba.data(), nullptr, nullptr, nullptr };
        int destinationLinesize[4] = { static_cast<int>(rowBytes), 0, 0, 0 };

        const int scaledHeight = sws_scale(
            scaler_.get(),
            decodedFrame.data,
            decodedFrame.linesize,
            0,
            height,
            destinationData,
            destinationLinesize);
        if (scaledHeight != height) {
            return videoFailure<VideoFrame>("Could not convert decoded frame to RGBA.");
        }

        const std::int64_t pts = decodedFrame.best_effort_timestamp == AV_NOPTS_VALUE
            ? 0
            : decodedFrame.best_effort_timestamp;
        const AVStream* stream = format_->streams[videoStreamIndex_];

        return core::Result<VideoFrame>::success(VideoFrame {
            ImageDimensions {
                static_cast<std::uint32_t>(width),
                static_cast<std::uint32_t>(height)
            },
            std::move(rgba),
            VideoTimestamp {
                pts,
                toRational(stream->time_base)
            },
            generation_,
            false
        });
    }

    FormatPtr format_;
    CodecPtr codec_;
    SwsPtr scaler_;
    int videoStreamIndex_ = -1;
    std::uint64_t generation_ = 0;
};

} // namespace

struct VideoPlaybackSession::Impl final {
    Impl(std::filesystem::path pathValue, VideoStreamInfo infoValue, VideoPlaybackConfig configValue)
        : path(std::move(pathValue))
        , info(std::move(infoValue))
        , config(configValue)
    {
        resetQueues();
    }

    void resetQueues()
    {
        packetQueue = std::make_unique<PacketQueue>(config.packetQueueCapacity);
        decodedQueue = std::make_unique<FrameQueue>(config.decodedFrameQueueCapacity);
        previewQueue = std::make_unique<FrameQueue>(config.previewFrameQueueCapacity);
    }

    std::filesystem::path path;
    VideoStreamInfo info;
    VideoPlaybackConfig config;
    std::unique_ptr<PacketQueue> packetQueue;
    std::unique_ptr<FrameQueue> decodedQueue;
    std::unique_ptr<FrameQueue> previewQueue;
    std::unique_ptr<DecoderContext> decoder;
    std::jthread demuxThread;
    std::jthread decodeThread;
    std::jthread processThread;
    mutable std::mutex pauseMutex;
    mutable std::condition_variable_any pauseCondition;
    std::atomic<bool> running = false;
    std::atomic<bool> paused = true;
    std::atomic<bool> looping = false;
    std::atomic<std::uint64_t> generation = 1U;
    std::atomic<std::uint64_t> decodedFrameCount = 0U;
    std::atomic<std::uint64_t> droppedFrameCount = 0U;
    std::atomic<std::int64_t> totalDecodeMicros = 0;
    mutable std::mutex processorMutex;
    VideoFrameProcessor processor;
    mutable std::mutex errorMutex;
    std::optional<core::Error> lastError;
};

core::Result<VideoStreamInfo> readVideoInfo(const std::filesystem::path& path)
{
    auto formatResult = openFormat(path);
    if (!formatResult) {
        return core::Result<VideoStreamInfo>::failure(std::move(formatResult).error());
    }

    FormatPtr format = std::move(formatResult).value();
    const int streamIndex = findVideoStream(*format);
    if (streamIndex < 0) {
        return videoFailure<VideoStreamInfo>(
            "The media file does not contain a supported video stream.",
            path.string());
    }

    VideoStreamInfo info = makeStreamInfo(path, *format, streamIndex);
    if (info.dimensions.width == 0U || info.dimensions.height == 0U) {
        return videoFailure<VideoStreamInfo>(
            "The video stream has invalid dimensions.",
            path.string());
    }

    return core::Result<VideoStreamInfo>::success(std::move(info));
}

core::Result<std::unique_ptr<VideoPlaybackSession>> VideoPlaybackSession::open(
    const std::filesystem::path& path,
    VideoPlaybackConfig config)
{
    if (config.packetQueueCapacity == 0U || config.decodedFrameQueueCapacity == 0U || config.previewFrameQueueCapacity == 0U) {
        return videoFailure<std::unique_ptr<VideoPlaybackSession>>("Video queue capacities must be non-zero.");
    }

    auto infoResult = readVideoInfo(path);
    if (!infoResult) {
        return videoFailure<std::unique_ptr<VideoPlaybackSession>>(
            infoResult.error().message(),
            infoResult.error().detail());
    }

    auto session = std::unique_ptr<VideoPlaybackSession>(
        new VideoPlaybackSession(path, std::move(infoResult).value(), config));
    if (const auto error = session->startWorkers(std::chrono::microseconds {}, true)) {
        return videoFailure<std::unique_ptr<VideoPlaybackSession>>(error->message(), error->detail());
    }

    return core::Result<std::unique_ptr<VideoPlaybackSession>>::success(std::move(session));
}

VideoPlaybackSession::VideoPlaybackSession(
    std::filesystem::path path,
    VideoStreamInfo info,
    VideoPlaybackConfig config)
    : impl_(std::make_unique<Impl>(std::move(path), std::move(info), config))
{
}

VideoPlaybackSession::~VideoPlaybackSession()
{
    stopWorkers();
}

void VideoPlaybackSession::play()
{
    impl_->paused.store(false, std::memory_order_release);
    impl_->pauseCondition.notify_all();
}

void VideoPlaybackSession::pause()
{
    impl_->paused.store(true, std::memory_order_release);
}

void VideoPlaybackSession::stop()
{
    stopWorkers();
}

std::optional<core::Error> VideoPlaybackSession::seek(std::chrono::microseconds timestamp, bool resumePlayback)
{
    stopWorkers();
    impl_->generation.fetch_add(1U, std::memory_order_acq_rel);
    return startWorkers(timestamp, !resumePlayback);
}

void VideoPlaybackSession::setLooping(bool enabled) noexcept
{
    impl_->looping.store(enabled, std::memory_order_release);
}

void VideoPlaybackSession::setFrameProcessor(VideoFrameProcessor processor)
{
    const std::lock_guard lock(impl_->processorMutex);
    impl_->processor = std::move(processor);
}

std::optional<VideoFrame> VideoPlaybackSession::tryPopPreviewFrame()
{
    if (!impl_->previewQueue) {
        return std::nullopt;
    }
    return impl_->previewQueue->tryPop();
}

const VideoStreamInfo& VideoPlaybackSession::info() const noexcept
{
    return impl_->info;
}

VideoPlaybackMetrics VideoPlaybackSession::metrics() const
{
    return VideoPlaybackMetrics {
        impl_->packetQueue ? impl_->packetQueue->size() : 0U,
        impl_->decodedQueue ? impl_->decodedQueue->size() : 0U,
        impl_->previewQueue ? impl_->previewQueue->size() : 0U,
        impl_->decodedFrameCount.load(std::memory_order_acquire),
        impl_->droppedFrameCount.load(std::memory_order_acquire),
        std::chrono::microseconds(impl_->totalDecodeMicros.load(std::memory_order_acquire)),
        impl_->generation.load(std::memory_order_acquire),
        impl_->running.load(std::memory_order_acquire),
        impl_->paused.load(std::memory_order_acquire)
    };
}

VideoPlaybackConfig VideoPlaybackSession::config() const noexcept
{
    return impl_->config;
}

bool VideoPlaybackSession::isRunning() const noexcept
{
    return impl_->running.load(std::memory_order_acquire);
}

bool VideoPlaybackSession::isPaused() const noexcept
{
    return impl_->paused.load(std::memory_order_acquire);
}

std::optional<core::Error> VideoPlaybackSession::startWorkers(
    std::chrono::microseconds startTimestamp,
    bool startPaused)
{
    stopWorkers();
    impl_->resetQueues();

    const std::uint64_t generation = impl_->generation.load(std::memory_order_acquire);
    auto decoderResult = DecoderContext::open(impl_->path, startTimestamp, generation);
    if (!decoderResult) {
        return std::move(decoderResult).error();
    }

    impl_->decoder = std::move(decoderResult).value();
    impl_->paused.store(startPaused, std::memory_order_release);
    impl_->running.store(true, std::memory_order_release);
    impl_->demuxThread = std::jthread([this](std::stop_token stopToken) {
        demuxLoop(stopToken);
    });
    impl_->decodeThread = std::jthread([this](std::stop_token stopToken) {
        decodeLoop(stopToken);
    });
    impl_->processThread = std::jthread([this](std::stop_token stopToken) {
        processLoop(stopToken);
    });

    if (!startPaused) {
        impl_->pauseCondition.notify_all();
    }

    return std::nullopt;
}

void VideoPlaybackSession::stopWorkers()
{
    impl_->running.store(false, std::memory_order_release);
    impl_->paused.store(false, std::memory_order_release);
    impl_->pauseCondition.notify_all();

    if (impl_->packetQueue) {
        impl_->packetQueue->close();
    }
    if (impl_->decodedQueue) {
        impl_->decodedQueue->close();
    }
    if (impl_->previewQueue) {
        impl_->previewQueue->close();
    }

    impl_->demuxThread.request_stop();
    impl_->decodeThread.request_stop();
    impl_->processThread.request_stop();

    if (impl_->demuxThread.joinable()) {
        impl_->demuxThread.join();
    }
    if (impl_->decodeThread.joinable()) {
        impl_->decodeThread.join();
    }
    if (impl_->processThread.joinable()) {
        impl_->processThread.join();
    }

    impl_->decoder.reset();
}

void VideoPlaybackSession::demuxLoop(std::stop_token stopToken)
{
    while (!stopToken.stop_requested() && impl_->running.load(std::memory_order_acquire)) {
        waitWhilePaused(stopToken);
        if (stopToken.stop_requested()) {
            break;
        }

        auto packetResult = impl_->decoder->readPacket(stopToken);
        if (!packetResult) {
            const std::lock_guard lock(impl_->errorMutex);
            impl_->lastError = std::move(packetResult).error();
            break;
        }

        std::optional<EncodedPacket> packet = std::move(packetResult).value();
        if (!packet) {
            static_cast<void>(impl_->packetQueue->push(
                EncodedPacket::eos(impl_->generation.load(std::memory_order_acquire)),
                stopToken));
            break;
        }

        if (!impl_->packetQueue->push(std::move(*packet), stopToken)) {
            break;
        }
    }

    impl_->packetQueue->close();
}

void VideoPlaybackSession::decodeLoop(std::stop_token stopToken)
{
    while (!stopToken.stop_requested()) {
        auto packet = impl_->packetQueue->pop(stopToken);
        if (!packet) {
            break;
        }

        const auto start = std::chrono::steady_clock::now();
        auto framesResult = impl_->decoder->decodePacket(*packet);
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start);
        impl_->totalDecodeMicros.fetch_add(elapsed.count(), std::memory_order_acq_rel);

        if (!framesResult) {
            const std::lock_guard lock(impl_->errorMutex);
            impl_->lastError = std::move(framesResult).error();
            break;
        }

        for (auto& frame : framesResult.value()) {
            impl_->decodedFrameCount.fetch_add(1U, std::memory_order_acq_rel);
            if (!impl_->decodedQueue->push(std::move(frame), stopToken)) {
                break;
            }
        }

        if (packet->endOfStream) {
            static_cast<void>(impl_->decodedQueue->push(VideoFrame {
                {},
                {},
                {},
                packet->generation,
                true
            }, stopToken));
            break;
        }
    }

    impl_->decodedQueue->close();
}

void VideoPlaybackSession::processLoop(std::stop_token stopToken)
{
    while (!stopToken.stop_requested()) {
        auto frame = impl_->decodedQueue->pop(stopToken);
        if (!frame) {
            break;
        }

        if (frame->endOfStream) {
            static_cast<void>(impl_->previewQueue->push(std::move(*frame), stopToken));
            break;
        }

        VideoFrame processed = processFrame(*frame);
        if (!impl_->previewQueue->tryPush(std::move(processed))) {
            static_cast<void>(impl_->previewQueue->tryPop());
            impl_->droppedFrameCount.fetch_add(1U, std::memory_order_acq_rel);
            processed = processFrame(*frame);
            if (!impl_->previewQueue->push(std::move(processed), stopToken)) {
                break;
            }
        }
    }

    impl_->previewQueue->close();
}

void VideoPlaybackSession::waitWhilePaused(std::stop_token stopToken) const
{
    std::unique_lock lock(impl_->pauseMutex);
    static_cast<void>(impl_->pauseCondition.wait(lock, stopToken, [this]() {
        return !impl_->paused.load(std::memory_order_acquire) || !impl_->running.load(std::memory_order_acquire);
    }));
}

VideoFrame VideoPlaybackSession::processFrame(const VideoFrame& frame)
{
    VideoFrameProcessor processor;
    {
        const std::lock_guard lock(impl_->processorMutex);
        processor = impl_->processor;
    }

    if (!processor) {
        return frame;
    }

    auto result = processor(frame);
    if (!result) {
        const std::lock_guard lock(impl_->errorMutex);
        impl_->lastError = result.error();
        return frame;
    }

    return std::move(result).value();
}

} // namespace colorcore::media
