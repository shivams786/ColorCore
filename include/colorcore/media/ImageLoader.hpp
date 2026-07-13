#pragma once

#include "colorcore/core/Result.hpp"
#include "colorcore/media/LoadedImage.hpp"

#include <filesystem>

namespace colorcore::media {

class ImageLoader final {
public:
    [[nodiscard]] core::Result<LoadedImage> load(const std::filesystem::path& path) const;

private:
    [[nodiscard]] static bool hasSupportedExtension(const std::filesystem::path& path);
};

} // namespace colorcore::media
