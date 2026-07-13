#include "colorcore/threading/Tile.hpp"

#include "colorcore/core/Error.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace colorcore::threading {
namespace {

[[nodiscard]] core::Result<std::vector<Tile>> tileError(std::string message, std::string detail)
{
    return core::Result<std::vector<Tile>>::failure(
        core::Error(core::ErrorCode::InvalidParameterError, std::move(message), std::move(detail)));
}

} // namespace

core::Result<std::vector<Tile>> generateTiles(GridDimensions dimensions, TileSize tileSize)
{
    if (dimensions.width == 0U || dimensions.height == 0U) {
        return tileError("Tile generation requires non-empty dimensions.", {});
    }

    if (tileSize.width == 0U || tileSize.height == 0U) {
        return tileError("Tile size must be non-zero.", {});
    }

    std::vector<Tile> tiles;
    for (std::uint32_t y = 0; y < dimensions.height; y += tileSize.height) {
        for (std::uint32_t x = 0; x < dimensions.width; x += tileSize.width) {
            const std::uint32_t tileWidth = std::min(tileSize.width, dimensions.width - x);
            const std::uint32_t tileHeight = std::min(tileSize.height, dimensions.height - y);
            tiles.push_back(Tile { x, y, tileWidth, tileHeight });
        }
    }

    return core::Result<std::vector<Tile>>::success(std::move(tiles));
}

} // namespace colorcore::threading
