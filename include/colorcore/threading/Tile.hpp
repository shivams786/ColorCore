#pragma once

#include "colorcore/core/Result.hpp"

#include <cstdint>
#include <vector>

namespace colorcore::threading {

struct GridDimensions final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct TileSize final {
    std::uint32_t width = 128;
    std::uint32_t height = 64;
};

struct Tile final {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

[[nodiscard]] core::Result<std::vector<Tile>> generateTiles(GridDimensions dimensions, TileSize tileSize);

} // namespace colorcore::threading
