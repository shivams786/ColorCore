#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace colorcore::media {

struct ImageDimensions final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

class LoadedImage final {
public:
    LoadedImage(
        std::filesystem::path sourcePath,
        ImageDimensions dimensions,
        std::uint32_t bitDepth,
        std::uint32_t originalChannelCount,
        std::vector<std::uint8_t> rgbaPixels);

    [[nodiscard]] const std::filesystem::path& sourcePath() const noexcept;
    [[nodiscard]] ImageDimensions dimensions() const noexcept;
    [[nodiscard]] std::uint32_t bitDepth() const noexcept;
    [[nodiscard]] std::uint32_t originalChannelCount() const noexcept;
    [[nodiscard]] const std::vector<std::uint8_t>& rgbaPixels() const noexcept;
    [[nodiscard]] std::size_t bytesPerLine() const noexcept;
    [[nodiscard]] std::size_t sizeBytes() const noexcept;

private:
    std::filesystem::path sourcePath_;
    ImageDimensions dimensions_;
    std::uint32_t bitDepth_;
    std::uint32_t originalChannelCount_;
    std::vector<std::uint8_t> rgbaPixels_;
};

} // namespace colorcore::media
