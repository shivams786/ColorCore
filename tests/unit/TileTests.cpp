#include "colorcore/core/Error.hpp"
#include "colorcore/threading/Tile.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

TEST(TileTests, GeneratesEdgeTiles)
{
    const auto result = colorcore::threading::generateTiles(
        colorcore::threading::GridDimensions { 10U, 7U },
        colorcore::threading::TileSize { 4U, 3U });

    ASSERT_TRUE(result) << result.error().message();
    ASSERT_EQ(result.value().size(), 9U);
    EXPECT_EQ(result.value().back().x, 8U);
    EXPECT_EQ(result.value().back().y, 6U);
    EXPECT_EQ(result.value().back().width, 2U);
    EXPECT_EQ(result.value().back().height, 1U);
}

TEST(TileTests, RejectsZeroTileSize)
{
    const auto result = colorcore::threading::generateTiles(
        colorcore::threading::GridDimensions { 10U, 7U },
        colorcore::threading::TileSize { 0U, 3U });

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), colorcore::core::ErrorCode::InvalidParameterError);
}

TEST(TileTests, CoversEveryPixelExactlyOnce)
{
    constexpr std::uint32_t width = 13U;
    constexpr std::uint32_t height = 11U;
    const auto result = colorcore::threading::generateTiles(
        colorcore::threading::GridDimensions { width, height },
        colorcore::threading::TileSize { 5U, 4U });

    ASSERT_TRUE(result) << result.error().message();
    std::vector<int> coverage(static_cast<std::size_t>(width) * height, 0);
    for (const auto tile : result.value()) {
        for (std::uint32_t y = tile.y; y < tile.y + tile.height; ++y) {
            for (std::uint32_t x = tile.x; x < tile.x + tile.width; ++x) {
                ++coverage[static_cast<std::size_t>(y) * width + x];
            }
        }
    }

    for (const int count : coverage) {
        EXPECT_EQ(count, 1);
    }
}
