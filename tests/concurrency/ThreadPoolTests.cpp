#include "colorcore/threading/ThreadPool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>

TEST(ThreadPoolTests, ExecutesSubmittedTask)
{
    colorcore::threading::ThreadPool pool(2U, 4U);

    auto future = pool.submit([]() {
        return 42;
    });

    EXPECT_EQ(future.get(), 42);
    pool.waitUntilIdle();
    EXPECT_EQ(pool.queuedTaskCount(), 0U);
    EXPECT_EQ(pool.activeTaskCount(), 0U);
}

TEST(ThreadPoolTests, PropagatesTaskExceptionThroughFuture)
{
    colorcore::threading::ThreadPool pool(1U, 2U);

    auto future = pool.submit([]() -> int {
        throw std::runtime_error("expected failure");
    });

    EXPECT_THROW(static_cast<void>(future.get()), std::runtime_error);
}

TEST(ThreadPoolTests, RejectsSubmissionAfterStop)
{
    colorcore::threading::ThreadPool pool(1U, 2U);
    pool.requestStop();

    EXPECT_THROW(
        {
            auto future = pool.submit([]() {
                return 1;
            });
            static_cast<void>(future);
        },
        std::runtime_error);
}

TEST(ThreadPoolTests, WaitUntilIdleObservesCompletedWork)
{
    colorcore::threading::ThreadPool pool(2U, 8U);
    std::atomic<int> completed = 0;

    for (int index = 0; index < 12; ++index) {
        static_cast<void>(pool.submit([&completed]() {
            completed.fetch_add(1, std::memory_order_relaxed);
        }));
    }

    pool.waitUntilIdle();

    EXPECT_EQ(completed.load(std::memory_order_relaxed), 12);
    EXPECT_EQ(pool.queuedTaskCount(), 0U);
    EXPECT_EQ(pool.activeTaskCount(), 0U);
}
