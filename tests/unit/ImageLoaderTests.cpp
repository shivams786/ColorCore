#include "colorcore/core/Error.hpp"
#include "colorcore/media/ImageLoader.hpp"

#include <gtest/gtest.h>

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace {

class TemporaryDirectory final {
public:
    TemporaryDirectory() {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / ("colorcore_tests_" + std::to_string(timestamp));
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
};

[[nodiscard]] cv::Mat makeTestImage(int width, int height) {
    cv::Mat image(height, width, CV_8UC3);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.at<cv::Vec3b>(y, x) = cv::Vec3b(static_cast<std::uint8_t>(x + 3), static_cast<std::uint8_t>(y + 7),
                                                  static_cast<std::uint8_t>(x + y + 11));
        }
    }
    return image;
}

void writeTextFile(const std::filesystem::path& path, std::string_view contents) {
    std::ofstream stream(path);
    stream << contents;
}

} // namespace

TEST(ImageLoaderTests, LoadsPngImageAndExtractsDimensions) {
    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "sample.png";
    ASSERT_TRUE(cv::imwrite(imagePath.string(), makeTestImage(5, 3)));

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().dimensions().width, 5U);
    EXPECT_EQ(result.value().dimensions().height, 3U);
    EXPECT_EQ(result.value().bitDepth(), 8U);
    EXPECT_EQ(result.value().originalChannelCount(), 3U);
    EXPECT_EQ(result.value().bytesPerLine(), 20U);
    EXPECT_EQ(result.value().rgbaPixels().size(), 60U);
}

TEST(ImageLoaderTests, LoadsJpegImage) {
    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "sample.jpg";
    ASSERT_TRUE(cv::imwrite(imagePath.string(), makeTestImage(4, 2)));

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().dimensions().width, 4U);
    EXPECT_EQ(result.value().dimensions().height, 2U);
    EXPECT_EQ(result.value().originalChannelCount(), 3U);
}

TEST(ImageLoaderTests, LoadsBmpImage) {
    if (!cv::haveImageWriter(".bmp")) {
        GTEST_SKIP() << "OpenCV BMP writer is unavailable in this environment";
    }

    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "sample.bmp";
    ASSERT_TRUE(cv::imwrite(imagePath.string(), makeTestImage(6, 4)));

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().dimensions().width, 6U);
    EXPECT_EQ(result.value().dimensions().height, 4U);
    EXPECT_EQ(result.value().originalChannelCount(), 3U);
}

TEST(ImageLoaderTests, LoadsTiffImage) {
    if (!cv::haveImageWriter(".tiff")) {
        GTEST_SKIP() << "OpenCV TIFF writer is unavailable in this environment";
    }

    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "sample.tiff";
    ASSERT_TRUE(cv::imwrite(imagePath.string(), makeTestImage(7, 5)));

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_TRUE(result) << result.error().message();
    EXPECT_EQ(result.value().dimensions().width, 7U);
    EXPECT_EQ(result.value().dimensions().height, 5U);
    EXPECT_EQ(result.value().originalChannelCount(), 3U);
}

TEST(ImageLoaderTests, ReportsMissingFile) {
    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "missing.png";

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::FileOpenError);
}

TEST(ImageLoaderTests, ReportsUnsupportedExtension) {
    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "notes.txt";
    writeTextFile(imagePath, "not an image");

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::UnsupportedFormatError);
}

TEST(ImageLoaderTests, RejectsEmptyImageFile) {
    const TemporaryDirectory directory;
    const std::filesystem::path imagePath = directory.path() / "empty.png";
    writeTextFile(imagePath, "");

    const colorcore::media::ImageLoader loader;
    const auto result = loader.load(imagePath);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::ImageDecodeError);
}
