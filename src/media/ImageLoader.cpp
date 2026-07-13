#include "colorcore/media/ImageLoader.hpp"

#include "colorcore/core/Error.hpp"

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <limits>
#include <new>
#include <string>
#include <utility>

namespace colorcore::media {
namespace {

[[nodiscard]] std::string lowercaseExtension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return extension;
}

[[nodiscard]] std::uint32_t bitDepthForOpenCvDepth(int depth) noexcept {
    switch (depth) {
    case CV_8U:
        return 8U;
    case CV_16U:
        return 16U;
    case CV_32F:
        return 32U;
    default:
        return 0U;
    }
}

[[nodiscard]] core::Result<LoadedImage> makeError(core::ErrorCode code, std::string message, std::string detail) {
    return core::Result<LoadedImage>::failure(core::Error(code, std::move(message), std::move(detail)));
}

[[nodiscard]] core::Result<LoadedImage> convertToLoadedImage(const std::filesystem::path& path,
                                                             const cv::Mat& decoded) {
    if (decoded.empty()) {
        return makeError(core::ErrorCode::ImageDecodeError, "The image file could not be decoded or is empty.",
                         path.string());
    }

    if (decoded.cols <= 0 || decoded.rows <= 0) {
        return makeError(core::ErrorCode::InvalidImageError, "The decoded image has invalid dimensions.",
                         path.string());
    }

    const std::uint32_t originalBitDepth = bitDepthForOpenCvDepth(decoded.depth());
    if (decoded.depth() != CV_8U) {
        return makeError(core::ErrorCode::UnsupportedFormatError,
                         "Only 8-bit PNG, JPEG, BMP, and TIFF images are supported.",
                         "Detected bit depth: " + std::to_string(originalBitDepth));
    }

    const int channelCount = decoded.channels();
    if (channelCount != 1 && channelCount != 3 && channelCount != 4) {
        return makeError(core::ErrorCode::UnsupportedFormatError,
                         "Only grayscale, RGB, and RGBA-like images are supported.",
                         "Detected channel count: " + std::to_string(channelCount));
    }

    cv::Mat rgba;
    try {
        if (channelCount == 1) {
            cv::cvtColor(decoded, rgba, cv::COLOR_GRAY2RGBA);
        } else if (channelCount == 3) {
            cv::cvtColor(decoded, rgba, cv::COLOR_BGR2RGBA);
        } else {
            cv::cvtColor(decoded, rgba, cv::COLOR_BGRA2RGBA);
        }
    } catch (const cv::Exception& exception) {
        return makeError(core::ErrorCode::ImageDecodeError, "OpenCV failed while converting the image to RGBA.",
                         exception.what());
    }

    const auto width = static_cast<std::uint32_t>(rgba.cols);
    const auto height = static_cast<std::uint32_t>(rgba.rows);
    constexpr std::size_t bytesPerPixel = 4U;
    const std::size_t rowBytes = static_cast<std::size_t>(width) * bytesPerPixel;
    const std::size_t heightAsSize = static_cast<std::size_t>(height);

    if (rowBytes != 0U && heightAsSize > (std::numeric_limits<std::size_t>::max() / rowBytes)) {
        return makeError(core::ErrorCode::OutOfMemoryError, "The image is too large to load safely.", path.string());
    }

    std::vector<std::uint8_t> pixels;
    try {
        pixels.resize(rowBytes * heightAsSize);
    } catch (const std::bad_alloc&) {
        return makeError(core::ErrorCode::OutOfMemoryError, "Not enough memory to store the decoded image.",
                         path.string());
    }

    for (std::uint32_t row = 0; row < height; ++row) {
        const auto* sourceRow = rgba.ptr<std::uint8_t>(static_cast<int>(row));
        auto* destinationRow = pixels.data() + (static_cast<std::size_t>(row) * rowBytes);
        std::copy_n(sourceRow, rowBytes, destinationRow);
    }

    LoadedImage image(path, ImageDimensions{width, height}, originalBitDepth, static_cast<std::uint32_t>(channelCount),
                      std::move(pixels));
    return core::Result<LoadedImage>::success(std::move(image));
}

} // namespace

LoadedImage::LoadedImage(std::filesystem::path sourcePath, ImageDimensions dimensions, std::uint32_t bitDepth,
                         std::uint32_t originalChannelCount, std::vector<std::uint8_t> rgbaPixels)
    : sourcePath_(std::move(sourcePath)), dimensions_(dimensions), bitDepth_(bitDepth),
      originalChannelCount_(originalChannelCount), rgbaPixels_(std::move(rgbaPixels)) {}

const std::filesystem::path& LoadedImage::sourcePath() const noexcept {
    return sourcePath_;
}

ImageDimensions LoadedImage::dimensions() const noexcept {
    return dimensions_;
}

std::uint32_t LoadedImage::bitDepth() const noexcept {
    return bitDepth_;
}

std::uint32_t LoadedImage::originalChannelCount() const noexcept {
    return originalChannelCount_;
}

const std::vector<std::uint8_t>& LoadedImage::rgbaPixels() const noexcept {
    return rgbaPixels_;
}

std::size_t LoadedImage::bytesPerLine() const noexcept {
    constexpr std::size_t bytesPerPixel = 4U;
    return static_cast<std::size_t>(dimensions_.width) * bytesPerPixel;
}

std::size_t LoadedImage::sizeBytes() const noexcept {
    return rgbaPixels_.size();
}

bool ImageLoader::hasSupportedExtension(const std::filesystem::path& path) {
    const std::string extension = lowercaseExtension(path);
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" ||
           extension == ".tif" || extension == ".tiff";
}

core::Result<LoadedImage> ImageLoader::load(const std::filesystem::path& path) const {
    if (path.empty()) {
        return makeError(core::ErrorCode::FileOpenError, "No image path was provided.", {});
    }

    if (!hasSupportedExtension(path)) {
        return makeError(core::ErrorCode::UnsupportedFormatError, "Only PNG, JPEG, BMP, and TIFF images are supported.",
                         path.string());
    }

    std::error_code filesystemError;
    const bool exists = std::filesystem::exists(path, filesystemError);
    if (filesystemError || !exists) {
        return makeError(core::ErrorCode::FileOpenError, "The image file could not be found.", path.string());
    }

    const bool regularFile = std::filesystem::is_regular_file(path, filesystemError);
    if (filesystemError || !regularFile) {
        return makeError(core::ErrorCode::FileOpenError, "The selected path is not a regular image file.",
                         path.string());
    }

    try {
        const cv::Mat decoded = cv::imread(path.string(), cv::IMREAD_UNCHANGED);
        return convertToLoadedImage(path, decoded);
    } catch (const cv::Exception& exception) {
        return makeError(core::ErrorCode::ImageDecodeError, "OpenCV failed while decoding the image.",
                         exception.what());
    }
}

} // namespace colorcore::media
