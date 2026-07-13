#include "colorcore/core/Error.hpp"
#include "colorcore/memory/FramePool.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>

namespace {

constexpr colorcore::processing::FrameDimensions smallFrameDimensions { 4U, 4U };
constexpr std::size_t smallFrameBytes =
    static_cast<std::size_t>(smallFrameDimensions.width)
    * static_cast<std::size_t>(smallFrameDimensions.height)
    * colorcore::processing::rgbaChannelCount
    * sizeof(float);

} // namespace

TEST(FramePoolTests, AllocatesFrameWithinBudget)
{
    colorcore::memory::FramePool pool(smallFrameBytes * 2U);

    const auto frame = pool.acquire(smallFrameDimensions);

    ASSERT_TRUE(frame) << frame.error().message();
    EXPECT_EQ(frame.value()->dimensions().width, smallFrameDimensions.width);
    EXPECT_EQ(frame.value()->dimensions().height, smallFrameDimensions.height);
    EXPECT_EQ(pool.allocatedBytes(), smallFrameBytes);
    EXPECT_EQ(pool.availableFrameCount(), 0U);
}

TEST(FramePoolTests, ReusesReleasedFrame)
{
    colorcore::memory::FramePool pool(smallFrameBytes * 2U);
    auto first = pool.acquire(smallFrameDimensions);
    ASSERT_TRUE(first) << first.error().message();
    auto* firstPointer = first.value().get();

    first.value().reset();
    EXPECT_EQ(pool.availableFrameCount(), 1U);

    const auto second = pool.acquire(smallFrameDimensions);
    ASSERT_TRUE(second) << second.error().message();
    EXPECT_EQ(second.value().get(), firstPointer);
    EXPECT_EQ(pool.allocatedBytes(), smallFrameBytes);
    EXPECT_EQ(pool.availableFrameCount(), 0U);
}

TEST(FramePoolTests, RejectsFrameOverBudget)
{
    colorcore::memory::FramePool pool(smallFrameBytes - 1U);

    const auto frame = pool.acquire(smallFrameDimensions);

    ASSERT_FALSE(frame);
    EXPECT_EQ(frame.error().code(), colorcore::core::ErrorCode::OutOfMemoryError);
}

TEST(FramePoolTests, TrimReleasesAvailableFrames)
{
    colorcore::memory::FramePool pool(smallFrameBytes * 2U);
    auto frame = pool.acquire(smallFrameDimensions);
    ASSERT_TRUE(frame) << frame.error().message();
    frame.value().reset();
    ASSERT_EQ(pool.availableFrameCount(), 1U);

    pool.trim();

    EXPECT_EQ(pool.availableFrameCount(), 0U);
    EXPECT_EQ(pool.allocatedBytes(), 0U);
}

TEST(FramePoolTests, ReturnedFrameRemainsSafeAfterPoolObjectDestruction)
{
    std::shared_ptr<colorcore::processing::Frame> frame;
    {
        colorcore::memory::FramePool pool(smallFrameBytes * 2U);
        auto result = pool.acquire(smallFrameDimensions);
        ASSERT_TRUE(result) << result.error().message();
        frame = result.value();
    }

    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->dimensions().width, smallFrameDimensions.width);
    frame.reset();
}
