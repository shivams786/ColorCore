#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <future>
#include <mutex>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace colorcore::threading {

class ThreadPool final {
public:
    explicit ThreadPool(std::size_t workerCount, std::size_t queueCapacity = 64U);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    template <typename Function>
    auto submit(Function&& function) -> std::future<std::invoke_result_t<Function&>>
    {
        using Result = std::invoke_result_t<Function&>;

        std::packaged_task<Result()> typedTask(std::forward<Function>(function));
        auto future = typedTask.get_future();
        std::packaged_task<void()> task([typedTask = std::move(typedTask)]() mutable {
            typedTask();
        });

        {
            std::unique_lock lock(mutex_);
            notFull_.wait(lock, [this]() {
                return !accepting_ || tasks_.size() < queueCapacity_;
            });

            if (!accepting_) {
                throw std::runtime_error("ThreadPool is not accepting new work");
            }

            tasks_.push_back(std::move(task));
        }

        notEmpty_.notify_one();
        return future;
    }

    void waitUntilIdle();
    void requestStop();

    [[nodiscard]] std::size_t workerCount() const noexcept;
    [[nodiscard]] std::size_t queuedTaskCount() const;
    [[nodiscard]] std::size_t activeTaskCount() const;
    [[nodiscard]] std::size_t queueCapacity() const noexcept;

private:
    void workerLoop(std::stop_token stopToken);

    const std::size_t queueCapacity_;
    mutable std::mutex mutex_;
    std::condition_variable_any notEmpty_;
    std::condition_variable_any notFull_;
    std::condition_variable_any idle_;
    std::deque<std::packaged_task<void()>> tasks_;
    std::vector<std::jthread> workers_;
    std::size_t activeTaskCount_ = 0;
    bool accepting_ = true;
};

} // namespace colorcore::threading
