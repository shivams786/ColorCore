#include "colorcore/export/ExportManager.hpp"

#include "colorcore/core/Error.hpp"
#include "colorcore/media/VideoPlaybackSession.hpp"
#include "colorcore/processing/ColorConversion.hpp"
#include "colorcore/processing/ProcessingGraph.hpp"
#include "colorcore/processing/ProcessingWorkspace.hpp"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace colorcore::exporting {
namespace {

struct InputFormatDeleter final {
    void operator()(AVFormatContext* context) const noexcept {
        if (context != nullptr) {
            AVFormatContext* input = context;
            avformat_close_input(&input);
        }
    }
};

struct OutputFormatDeleter final {
    void operator()(AVFormatContext* context) const noexcept {
        if (context != nullptr) {
            if ((context->oformat->flags & AVFMT_NOFILE) == 0 && context->pb != nullptr) {
                avio_closep(&context->pb);
            }
            avformat_free_context(context);
        }
    }
};

struct CodecDeleter final {
    void operator()(AVCodecContext* context) const noexcept {
        avcodec_free_context(&context);
    }
};

struct FrameDeleter final {
    void operator()(AVFrame* frame) const noexcept {
        av_frame_free(&frame);
    }
};

struct PacketDeleter final {
    void operator()(AVPacket* packet) const noexcept {
        av_packet_free(&packet);
    }
};

struct SwsDeleter final {
    void operator()(SwsContext* context) const noexcept {
        sws_freeContext(context);
    }
};

using InputFormatPtr = std::unique_ptr<AVFormatContext, InputFormatDeleter>;
using OutputFormatPtr = std::unique_ptr<AVFormatContext, OutputFormatDeleter>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using SwsPtr = std::unique_ptr<SwsContext, SwsDeleter>;

[[nodiscard]] std::string ffmpegError(int code) {
    char buffer[AV_ERROR_MAX_STRING_SIZE]{};
    if (av_strerror(code, buffer, sizeof(buffer)) == 0) {
        return std::string(buffer);
    }
    return "Unknown FFmpeg error";
}

[[nodiscard]] core::Error exportError(core::ErrorCode code, std::string message, std::string detail = {}) {
    return core::Error(code, std::move(message), std::move(detail));
}

template <typename T>
[[nodiscard]] core::Result<T> exportFailure(core::ErrorCode code, std::string message, std::string detail = {}) {
    return core::Result<T>::failure(exportError(code, std::move(message), std::move(detail)));
}

[[nodiscard]] std::string pathToUtf8(const std::filesystem::path& path) {
    return path.string();
}

[[nodiscard]] std::string lowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

[[nodiscard]] std::filesystem::path temporaryOutputPath(const std::filesystem::path& outputPath) {
    std::filesystem::path temporary = outputPath;
    temporary += ".tmp";
    return temporary;
}

[[nodiscard]] std::uintmax_t fileSizeOrZero(const std::filesystem::path& path) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    return error ? 0U : size;
}

[[nodiscard]] std::optional<core::Error> prepareOutputPath(const std::filesystem::path& outputPath,
                                                           bool allowOverwrite) {
    if (outputPath.empty()) {
        return exportError(core::ErrorCode::InvalidParameterError, "Export requires a non-empty output path.");
    }

    std::error_code existsError;
    const bool outputExists = std::filesystem::exists(outputPath, existsError);
    if (existsError) {
        return exportError(core::ErrorCode::FileOpenError, "Could not inspect export output path.",
                           existsError.message());
    }

    if (outputExists && !allowOverwrite) {
        return exportError(core::ErrorCode::FileOpenError, "Export output already exists.", outputPath.string());
    }

    std::error_code directoryError;
    const std::filesystem::path parent =
        outputPath.has_parent_path() ? outputPath.parent_path() : std::filesystem::current_path();
    std::filesystem::create_directories(parent, directoryError);
    if (directoryError) {
        return exportError(core::ErrorCode::FileOpenError, "Could not create export output directory.",
                           directoryError.message());
    }

    return std::nullopt;
}

[[nodiscard]] int checkedCvDimension(std::uint32_t value) {
    const auto maximum = static_cast<std::uint32_t>(std::numeric_limits<int>::max());
    return static_cast<int>(std::min(value, maximum));
}

[[nodiscard]] int checkedQuality(int quality) noexcept {
    return std::clamp(quality, 1, 100);
}

[[nodiscard]] processing::FrameDimensions imageOutputDimensions(processing::FrameDimensions input,
                                                                const ImageExportSettings& settings) {
    if (settings.resizeDimensions) {
        return *settings.resizeDimensions;
    }
    return input;
}

[[nodiscard]] std::optional<core::Error> validateImageSettings(processing::FrameView frame,
                                                               const ImageExportSettings& settings) {
    if (frame.pixels == nullptr || frame.dimensions.width == 0U || frame.dimensions.height == 0U) {
        return exportError(core::ErrorCode::InvalidImageError, "Cannot export an empty image frame.");
    }

    if (auto error = prepareOutputPath(settings.outputPath, settings.allowOverwrite)) {
        return error;
    }

    if (settings.resizeDimensions &&
        (settings.resizeDimensions->width == 0U || settings.resizeDimensions->height == 0U)) {
        return exportError(core::ErrorCode::InvalidParameterError, "Image export resize dimensions must be non-zero.");
    }

    return std::nullopt;
}

[[nodiscard]] std::vector<int> imageWriteParameters(ImageExportFormat format, int quality) {
    const int checked = checkedQuality(quality);
    switch (format) {
    case ImageExportFormat::Jpeg:
        return {cv::IMWRITE_JPEG_QUALITY, checked};
    case ImageExportFormat::Png: {
        const int compression =
            std::clamp(static_cast<int>(std::lround((100.0 - static_cast<double>(checked)) / 12.5)), 0, 9);
        return {cv::IMWRITE_PNG_COMPRESSION, compression};
    }
    case ImageExportFormat::Tiff:
    case ImageExportFormat::Exr:
        return {};
    }

    return {};
}

[[nodiscard]] cv::Mat frameToBgr32F(processing::FrameView frame) {
    cv::Mat bgr(checkedCvDimension(frame.dimensions.height), checkedCvDimension(frame.dimensions.width), CV_32FC3);

    for (std::uint32_t y = 0; y < frame.dimensions.height; ++y) {
        const float* sourceRow = frame.row(y);
        auto* destinationRow = bgr.ptr<cv::Vec3f>(checkedCvDimension(y));
        for (std::uint32_t x = 0; x < frame.dimensions.width; ++x) {
            const std::size_t sourceOffset = static_cast<std::size_t>(x) * processing::rgbaChannelCount;
            destinationRow[x] =
                cv::Vec3f(sourceRow[sourceOffset + 2U], sourceRow[sourceOffset + 1U], sourceRow[sourceOffset]);
        }
    }

    return bgr;
}

[[nodiscard]] AVRational frameRateForEncoder(media::Rational frameRate) noexcept {
    if (frameRate.numerator <= 0 || frameRate.denominator <= 0) {
        return AVRational{30, 1};
    }
    return AVRational{frameRate.numerator, frameRate.denominator};
}

[[nodiscard]] AVRational timeBaseForFrameRate(AVRational frameRate) noexcept {
    if (frameRate.num <= 0 || frameRate.den <= 0) {
        return AVRational{1, 30};
    }
    return AVRational{frameRate.den, frameRate.num};
}

[[nodiscard]] media::Rational rationalFromAv(AVRational value) noexcept {
    return media::Rational{value.num, value.den == 0 ? 1 : value.den};
}

[[nodiscard]] media::ImageDimensions makeEvenVideoDimensions(media::ImageDimensions dimensions) noexcept {
    if (dimensions.width < 2U || dimensions.height < 2U) {
        return {};
    }

    if ((dimensions.width % 2U) != 0U) {
        --dimensions.width;
    }
    if ((dimensions.height % 2U) != 0U) {
        --dimensions.height;
    }

    if (dimensions.width < 2U || dimensions.height < 2U) {
        return {};
    }
    return dimensions;
}

[[nodiscard]] std::optional<core::Error> validateVideoSettings(const VideoExportSettings& settings,
                                                               media::ImageDimensions sourceDimensions) {
    if (settings.sourcePath.empty()) {
        return exportError(core::ErrorCode::InvalidParameterError, "Video export requires a source path.");
    }
    if (auto error = prepareOutputPath(settings.outputPath, settings.allowOverwrite)) {
        return error;
    }
    if (settings.crf < 0 || settings.crf > 51) {
        return exportError(core::ErrorCode::InvalidParameterError, "H.264 CRF must be between 0 and 51.");
    }
    if (settings.bitrateBitsPerSecond < 0) {
        return exportError(core::ErrorCode::InvalidParameterError, "Video export bitrate must not be negative.");
    }
    if (settings.frameRate && (settings.frameRate->numerator <= 0 || settings.frameRate->denominator <= 0)) {
        return exportError(core::ErrorCode::InvalidParameterError, "Video export frame rate must be positive.");
    }
    if (settings.outputDimensions &&
        (settings.outputDimensions->width == 0U || settings.outputDimensions->height == 0U)) {
        return exportError(core::ErrorCode::InvalidParameterError, "Video export dimensions must be non-zero.");
    }

    const media::ImageDimensions dimensions =
        makeEvenVideoDimensions(settings.outputDimensions.value_or(sourceDimensions));
    if (dimensions.width == 0U || dimensions.height == 0U) {
        return exportError(core::ErrorCode::InvalidParameterError, "Video export dimensions must be at least 2 x 2.");
    }

    return std::nullopt;
}

[[nodiscard]] core::Result<InputFormatPtr> openInput(const std::filesystem::path& path) {
    AVFormatContext* rawFormat = nullptr;
    const std::string inputPath = pathToUtf8(path);
    const int openResult = avformat_open_input(&rawFormat, inputPath.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        return exportFailure<InputFormatPtr>(core::ErrorCode::VideoDecodeError,
                                             "Could not open source video for export.", ffmpegError(openResult));
    }

    InputFormatPtr format(rawFormat);
    const int infoResult = avformat_find_stream_info(format.get(), nullptr);
    if (infoResult < 0) {
        return exportFailure<InputFormatPtr>(core::ErrorCode::VideoDecodeError,
                                             "Could not read source video stream information for export.",
                                             ffmpegError(infoResult));
    }

    return core::Result<InputFormatPtr>::success(std::move(format));
}

[[nodiscard]] int findVideoStream(AVFormatContext& format) {
    return av_find_best_stream(&format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
}

[[nodiscard]] core::Result<CodecPtr> openDecoder(const AVStream& stream) {
    const AVCodec* decoder = avcodec_find_decoder(stream.codecpar->codec_id);
    if (decoder == nullptr) {
        return exportFailure<CodecPtr>(core::ErrorCode::VideoDecodeError,
                                       "No FFmpeg decoder is available for the export source.",
                                       avcodec_get_name(stream.codecpar->codec_id));
    }

    CodecPtr decoderContext(avcodec_alloc_context3(decoder));
    if (!decoderContext) {
        return exportFailure<CodecPtr>(core::ErrorCode::OutOfMemoryError,
                                       "Could not allocate FFmpeg decoder context for export.");
    }

    const int copyResult = avcodec_parameters_to_context(decoderContext.get(), stream.codecpar);
    if (copyResult < 0) {
        return exportFailure<CodecPtr>(core::ErrorCode::VideoDecodeError,
                                       "Could not copy export source codec parameters.", ffmpegError(copyResult));
    }

    const int openResult = avcodec_open2(decoderContext.get(), decoder, nullptr);
    if (openResult < 0) {
        return exportFailure<CodecPtr>(core::ErrorCode::VideoDecodeError, "Could not open FFmpeg decoder for export.",
                                       ffmpegError(openResult));
    }

    return core::Result<CodecPtr>::success(std::move(decoderContext));
}

[[nodiscard]] std::uint8_t toByte(float value) noexcept {
    const float clamped = std::clamp(value, 0.0F, 1.0F);
    return static_cast<std::uint8_t>(std::lround(clamped * 255.0F));
}

[[nodiscard]] std::optional<core::Error> validateRgbaDimensions(media::ImageDimensions dimensions) {
    if (dimensions.width == 0U || dimensions.height == 0U) {
        return exportError(core::ErrorCode::InvalidImageError,
                           "Cannot process a video export frame with invalid dimensions.");
    }

    const std::size_t pixelCount =
        static_cast<std::size_t>(dimensions.width) * static_cast<std::size_t>(dimensions.height);
    if (pixelCount > (std::numeric_limits<std::size_t>::max() / processing::rgbaChannelCount)) {
        return exportError(core::ErrorCode::OutOfMemoryError, "The video export frame is too large to process.");
    }

    return std::nullopt;
}

[[nodiscard]] std::optional<core::Error> copyRgbaBytesToFloatFrame(std::span<const std::uint8_t> rgbaBytes,
                                                                   media::ImageDimensions dimensions,
                                                                   processing::MutableFrameView output) {
    if (auto error = validateRgbaDimensions(dimensions)) {
        return error;
    }

    if (output.pixels == nullptr || output.dimensions.width != dimensions.width ||
        output.dimensions.height != dimensions.height ||
        output.strideFloats < dimensions.width * processing::rgbaChannelCount) {
        return exportError(core::ErrorCode::InvalidImageError,
                           "Reusable video export source frame does not match decoded dimensions.");
    }

    const std::size_t rowBytes = static_cast<std::size_t>(dimensions.width) * processing::rgbaChannelCount;
    const std::size_t expectedSize = rowBytes * static_cast<std::size_t>(dimensions.height);
    if (rgbaBytes.size() != expectedSize) {
        return exportError(core::ErrorCode::InvalidImageError,
                           "Decoded export frame buffer does not match its dimensions.");
    }

    for (std::uint32_t y = 0; y < dimensions.height; ++y) {
        const std::uint8_t* sourceRow = rgbaBytes.data() + (static_cast<std::size_t>(y) * rowBytes);
        float* destinationRow = output.row(y);
        for (std::size_t index = 0; index < rowBytes; ++index) {
            destinationRow[index] = static_cast<float>(sourceRow[index]) / 255.0F;
        }
    }

    return std::nullopt;
}

[[nodiscard]] std::optional<core::Error> copyFrameToRgba8(processing::FrameView frame,
                                                          std::vector<std::uint8_t>& output) {
    if (frame.dimensions.width == 0U || frame.dimensions.height == 0U || frame.pixels == nullptr) {
        return exportError(core::ErrorCode::InvalidImageError,
                           "Cannot convert an empty processing frame to RGBA8 for video export.");
    }

    if (frame.strideFloats < frame.dimensions.width * processing::rgbaChannelCount) {
        return exportError(core::ErrorCode::InvalidImageError,
                           "Processed video export frame has an invalid row stride.");
    }

    const std::size_t rowBytes = static_cast<std::size_t>(frame.dimensions.width) * processing::rgbaChannelCount;
    const std::size_t outputBytes = rowBytes * static_cast<std::size_t>(frame.dimensions.height);
    output.resize(outputBytes);

    for (std::uint32_t y = 0; y < frame.dimensions.height; ++y) {
        const float* sourceRow = frame.row(y);
        const std::size_t destinationRowOffset = static_cast<std::size_t>(y) * rowBytes;
        for (std::uint32_t x = 0; x < frame.dimensions.width; ++x) {
            const std::size_t sourceOffset = static_cast<std::size_t>(x) * processing::rgbaChannelCount;
            const std::size_t destinationOffset = destinationRowOffset + sourceOffset;
            output[destinationOffset] = toByte(sourceRow[sourceOffset]);
            output[destinationOffset + 1U] = toByte(sourceRow[sourceOffset + 1U]);
            output[destinationOffset + 2U] = toByte(sourceRow[sourceOffset + 2U]);
            output[destinationOffset + 3U] = toByte(sourceRow[sourceOffset + 3U]);
        }
    }

    return std::nullopt;
}

struct VideoWriterContext final {
    OutputFormatPtr output;
    CodecPtr encoder;
    AVStream* stream = nullptr;
    FramePtr encodedFrame;
    PacketPtr outputPacket;
    SwsPtr rgbaToYuvScaler;
    media::ImageDimensions outputDimensions{};
    media::Rational outputFrameRate{};
};

[[nodiscard]] const AVCodec* findH264Encoder() {
    const AVCodec* encoder = avcodec_find_encoder_by_name("libx264");
    if (encoder != nullptr) {
        return encoder;
    }
    return avcodec_find_encoder(AV_CODEC_ID_H264);
}

[[nodiscard]] core::Result<VideoWriterContext> createVideoWriter(const std::filesystem::path& temporaryPath,
                                                                 media::ImageDimensions sourceDimensions,
                                                                 media::ImageDimensions outputDimensions,
                                                                 media::Rational frameRate,
                                                                 const VideoExportSettings& settings) {
    const AVCodec* encoder = findH264Encoder();
    if (encoder == nullptr) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "No FFmpeg H.264 encoder is available.");
    }

    AVFormatContext* rawOutput = nullptr;
    const std::string outputPath = pathToUtf8(temporaryPath);
    const int outputContextResult = avformat_alloc_output_context2(&rawOutput, nullptr, "mp4", outputPath.c_str());
    if (outputContextResult < 0 || rawOutput == nullptr) {
        return exportFailure<VideoWriterContext>(
            core::ErrorCode::VideoEncodeError, "Could not allocate FFmpeg output context for video export.",
            outputContextResult < 0 ? ffmpegError(outputContextResult) : std::string{});
    }
    OutputFormatPtr output(rawOutput);

    AVStream* outputStream = avformat_new_stream(output.get(), encoder);
    if (outputStream == nullptr) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "Could not create video export stream.");
    }

    CodecPtr encoderContext(avcodec_alloc_context3(encoder));
    if (!encoderContext) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::OutOfMemoryError,
                                                 "Could not allocate FFmpeg encoder context for export.");
    }

    const AVRational encoderFrameRate = frameRateForEncoder(frameRate);
    encoderContext->codec_id = encoder->id;
    encoderContext->codec_type = AVMEDIA_TYPE_VIDEO;
    encoderContext->width = static_cast<int>(outputDimensions.width);
    encoderContext->height = static_cast<int>(outputDimensions.height);
    encoderContext->pix_fmt = AV_PIX_FMT_YUV420P;
    encoderContext->time_base = timeBaseForFrameRate(encoderFrameRate);
    encoderContext->framerate = encoderFrameRate;
    encoderContext->gop_size = 30;
    encoderContext->max_b_frames = 0;
    if (settings.bitrateBitsPerSecond > 0) {
        encoderContext->bit_rate = settings.bitrateBitsPerSecond;
    }

    if ((output->oformat->flags & AVFMT_GLOBALHEADER) != 0) {
        encoderContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    if (std::string_view(encoder->name) == "libx264") {
        static_cast<void>(av_opt_set(encoderContext->priv_data, "preset", "veryfast", 0));
        if (settings.bitrateBitsPerSecond == 0) {
            static_cast<void>(av_opt_set_int(encoderContext->priv_data, "crf", settings.crf, 0));
        }
    }

    const int encoderOpenResult = avcodec_open2(encoderContext.get(), encoder, nullptr);
    if (encoderOpenResult < 0) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "Could not open FFmpeg H.264 encoder for export.",
                                                 ffmpegError(encoderOpenResult));
    }

    outputStream->time_base = encoderContext->time_base;
    outputStream->avg_frame_rate = encoderFrameRate;
    const int parametersResult = avcodec_parameters_from_context(outputStream->codecpar, encoderContext.get());
    if (parametersResult < 0) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "Could not copy video export encoder parameters.",
                                                 ffmpegError(parametersResult));
    }

    if ((output->oformat->flags & AVFMT_NOFILE) == 0) {
        const int openOutputResult = avio_open(&output->pb, outputPath.c_str(), AVIO_FLAG_WRITE);
        if (openOutputResult < 0) {
            return exportFailure<VideoWriterContext>(core::ErrorCode::FileOpenError,
                                                     "Could not create video export output file.",
                                                     ffmpegError(openOutputResult));
        }
    }

    const int headerResult = avformat_write_header(output.get(), nullptr);
    if (headerResult < 0) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "Could not write video export header.", ffmpegError(headerResult));
    }

    SwsPtr rgbaToYuv(sws_getContext(static_cast<int>(sourceDimensions.width), static_cast<int>(sourceDimensions.height),
                                    AV_PIX_FMT_RGBA, encoderContext->width, encoderContext->height,
                                    encoderContext->pix_fmt, SWS_BILINEAR, nullptr, nullptr, nullptr));
    if (!rgbaToYuv) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::VideoEncodeError,
                                                 "Could not create video export pixel converter.");
    }

    FramePtr encodedFrame(av_frame_alloc());
    PacketPtr outputPacket(av_packet_alloc());
    if (!encodedFrame || !outputPacket) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::OutOfMemoryError,
                                                 "Could not allocate FFmpeg frame or packet for video export.");
    }

    encodedFrame->format = encoderContext->pix_fmt;
    encodedFrame->width = encoderContext->width;
    encodedFrame->height = encoderContext->height;
    const int frameBufferResult = av_frame_get_buffer(encodedFrame.get(), 32);
    if (frameBufferResult < 0) {
        return exportFailure<VideoWriterContext>(core::ErrorCode::OutOfMemoryError,
                                                 "Could not allocate video export frame buffer.",
                                                 ffmpegError(frameBufferResult));
    }

    return core::Result<VideoWriterContext>::success(VideoWriterContext{
        std::move(output), std::move(encoderContext), outputStream, std::move(encodedFrame), std::move(outputPacket),
        std::move(rgbaToYuv), outputDimensions, rationalFromAv(encoderFrameRate)});
}

[[nodiscard]] std::optional<core::Error> receiveAndWritePackets(VideoWriterContext& writer) {
    while (true) {
        const int receiveResult = avcodec_receive_packet(writer.encoder.get(), writer.outputPacket.get());
        if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
            return std::nullopt;
        }
        if (receiveResult < 0) {
            return exportError(core::ErrorCode::VideoEncodeError, "Could not receive encoded video export packet.",
                               ffmpegError(receiveResult));
        }

        av_packet_rescale_ts(writer.outputPacket.get(), writer.encoder->time_base, writer.stream->time_base);
        writer.outputPacket->stream_index = writer.stream->index;
        const int writeResult = av_interleaved_write_frame(writer.output.get(), writer.outputPacket.get());
        av_packet_unref(writer.outputPacket.get());
        if (writeResult < 0) {
            return exportError(core::ErrorCode::VideoEncodeError, "Could not write encoded video export packet.",
                               ffmpegError(writeResult));
        }
    }
}

[[nodiscard]] std::optional<core::Error> encodeFrame(VideoWriterContext& writer, AVFrame* frame) {
    const int sendResult = avcodec_send_frame(writer.encoder.get(), frame);
    if (sendResult < 0) {
        return exportError(core::ErrorCode::VideoEncodeError,
                           "Could not submit processed frame to video export encoder.", ffmpegError(sendResult));
    }
    return receiveAndWritePackets(writer);
}

[[nodiscard]] std::optional<core::Error> encodeProcessedFrame(VideoWriterContext& writer,
                                                              const std::vector<std::uint8_t>& processedRgba,
                                                              processing::FrameDimensions sourceDimensions,
                                                              std::uint64_t frameIndex) {
    const int writableResult = av_frame_make_writable(writer.encodedFrame.get());
    if (writableResult < 0) {
        return exportError(core::ErrorCode::VideoEncodeError, "Could not make video export frame writable.",
                           ffmpegError(writableResult));
    }

    const std::size_t bytesPerLine = static_cast<std::size_t>(sourceDimensions.width) * processing::rgbaChannelCount;
    const std::uint8_t* sourceData[4] = {processedRgba.data(), nullptr, nullptr, nullptr};
    int sourceLinesize[4] = {static_cast<int>(bytesPerLine), 0, 0, 0};
    const int scaledHeight =
        sws_scale(writer.rgbaToYuvScaler.get(), sourceData, sourceLinesize, 0,
                  static_cast<int>(sourceDimensions.height), writer.encodedFrame->data, writer.encodedFrame->linesize);
    if (scaledHeight != writer.encoder->height) {
        return exportError(core::ErrorCode::VideoEncodeError, "Could not convert processed frame for video export.");
    }

    writer.encodedFrame->pts = static_cast<std::int64_t>(frameIndex);
    return encodeFrame(writer, writer.encodedFrame.get());
}

[[nodiscard]] core::Result<VideoExportResult> writeVideoFile(const VideoExportSettings& settings,
                                                             const std::filesystem::path& temporaryPath,
                                                             const media::VideoStreamInfo& sourceInfo,
                                                             std::stop_token stopToken,
                                                             const VideoExportProgressCallback& progressCallback) {
    if (stopToken.stop_requested()) {
        return exportFailure<VideoExportResult>(core::ErrorCode::ProcessingCancelledError,
                                                "Video export was cancelled.", settings.sourcePath.string());
    }

    auto inputResult = openInput(settings.sourcePath);
    if (!inputResult) {
        return exportFailure<VideoExportResult>(inputResult.error().code(), inputResult.error().message(),
                                                inputResult.error().detail());
    }

    InputFormatPtr input = std::move(inputResult).value();
    const int inputStreamIndex = findVideoStream(*input);
    if (inputStreamIndex < 0) {
        return exportFailure<VideoExportResult>(core::ErrorCode::VideoDecodeError,
                                                "The export source does not contain a supported video stream.",
                                                settings.sourcePath.string());
    }

    const AVStream* inputStream = input->streams[inputStreamIndex];
    auto decoderResult = openDecoder(*inputStream);
    if (!decoderResult) {
        return exportFailure<VideoExportResult>(decoderResult.error().code(), decoderResult.error().message(),
                                                decoderResult.error().detail());
    }
    CodecPtr decoder = std::move(decoderResult).value();

    const media::ImageDimensions outputDimensions =
        makeEvenVideoDimensions(settings.outputDimensions.value_or(sourceInfo.dimensions));
    const media::Rational outputFrameRate = settings.frameRate.value_or(sourceInfo.frameRate);
    auto writerResult =
        createVideoWriter(temporaryPath, sourceInfo.dimensions, outputDimensions, outputFrameRate, settings);
    if (!writerResult) {
        return exportFailure<VideoExportResult>(writerResult.error().code(), writerResult.error().message(),
                                                writerResult.error().detail());
    }
    VideoWriterContext writer = std::move(writerResult).value();

    SwsPtr decoderToRgba(sws_getContext(decoder->width, decoder->height, decoder->pix_fmt, decoder->width,
                                        decoder->height, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr));
    if (!decoderToRgba) {
        return exportFailure<VideoExportResult>(core::ErrorCode::VideoDecodeError,
                                                "Could not create export source pixel converter.");
    }

    FramePtr decodedFrame(av_frame_alloc());
    PacketPtr inputPacket(av_packet_alloc());
    if (!decodedFrame || !inputPacket) {
        return exportFailure<VideoExportResult>(core::ErrorCode::OutOfMemoryError,
                                                "Could not allocate FFmpeg frame or packet for video export.");
    }

    const std::size_t sourceRowBytes =
        static_cast<std::size_t>(sourceInfo.dimensions.width) * processing::rgbaChannelCount;
    std::vector<std::uint8_t> sourceRgba(sourceRowBytes * static_cast<std::size_t>(sourceInfo.dimensions.height), 0U);
    processing::Frame sourceFrame(
        processing::FrameDimensions{sourceInfo.dimensions.width, sourceInfo.dimensions.height});
    std::vector<std::uint8_t> processedRgba(sourceRgba.size(), 0U);
    processing::ProcessingGraph graph;
    processing::ProcessingWorkspace workspace;
    const std::uint64_t estimatedFrameCount =
        sourceInfo.estimatedFrameCount > 0 ? static_cast<std::uint64_t>(sourceInfo.estimatedFrameCount) : 0U;
    std::uint64_t processedFrames = 0U;
    const auto startTime = std::chrono::steady_clock::now();

    const auto reportProgress = [&](bool complete, bool cancelled) {
        if (!progressCallback) {
            return;
        }

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime);
        const double elapsedSeconds = static_cast<double>(elapsed.count()) / 1'000'000.0;
        const double fps = elapsedSeconds > 0.0 ? static_cast<double>(processedFrames) / elapsedSeconds : 0.0;
        const double percent =
            estimatedFrameCount == 0U
                ? (complete ? 100.0 : 0.0)
                : std::clamp((static_cast<double>(processedFrames) * 100.0) / static_cast<double>(estimatedFrameCount),
                             0.0, 100.0);
        progressCallback(VideoExportProgress{processedFrames, estimatedFrameCount, complete ? 100.0 : percent, fps,
                                             complete, cancelled});
    };

    const auto cancelledError = [&]() {
        reportProgress(false, true);
        return exportFailure<VideoExportResult>(core::ErrorCode::ProcessingCancelledError,
                                                "Video export was cancelled.", settings.sourcePath.string());
    };

    const auto processDecodedFrame = [&]() -> std::optional<core::Error> {
        if (stopToken.stop_requested()) {
            return exportError(core::ErrorCode::ProcessingCancelledError, "Video export was cancelled.",
                               settings.sourcePath.string());
        }

        std::uint8_t* destinationData[4] = {sourceRgba.data(), nullptr, nullptr, nullptr};
        int destinationLinesize[4] = {static_cast<int>(sourceRowBytes), 0, 0, 0};
        const int scaledHeight = sws_scale(decoderToRgba.get(), decodedFrame->data, decodedFrame->linesize, 0,
                                           decoder->height, destinationData, destinationLinesize);
        if (scaledHeight != decoder->height) {
            return exportError(core::ErrorCode::VideoDecodeError, "Could not convert decoded export frame to RGBA.");
        }

        if (auto error = copyRgbaBytesToFloatFrame(sourceRgba, sourceInfo.dimensions, sourceFrame.mutableView())) {
            return error;
        }

        auto processedResult = graph.process(sourceFrame.view(), settings.processingParameters, workspace);
        if (!processedResult) {
            return processedResult.error();
        }

        const processing::FrameView processedFrame = processedResult.value();
        if (auto error = copyFrameToRgba8(processedFrame, processedRgba)) {
            return error;
        }

        if (auto error = encodeProcessedFrame(writer, processedRgba, processedFrame.dimensions, processedFrames)) {
            return error;
        }

        ++processedFrames;
        reportProgress(false, false);
        return std::nullopt;
    };

    const auto receiveDecodedFrames = [&]() -> std::optional<core::Error> {
        while (true) {
            if (stopToken.stop_requested()) {
                return exportError(core::ErrorCode::ProcessingCancelledError, "Video export was cancelled.",
                                   settings.sourcePath.string());
            }

            const int receiveResult = avcodec_receive_frame(decoder.get(), decodedFrame.get());
            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
                return std::nullopt;
            }
            if (receiveResult < 0) {
                return exportError(core::ErrorCode::VideoDecodeError,
                                   "Could not receive decoded source frame for video export.",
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
            return exportFailure<VideoExportResult>(core::ErrorCode::VideoDecodeError,
                                                    "Could not read source packet for video export.",
                                                    ffmpegError(readResult));
        }

        if (inputPacket->stream_index != inputStreamIndex) {
            av_packet_unref(inputPacket.get());
            continue;
        }

        int sendResult = avcodec_send_packet(decoder.get(), inputPacket.get());
        if (sendResult == AVERROR(EAGAIN)) {
            if (auto error = receiveDecodedFrames()) {
                av_packet_unref(inputPacket.get());
                if (error->code() == core::ErrorCode::ProcessingCancelledError) {
                    return cancelledError();
                }
                return core::Result<VideoExportResult>::failure(*error);
            }
            sendResult = avcodec_send_packet(decoder.get(), inputPacket.get());
        }
        av_packet_unref(inputPacket.get());
        if (sendResult < 0) {
            return exportFailure<VideoExportResult>(core::ErrorCode::VideoDecodeError,
                                                    "Could not submit source packet to decoder for video export.",
                                                    ffmpegError(sendResult));
        }

        if (auto error = receiveDecodedFrames()) {
            if (error->code() == core::ErrorCode::ProcessingCancelledError) {
                return cancelledError();
            }
            return core::Result<VideoExportResult>::failure(*error);
        }
    }

    if (stopToken.stop_requested()) {
        return cancelledError();
    }

    const int decoderFlushResult = avcodec_send_packet(decoder.get(), nullptr);
    if (decoderFlushResult < 0 && decoderFlushResult != AVERROR_EOF) {
        return exportFailure<VideoExportResult>(core::ErrorCode::VideoDecodeError,
                                                "Could not flush source decoder for video export.",
                                                ffmpegError(decoderFlushResult));
    }
    if (auto error = receiveDecodedFrames()) {
        if (error->code() == core::ErrorCode::ProcessingCancelledError) {
            return cancelledError();
        }
        return core::Result<VideoExportResult>::failure(*error);
    }

    if (auto error = encodeFrame(writer, nullptr)) {
        return core::Result<VideoExportResult>::failure(*error);
    }

    const int trailerResult = av_write_trailer(writer.output.get());
    if (trailerResult < 0) {
        return exportFailure<VideoExportResult>(core::ErrorCode::VideoEncodeError, "Could not finalize video export.",
                                                ffmpegError(trailerResult));
    }

    reportProgress(true, false);
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime);
    return core::Result<VideoExportResult>::success(VideoExportResult{
        settings.outputPath, writer.outputDimensions, writer.outputFrameRate, processedFrames, elapsed, 0U});
}

} // namespace

std::optional<ImageExportFormat> imageExportFormatFromPath(const std::filesystem::path& path) {
    const std::string extension = lowerAscii(path.extension().string());
    if (extension == ".png") {
        return ImageExportFormat::Png;
    }
    if (extension == ".jpg" || extension == ".jpeg") {
        return ImageExportFormat::Jpeg;
    }
    if (extension == ".tif" || extension == ".tiff") {
        return ImageExportFormat::Tiff;
    }
    if (extension == ".exr") {
        return ImageExportFormat::Exr;
    }
    return std::nullopt;
}

core::Result<ImageExportResult> exportImage(processing::FrameView frame, const ImageExportSettings& settings) {
    if (auto error = validateImageSettings(frame, settings)) {
        return core::Result<ImageExportResult>::failure(*error);
    }

    const processing::FrameDimensions dimensions = frame.dimensions;

    cv::Mat encodedPixels;
    if (settings.format == ImageExportFormat::Exr) {
        encodedPixels = frameToBgr32F(frame);
    } else {
        auto rgbaResult = processing::frameToRgba8(frame);
        if (!rgbaResult) {
            return exportFailure<ImageExportResult>(rgbaResult.error().code(), rgbaResult.error().message(),
                                                    rgbaResult.error().detail());
        }

        std::vector<std::uint8_t> rgbaBytes = std::move(rgbaResult).value();
        cv::Mat rgba(checkedCvDimension(dimensions.height), checkedCvDimension(dimensions.width), CV_8UC4,
                     rgbaBytes.data(), static_cast<std::size_t>(dimensions.width) * processing::rgbaChannelCount);

        if (settings.format == ImageExportFormat::Jpeg) {
            cv::cvtColor(rgba, encodedPixels, cv::COLOR_RGBA2BGR);
        } else {
            cv::cvtColor(rgba, encodedPixels, cv::COLOR_RGBA2BGRA);
        }
    }

    const processing::FrameDimensions outputDimensions = imageOutputDimensions(dimensions, settings);
    if (outputDimensions.width != dimensions.width || outputDimensions.height != dimensions.height) {
        cv::Mat resized;
        cv::resize(encodedPixels, resized,
                   cv::Size(checkedCvDimension(outputDimensions.width), checkedCvDimension(outputDimensions.height)),
                   0.0, 0.0, cv::INTER_AREA);
        encodedPixels = resized;
    }

    try {
        if (!cv::imwrite(pathToUtf8(settings.outputPath), encodedPixels,
                         imageWriteParameters(settings.format, settings.quality))) {
            return exportFailure<ImageExportResult>(core::ErrorCode::FileOpenError,
                                                    "OpenCV could not write the exported image.",
                                                    settings.outputPath.string());
        }
    } catch (const cv::Exception& exception) {
        return exportFailure<ImageExportResult>(core::ErrorCode::FileOpenError,
                                                "OpenCV failed while writing the exported image.", exception.what());
    }

    return core::Result<ImageExportResult>::success(
        ImageExportResult{settings.outputPath, outputDimensions, fileSizeOrZero(settings.outputPath)});
}

core::Result<VideoExportResult> exportVideo(const VideoExportSettings& settings, std::stop_token stopToken,
                                            VideoExportProgressCallback progressCallback) {
    auto sourceInfoResult = media::readVideoInfo(settings.sourcePath);
    if (!sourceInfoResult) {
        return exportFailure<VideoExportResult>(sourceInfoResult.error().code(), sourceInfoResult.error().message(),
                                                sourceInfoResult.error().detail());
    }

    const media::VideoStreamInfo sourceInfo = sourceInfoResult.value();
    if (auto error = validateVideoSettings(settings, sourceInfo.dimensions)) {
        return core::Result<VideoExportResult>::failure(*error);
    }

    const std::filesystem::path temporaryPath = temporaryOutputPath(settings.outputPath);
    std::error_code removeError;
    std::filesystem::remove(temporaryPath, removeError);

    auto result = writeVideoFile(settings, temporaryPath, sourceInfo, stopToken, progressCallback);
    if (!result) {
        std::filesystem::remove(temporaryPath, removeError);
        return exportFailure<VideoExportResult>(result.error().code(), result.error().message(),
                                                result.error().detail());
    }

    std::filesystem::remove(settings.outputPath, removeError);
    std::error_code renameError;
    std::filesystem::rename(temporaryPath, settings.outputPath, renameError);
    if (renameError) {
        std::filesystem::remove(temporaryPath, removeError);
        return exportFailure<VideoExportResult>(
            core::ErrorCode::FileOpenError, "Could not move completed video export into place.", renameError.message());
    }

    auto outputInfoResult = media::readVideoInfo(settings.outputPath);
    if (!outputInfoResult) {
        std::filesystem::remove(settings.outputPath, removeError);
        return exportFailure<VideoExportResult>(outputInfoResult.error().code(),
                                                "Exported video could not be reopened for validation.",
                                                outputInfoResult.error().detail());
    }

    VideoExportResult exportResult = std::move(result).value();
    exportResult.outputSizeBytes = fileSizeOrZero(settings.outputPath);
    exportResult.dimensions = outputInfoResult.value().dimensions;
    exportResult.frameRate = outputInfoResult.value().frameRate;
    exportResult.duration = outputInfoResult.value().duration;
    return core::Result<VideoExportResult>::success(std::move(exportResult));
}

VideoExportJob::VideoExportJob(VideoExportSettings settings) : settings_(std::move(settings)) {
    running_.store(true, std::memory_order_release);
    worker_ = std::jthread([this](std::stop_token stopToken) { run(stopToken); });
}

VideoExportJob::~VideoExportJob() {
    cancel();
    wait();
}

void VideoExportJob::cancel() {
    worker_.request_stop();
}

void VideoExportJob::wait() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool VideoExportJob::isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

VideoExportProgress VideoExportJob::progress() const {
    const std::lock_guard lock(mutex_);
    return progress_;
}

std::optional<VideoExportJobResult> VideoExportJob::result() const {
    const std::lock_guard lock(mutex_);
    return result_;
}

void VideoExportJob::run(std::stop_token stopToken) {
    auto result = exportVideo(settings_, stopToken, [this](const VideoExportProgress& progress) {
        const std::lock_guard lock(mutex_);
        progress_ = progress;
    });

    {
        const std::lock_guard lock(mutex_);
        if (result) {
            progress_.complete = true;
            progress_.percent = 100.0;
            result_ = VideoExportJobResult{std::move(result).value(), std::nullopt};
        } else {
            progress_.cancelled = result.error().code() == core::ErrorCode::ProcessingCancelledError;
            result_ = VideoExportJobResult{std::nullopt, std::move(result).error()};
        }
    }

    running_.store(false, std::memory_order_release);
}

} // namespace colorcore::exporting
