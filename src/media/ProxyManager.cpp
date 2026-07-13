#include "colorcore/media/ProxyManager.hpp"

#include "colorcore/core/Error.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>

namespace colorcore::media {
namespace {

struct InputFormatDeleter final {
    void operator()(AVFormatContext* context) const noexcept
    {
        if (context != nullptr) {
            AVFormatContext* input = context;
            avformat_close_input(&input);
        }
    }
};

struct OutputFormatDeleter final {
    void operator()(AVFormatContext* context) const noexcept
    {
        if (context != nullptr) {
            if ((context->oformat->flags & AVFMT_NOFILE) == 0 && context->pb != nullptr) {
                avio_closep(&context->pb);
            }
            avformat_free_context(context);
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

using InputFormatPtr = std::unique_ptr<AVFormatContext, InputFormatDeleter>;
using OutputFormatPtr = std::unique_ptr<AVFormatContext, OutputFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

[[nodiscard]] std::string ffmpegError(int code)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] {};
    if (av_strerror(code, buffer, sizeof(buffer)) == 0) {
        return std::string(buffer);
    }
    return "Unknown FFmpeg error";
}

[[nodiscard]] core::Error proxyError(core::ErrorCode code, std::string message, std::string detail = {})
{
    return core::Error(code, std::move(message), std::move(detail));
}

template <typename T>
[[nodiscard]] core::Result<T> proxyFailure(core::ErrorCode code, std::string message, std::string detail = {})
{
    return core::Result<T>::failure(proxyError(code, std::move(message), std::move(detail)));
}

[[nodiscard]] std::string pathToUtf8(const std::filesystem::path& path)
{
    return path.string();
}

[[nodiscard]] AVRational frameRateForEncoder(Rational frameRate) noexcept
{
    if (frameRate.numerator <= 0 || frameRate.denominator <= 0) {
        return AVRational { 30, 1 };
    }
    return AVRational { frameRate.numerator, frameRate.denominator };
}

[[nodiscard]] AVRational timeBaseForFrameRate(AVRational frameRate) noexcept
{
    if (frameRate.num <= 0 || frameRate.den <= 0) {
        return AVRational { 1, 30 };
    }
    return AVRational { frameRate.den, frameRate.num };
}

[[nodiscard]] std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return value;
}

[[nodiscard]] std::string safeStem(const std::filesystem::path& path)
{
    std::string stem = path.stem().string();
    if (stem.empty()) {
        stem = "media";
    }

    for (char& character : stem) {
        const auto value = static_cast<unsigned char>(character);
        if (!std::isalnum(value) && character != '-' && character != '_') {
            character = '_';
        }
    }
    return stem;
}

[[nodiscard]] std::int64_t targetBitrate(ProxyResolution resolution) noexcept
{
    switch (resolution) {
    case ProxyResolution::P360:
        return 650'000;
    case ProxyResolution::P540:
        return 1'100'000;
    case ProxyResolution::P720:
        return 1'800'000;
    }
    return 1'100'000;
}

[[nodiscard]] ProxyResolution resolutionFromHeight(std::uint32_t height) noexcept
{
    if (height <= 360U) {
        return ProxyResolution::P360;
    }
    if (height <= 540U) {
        return ProxyResolution::P540;
    }
    return ProxyResolution::P720;
}

[[nodiscard]] std::filesystem::path temporaryOutputPath(const std::filesystem::path& outputPath)
{
    std::filesystem::path temporary = outputPath;
    temporary += ".tmp";
    return temporary;
}

[[nodiscard]] core::Result<InputFormatPtr> openInput(const std::filesystem::path& path)
{
    AVFormatContext* rawFormat = nullptr;
    const std::string inputPath = pathToUtf8(path);
    const int openResult = avformat_open_input(&rawFormat, inputPath.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        return proxyFailure<InputFormatPtr>(
            core::ErrorCode::VideoDecodeError,
            "Could not open source video for proxy generation.",
            ffmpegError(openResult));
    }

    InputFormatPtr format(rawFormat);
    const int infoResult = avformat_find_stream_info(format.get(), nullptr);
    if (infoResult < 0) {
        return proxyFailure<InputFormatPtr>(
            core::ErrorCode::VideoDecodeError,
            "Could not read source video stream information.",
            ffmpegError(infoResult));
    }

    return core::Result<InputFormatPtr>::success(std::move(format));
}

[[nodiscard]] int findVideoStream(AVFormatContext& format)
{
    return av_find_best_stream(&format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
}

[[nodiscard]] core::Result<CodecPtr> openDecoder(const AVStream& stream)
{
    const AVCodec* decoder = avcodec_find_decoder(stream.codecpar->codec_id);
    if (decoder == nullptr) {
        return proxyFailure<CodecPtr>(
            core::ErrorCode::VideoDecodeError,
            "No FFmpeg decoder is available for the source video stream.",
            avcodec_get_name(stream.codecpar->codec_id));
    }

    CodecPtr decoderContext(avcodec_alloc_context3(decoder));
    if (!decoderContext) {
        return proxyFailure<CodecPtr>(
            core::ErrorCode::OutOfMemoryError,
            "Could not allocate FFmpeg decoder context.");
    }

    const int copyResult = avcodec_parameters_to_context(decoderContext.get(), stream.codecpar);
    if (copyResult < 0) {
        return proxyFailure<CodecPtr>(
            core::ErrorCode::VideoDecodeError,
            "Could not copy source codec parameters.",
            ffmpegError(copyResult));
    }

    const int openResult = avcodec_open2(decoderContext.get(), decoder, nullptr);
    if (openResult < 0) {
        return proxyFailure<CodecPtr>(
            core::ErrorCode::VideoDecodeError,
            "Could not open FFmpeg decoder for proxy generation.",
            ffmpegError(openResult));
    }

    return core::Result<CodecPtr>::success(std::move(decoderContext));
}

[[nodiscard]] core::Result<std::uint64_t> writeProxyFile(
    const std::filesystem::path& sourcePath,
    const std::filesystem::path& temporaryPath,
    const VideoStreamInfo& sourceInfo,
    ImageDimensions proxyDimensions,
    ProxyResolution resolution,
    std::stop_token stopToken,
    const ProxyProgressCallback& progressCallback)
{
    auto inputResult = openInput(sourcePath);
    if (!inputResult) {
        return proxyFailure<std::uint64_t>(
            inputResult.error().code(),
            inputResult.error().message(),
            inputResult.error().detail());
    }

    InputFormatPtr input = std::move(inputResult).value();
    const int inputStreamIndex = findVideoStream(*input);
    if (inputStreamIndex < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoDecodeError,
            "The source media does not contain a supported video stream.",
            sourcePath.string());
    }

    const AVStream* inputStream = input->streams[inputStreamIndex];
    auto decoderResult = openDecoder(*inputStream);
    if (!decoderResult) {
        return proxyFailure<std::uint64_t>(
            decoderResult.error().code(),
            decoderResult.error().message(),
            decoderResult.error().detail());
    }
    CodecPtr decoder = std::move(decoderResult).value();

    const AVCodec* encoder = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    if (encoder == nullptr) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "The FFmpeg MPEG-4 encoder is not available for proxy generation.");
    }

    AVFormatContext* rawOutput = nullptr;
    const std::string outputPath = pathToUtf8(temporaryPath);
    const int outputContextResult = avformat_alloc_output_context2(&rawOutput, nullptr, "mp4", outputPath.c_str());
    if (outputContextResult < 0 || rawOutput == nullptr) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not allocate FFmpeg output context for proxy generation.",
            outputContextResult < 0 ? ffmpegError(outputContextResult) : std::string {});
    }
    OutputFormatPtr output(rawOutput);

    AVStream* outputStream = avformat_new_stream(output.get(), encoder);
    if (outputStream == nullptr) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not create proxy video stream.");
    }

    CodecPtr encoderContext(avcodec_alloc_context3(encoder));
    if (!encoderContext) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::OutOfMemoryError,
            "Could not allocate FFmpeg encoder context.");
    }

    const AVRational frameRate = frameRateForEncoder(sourceInfo.frameRate);
    encoderContext->codec_id = encoder->id;
    encoderContext->codec_type = AVMEDIA_TYPE_VIDEO;
    encoderContext->width = static_cast<int>(proxyDimensions.width);
    encoderContext->height = static_cast<int>(proxyDimensions.height);
    encoderContext->pix_fmt = AV_PIX_FMT_YUV420P;
    encoderContext->time_base = timeBaseForFrameRate(frameRate);
    encoderContext->framerate = frameRate;
    encoderContext->bit_rate = targetBitrate(resolution);
    encoderContext->gop_size = 12;
    encoderContext->max_b_frames = 0;

    if ((output->oformat->flags & AVFMT_GLOBALHEADER) != 0) {
        encoderContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    const int encoderOpenResult = avcodec_open2(encoderContext.get(), encoder, nullptr);
    if (encoderOpenResult < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not open FFmpeg encoder for proxy generation.",
            ffmpegError(encoderOpenResult));
    }

    outputStream->time_base = encoderContext->time_base;
    const int parametersResult = avcodec_parameters_from_context(outputStream->codecpar, encoderContext.get());
    if (parametersResult < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not copy proxy encoder parameters.",
            ffmpegError(parametersResult));
    }

    if ((output->oformat->flags & AVFMT_NOFILE) == 0) {
        const int openOutputResult = avio_open(&output->pb, outputPath.c_str(), AVIO_FLAG_WRITE);
        if (openOutputResult < 0) {
            return proxyFailure<std::uint64_t>(
                core::ErrorCode::FileOpenError,
                "Could not create proxy output file.",
                ffmpegError(openOutputResult));
        }
    }

    const int headerResult = avformat_write_header(output.get(), nullptr);
    if (headerResult < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not write proxy video header.",
            ffmpegError(headerResult));
    }

    SwsPtr scaler(sws_getContext(
        decoder->width,
        decoder->height,
        decoder->pix_fmt,
        encoderContext->width,
        encoderContext->height,
        encoderContext->pix_fmt,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr));
    if (!scaler) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not create proxy scaling context.");
    }

    FramePtr decodedFrame(av_frame_alloc());
    FramePtr scaledFrame(av_frame_alloc());
    PacketPtr inputPacket(av_packet_alloc());
    PacketPtr outputPacket(av_packet_alloc());
    if (!decodedFrame || !scaledFrame || !inputPacket || !outputPacket) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::OutOfMemoryError,
            "Could not allocate FFmpeg frame or packet for proxy generation.");
    }

    scaledFrame->format = encoderContext->pix_fmt;
    scaledFrame->width = encoderContext->width;
    scaledFrame->height = encoderContext->height;
    const int frameBufferResult = av_frame_get_buffer(scaledFrame.get(), 32);
    if (frameBufferResult < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::OutOfMemoryError,
            "Could not allocate proxy frame buffer.",
            ffmpegError(frameBufferResult));
    }

    const std::uint64_t estimatedFrameCount = sourceInfo.estimatedFrameCount > 0
        ? static_cast<std::uint64_t>(sourceInfo.estimatedFrameCount)
        : 0U;
    std::uint64_t processedFrames = 0U;

    const auto reportProgress = [&](bool complete, bool cancelled) {
        if (!progressCallback) {
            return;
        }

        const double percent = estimatedFrameCount == 0U
            ? (complete ? 100.0 : 0.0)
            : std::clamp(
                (static_cast<double>(processedFrames) * 100.0) / static_cast<double>(estimatedFrameCount),
                0.0,
                100.0);
        progressCallback(ProxyGenerationProgress {
            processedFrames,
            estimatedFrameCount,
            percent,
            complete,
            cancelled
        });
    };

    const auto cancelledError = [&]() {
        reportProgress(false, true);
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::ProcessingCancelledError,
            "Proxy generation was cancelled.",
            sourcePath.string());
    };

    const auto encodeAvailablePackets = [&]() -> std::optional<core::Error> {
        while (true) {
            const int receiveResult = avcodec_receive_packet(encoderContext.get(), outputPacket.get());
            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                return std::nullopt;
            }
            if (receiveResult < 0) {
                return proxyError(
                    core::ErrorCode::VideoEncodeError,
                    "Could not receive encoded proxy packet.",
                    ffmpegError(receiveResult));
            }

            av_packet_rescale_ts(outputPacket.get(), encoderContext->time_base, outputStream->time_base);
            outputPacket->stream_index = outputStream->index;
            const int writeResult = av_interleaved_write_frame(output.get(), outputPacket.get());
            av_packet_unref(outputPacket.get());
            if (writeResult < 0) {
                return proxyError(
                    core::ErrorCode::VideoEncodeError,
                    "Could not write encoded proxy packet.",
                    ffmpegError(writeResult));
            }
        }
    };

    const auto encodeFrame = [&](AVFrame* frame) -> std::optional<core::Error> {
        const int sendResult = avcodec_send_frame(encoderContext.get(), frame);
        if (sendResult < 0) {
            return proxyError(
                core::ErrorCode::VideoEncodeError,
                "Could not submit proxy frame to encoder.",
                ffmpegError(sendResult));
        }
        return encodeAvailablePackets();
    };

    const auto processDecodedFrame = [&]() -> std::optional<core::Error> {
        const int writableResult = av_frame_make_writable(scaledFrame.get());
        if (writableResult < 0) {
            return proxyError(
                core::ErrorCode::VideoEncodeError,
                "Could not make proxy frame writable.",
                ffmpegError(writableResult));
        }

        const int scaledHeight = sws_scale(
            scaler.get(),
            decodedFrame->data,
            decodedFrame->linesize,
            0,
            decoder->height,
            scaledFrame->data,
            scaledFrame->linesize);
        if (scaledHeight != encoderContext->height) {
            return proxyError(
                core::ErrorCode::VideoEncodeError,
                "Could not scale decoded frame for proxy output.");
        }

        scaledFrame->pts = static_cast<std::int64_t>(processedFrames);
        if (auto error = encodeFrame(scaledFrame.get())) {
            return error;
        }

        ++processedFrames;
        reportProgress(false, false);
        return std::nullopt;
    };

    const auto receiveDecodedFrames = [&]() -> std::optional<core::Error> {
        while (true) {
            if (stopToken.stop_requested()) {
                return proxyError(
                    core::ErrorCode::ProcessingCancelledError,
                    "Proxy generation was cancelled.",
                    sourcePath.string());
            }

            const int receiveResult = avcodec_receive_frame(decoder.get(), decodedFrame.get());
            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                return std::nullopt;
            }
            if (receiveResult < 0) {
                return proxyError(
                    core::ErrorCode::VideoDecodeError,
                    "Could not receive decoded source frame for proxy generation.",
                    ffmpegError(receiveResult));
            }

            if (auto error = processDecodedFrame()) {
                av_frame_unref(decodedFrame.get());
                return error;
            }
            av_frame_unref(decodedFrame.get());
        }
    };

    reportProgress(false, false);
    while (!stopToken.stop_requested()) {
        const int readResult = av_read_frame(input.get(), inputPacket.get());
        if (readResult == AVERROR_EOF) {
            break;
        }
        if (readResult < 0) {
            return proxyFailure<std::uint64_t>(
                core::ErrorCode::VideoDecodeError,
                "Could not read source packet for proxy generation.",
                ffmpegError(readResult));
        }

        if (inputPacket->stream_index != inputStreamIndex) {
            av_packet_unref(inputPacket.get());
            continue;
        }

        const int sendResult = avcodec_send_packet(decoder.get(), inputPacket.get());
        av_packet_unref(inputPacket.get());
        if (sendResult < 0) {
            return proxyFailure<std::uint64_t>(
                core::ErrorCode::VideoDecodeError,
                "Could not submit source packet to decoder.",
                ffmpegError(sendResult));
        }

        if (auto error = receiveDecodedFrames()) {
            if (error->code() == core::ErrorCode::ProcessingCancelledError) {
                return cancelledError();
            }
            return core::Result<std::uint64_t>::failure(*error);
        }
    }

    if (stopToken.stop_requested()) {
        return cancelledError();
    }

    const int decoderFlushResult = avcodec_send_packet(decoder.get(), nullptr);
    if (decoderFlushResult < 0 && decoderFlushResult != AVERROR_EOF) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoDecodeError,
            "Could not flush source decoder.",
            ffmpegError(decoderFlushResult));
    }
    if (auto error = receiveDecodedFrames()) {
        if (error->code() == core::ErrorCode::ProcessingCancelledError) {
            return cancelledError();
        }
        return core::Result<std::uint64_t>::failure(*error);
    }

    if (auto error = encodeFrame(nullptr)) {
        return core::Result<std::uint64_t>::failure(*error);
    }

    const int trailerResult = av_write_trailer(output.get());
    if (trailerResult < 0) {
        return proxyFailure<std::uint64_t>(
            core::ErrorCode::VideoEncodeError,
            "Could not finalize proxy video.",
            ffmpegError(trailerResult));
    }

    reportProgress(true, false);
    return core::Result<std::uint64_t>::success(processedFrames);
}

[[nodiscard]] ProxyMetadata makeMetadata(
    const VideoStreamInfo& sourceInfo,
    const VideoStreamInfo& proxyInfo,
    const std::filesystem::path& originalPath,
    const std::filesystem::path& proxyPath,
    ProxyResolution resolution,
    std::uint64_t generatedFrameCount)
{
    std::error_code fileError;
    const std::uintmax_t proxyBytes = std::filesystem::file_size(proxyPath, fileError);

    return ProxyMetadata {
        originalPath,
        proxyPath,
        sourceInfo.dimensions,
        proxyInfo.dimensions,
        resolution,
        proxyInfo.frameRate,
        proxyInfo.duration,
        sourceInfo.bitrate,
        generatedFrameCount,
        fileError ? 0U : proxyBytes,
        proxyInfo.codecName
    };
}

} // namespace

std::uint32_t proxyTargetHeight(ProxyResolution resolution) noexcept
{
    switch (resolution) {
    case ProxyResolution::P360:
        return 360U;
    case ProxyResolution::P540:
        return 540U;
    case ProxyResolution::P720:
        return 720U;
    }
    return 540U;
}

std::string proxyResolutionLabel(ProxyResolution resolution)
{
    return std::to_string(proxyTargetHeight(resolution)) + "p";
}

ImageDimensions proxyDimensionsFor(ImageDimensions source, ProxyResolution resolution) noexcept
{
    if (source.width == 0U || source.height == 0U) {
        return {};
    }

    std::uint32_t targetHeight = std::min(source.height, proxyTargetHeight(resolution));
    targetHeight = std::max<std::uint32_t>(2U, targetHeight);
    if ((targetHeight % 2U) != 0U) {
        --targetHeight;
    }

    const double scale = static_cast<double>(targetHeight) / static_cast<double>(source.height);
    auto targetWidth = static_cast<std::uint32_t>(std::max(2.0, std::round(static_cast<double>(source.width) * scale)));
    if ((targetWidth % 2U) != 0U) {
        --targetWidth;
    }
    targetWidth = std::max<std::uint32_t>(2U, targetWidth);

    return ImageDimensions { targetWidth, targetHeight };
}

ProxyRecommendation recommendProxy(const VideoStreamInfo& info, double measuredDecodeFps)
{
    const double sourceFps = rationalToDouble(info.frameRate);
    const std::string codec = lowerAscii(info.codecName);
    const bool highResolution = info.dimensions.height > 720U || info.dimensions.width > 1280U;
    const bool veryHighResolution = info.dimensions.height > 1080U || info.dimensions.width > 1920U;
    const bool highBitrate = info.bitrate > 18'000'000;
    const bool difficultCodec = codec.find("hevc") != std::string::npos
        || codec.find("h265") != std::string::npos
        || codec.find("av1") != std::string::npos
        || codec.find("vp9") != std::string::npos;
    const bool slowDecode = measuredDecodeFps > 0.0 && sourceFps > 0.0 && measuredDecodeFps < (sourceFps * 0.85);

    ProxyRecommendation recommendation;
    recommendation.recommended = highResolution || highBitrate || difficultCodec || slowDecode;
    if (!recommendation.recommended) {
        recommendation.suggestedResolution = ProxyResolution::P540;
        recommendation.reason = "Source media is within the current preview target.";
        return recommendation;
    }

    if (veryHighResolution) {
        recommendation.suggestedResolution = ProxyResolution::P720;
        recommendation.reason = "High-resolution media is likely to benefit from a 720p proxy.";
    } else if (highResolution || highBitrate) {
        recommendation.suggestedResolution = ProxyResolution::P540;
        recommendation.reason = "Source resolution or bitrate is above the lightweight preview target.";
    } else {
        recommendation.suggestedResolution = ProxyResolution::P360;
        recommendation.reason = "Codec or measured decode speed suggests using a compact proxy.";
    }
    return recommendation;
}

std::filesystem::path defaultProxyDirectory(const std::filesystem::path& sourcePath)
{
    const std::filesystem::path parent = sourcePath.has_parent_path()
        ? sourcePath.parent_path()
        : std::filesystem::current_path();
    return parent / ".colorcore-proxies";
}

std::filesystem::path proxyPathFor(
    const std::filesystem::path& sourcePath,
    ProxyResolution resolution,
    const std::filesystem::path& directory)
{
    return directory / (safeStem(sourcePath) + "_proxy_" + proxyResolutionLabel(resolution) + ".mp4");
}

core::Result<ProxyMetadata> generateProxy(
    const ProxyGenerationSettings& settings,
    std::stop_token stopToken,
    ProxyProgressCallback progressCallback)
{
    if (settings.sourcePath.empty() || settings.outputPath.empty()) {
        return proxyFailure<ProxyMetadata>(
            core::ErrorCode::InvalidParameterError,
            "Proxy generation requires source and output paths.");
    }

    auto sourceInfoResult = readVideoInfo(settings.sourcePath);
    if (!sourceInfoResult) {
        return proxyFailure<ProxyMetadata>(
            sourceInfoResult.error().code(),
            sourceInfoResult.error().message(),
            sourceInfoResult.error().detail());
    }

    const VideoStreamInfo sourceInfo = sourceInfoResult.value();
    const ImageDimensions proxyDimensions = proxyDimensionsFor(sourceInfo.dimensions, settings.resolution);
    if (proxyDimensions.width == 0U || proxyDimensions.height == 0U) {
        return proxyFailure<ProxyMetadata>(
            core::ErrorCode::InvalidParameterError,
            "Cannot generate a proxy for a source with invalid dimensions.",
            settings.sourcePath.string());
    }

    std::error_code directoryError;
    const std::filesystem::path outputParent = settings.outputPath.has_parent_path()
        ? settings.outputPath.parent_path()
        : std::filesystem::current_path();
    std::filesystem::create_directories(outputParent, directoryError);
    if (directoryError) {
        return proxyFailure<ProxyMetadata>(
            core::ErrorCode::FileOpenError,
            "Could not create proxy output directory.",
            directoryError.message());
    }

    const std::filesystem::path temporaryPath = temporaryOutputPath(settings.outputPath);
    std::error_code removeError;
    std::filesystem::remove(temporaryPath, removeError);

    auto frameCountResult = writeProxyFile(
        settings.sourcePath,
        temporaryPath,
        sourceInfo,
        proxyDimensions,
        settings.resolution,
        stopToken,
        progressCallback);
    if (!frameCountResult) {
        std::filesystem::remove(temporaryPath, removeError);
        return proxyFailure<ProxyMetadata>(
            frameCountResult.error().code(),
            frameCountResult.error().message(),
            frameCountResult.error().detail());
    }

    std::filesystem::remove(settings.outputPath, removeError);
    std::error_code renameError;
    std::filesystem::rename(temporaryPath, settings.outputPath, renameError);
    if (renameError) {
        std::filesystem::remove(temporaryPath, removeError);
        return proxyFailure<ProxyMetadata>(
            core::ErrorCode::FileOpenError,
            "Could not move completed proxy into place.",
            renameError.message());
    }

    auto proxyInfoResult = readVideoInfo(settings.outputPath);
    if (!proxyInfoResult) {
        return proxyFailure<ProxyMetadata>(
            proxyInfoResult.error().code(),
            "Generated proxy could not be reopened.",
            proxyInfoResult.error().detail());
    }

    return core::Result<ProxyMetadata>::success(makeMetadata(
        sourceInfo,
        proxyInfoResult.value(),
        settings.sourcePath,
        settings.outputPath,
        settings.resolution,
        frameCountResult.value()));
}

core::Result<ProxyMetadata> relinkProxy(
    const std::filesystem::path& originalPath,
    const std::filesystem::path& proxyPath)
{
    auto originalInfoResult = readVideoInfo(originalPath);
    if (!originalInfoResult) {
        return proxyFailure<ProxyMetadata>(
            originalInfoResult.error().code(),
            originalInfoResult.error().message(),
            originalInfoResult.error().detail());
    }

    auto proxyInfoResult = readVideoInfo(proxyPath);
    if (!proxyInfoResult) {
        return proxyFailure<ProxyMetadata>(
            proxyInfoResult.error().code(),
            proxyInfoResult.error().message(),
            proxyInfoResult.error().detail());
    }

    const ProxyResolution inferredResolution = resolutionFromHeight(proxyInfoResult.value().dimensions.height);
    return core::Result<ProxyMetadata>::success(makeMetadata(
        originalInfoResult.value(),
        proxyInfoResult.value(),
        originalPath,
        proxyPath,
        inferredResolution,
        proxyInfoResult.value().estimatedFrameCount > 0
            ? static_cast<std::uint64_t>(proxyInfoResult.value().estimatedFrameCount)
            : 0U));
}

std::optional<core::Error> deleteProxy(const ProxyMetadata& metadata)
{
    std::error_code error;
    std::filesystem::remove(metadata.proxyPath, error);
    if (error) {
        return proxyError(
            core::ErrorCode::FileOpenError,
            "Could not delete proxy media.",
            error.message());
    }
    return std::nullopt;
}

void attachProxy(ProxySelection& selection, ProxyMetadata metadata)
{
    selection.proxy = std::move(metadata);
}

void clearProxy(ProxySelection& selection)
{
    selection.proxy.reset();
    selection.previewSource = PreviewMediaSource::Original;
}

std::optional<core::Error> setPreviewSource(ProxySelection& selection, PreviewMediaSource source)
{
    if (source == PreviewMediaSource::Proxy && !selection.proxy) {
        return proxyError(
            core::ErrorCode::InvalidParameterError,
            "Cannot use proxy preview because no proxy is linked.");
    }

    selection.previewSource = source;
    return std::nullopt;
}

std::filesystem::path previewSourcePath(const ProxySelection& selection)
{
    if (selection.previewSource == PreviewMediaSource::Proxy && selection.proxy) {
        return selection.proxy->proxyPath;
    }
    return selection.originalPath;
}

std::filesystem::path exportSourcePath(const ProxySelection& selection)
{
    return selection.originalPath;
}

ProxyGenerationJob::ProxyGenerationJob(ProxyGenerationSettings settings)
    : settings_(std::move(settings))
{
    running_.store(true, std::memory_order_release);
    worker_ = std::jthread([this](std::stop_token stopToken) {
        run(stopToken);
    });
}

ProxyGenerationJob::~ProxyGenerationJob()
{
    cancel();
    wait();
}

void ProxyGenerationJob::cancel()
{
    worker_.request_stop();
}

void ProxyGenerationJob::wait()
{
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool ProxyGenerationJob::isRunning() const noexcept
{
    return running_.load(std::memory_order_acquire);
}

ProxyGenerationProgress ProxyGenerationJob::progress() const
{
    const std::lock_guard lock(mutex_);
    return progress_;
}

std::optional<ProxyGenerationResult> ProxyGenerationJob::result() const
{
    const std::lock_guard lock(mutex_);
    return result_;
}

void ProxyGenerationJob::run(std::stop_token stopToken)
{
    auto result = generateProxy(settings_, stopToken, [this](const ProxyGenerationProgress& progress) {
        const std::lock_guard lock(mutex_);
        progress_ = progress;
    });

    {
        const std::lock_guard lock(mutex_);
        if (result) {
            progress_.complete = true;
            progress_.percent = 100.0;
            result_ = ProxyGenerationResult {
                std::move(result).value(),
                std::nullopt
            };
        } else {
            progress_.cancelled = result.error().code() == core::ErrorCode::ProcessingCancelledError;
            result_ = ProxyGenerationResult {
                std::nullopt,
                std::move(result).error()
            };
        }
    }

    running_.store(false, std::memory_order_release);
}

} // namespace colorcore::media
