#include "colorcore/threading/BoundedQueue.hpp"

#include <gtest/gtest.h>

#include <future>
#include <memory>
#include <optional>
#include <stop_token>

TEST(BoundedQueueTests, PushPopPreservesOrder)
{
    colorcore::threading::BoundedQueue<int> queue(2U);

    EXPECT_TRUE(queue.push(1));
    EXPECT_TRUE(queue.push(2));

    ASSERT_EQ(queue.size(), 2U);
    EXPECT_EQ(queue.pop().value(), 1);
    EXPECT_EQ(queue.pop().value(), 2);
}

TEST(BoundedQueueTests, SupportsMoveOnlyValues)
{
    colorcore::threading::BoundedQueue<std::unique_ptr<int>> queue(1U);

    EXPECT_TRUE(queue.push(std::make_unique<int>(7)));
    auto value = queue.pop();

    ASSERT_TRUE(value.has_value());
    ASSERT_NE(value->get(), nullptr);
    EXPECT_EQ(**value, 7);
}

TEST(BoundedQueueTests, CloseWakesBlockedConsumer)
{
    colorcore::threading::BoundedQueue<int> queue(1U);

    auto future = std::async(std::launch::async, [&queue]() {
        return queue.pop();
    });

    queue.close();
    EXPECT_EQ(future.get(), std::nullopt);
}

TEST(BoundedQueueTests, StopTokenCancelsBlockedProducer)
{
    colorcore::threading::BoundedQueue<int> queue(1U);
    ASSERT_TRUE(queue.push(1));

    std::stop_source stopSource;
    auto future = std::async(std::launch::async, [&queue, token = stopSource.get_token()]() {
        return queue.push(2, token);
    });

    stopSource.request_stop();
    EXPECT_FALSE(future.get());
}

TEST(BoundedQueueTests, TryPushFailsWhenFull)
{
    colorcore::threading::BoundedQueue<int> queue(1U);

    EXPECT_TRUE(queue.tryPush(1));
    EXPECT_FALSE(queue.tryPush(2));
    EXPECT_EQ(queue.pop().value(), 1);
}
