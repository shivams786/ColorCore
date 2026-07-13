#include "colorcore/threading/ThreadPool.hpp"

#include <algorithm>
#include <stdexcept>

namespace colorcore::threading {

ThreadPool::ThreadPool(std::size_t workerCount, std::size_t queueCapacity)
    : queueCapacity_(std::max<std::size_t>(1U, queueCapacity))
{
    if (workerCount == 0U) {
        throw std::invalid_argument("ThreadPool requires at least one worker");
    }

    workers_.reserve(workerCount);
    for (std::size_t index = 0; index < workerCount; ++index) {
        workers_.emplace_back([this](std::stop_token stopToken) {
            workerLoop(stopToken);
        });
    }
}

ThreadPool::~ThreadPool()
{
    requestStop();
}

void ThreadPool::waitUntilIdle()
{
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this]() {
        return tasks_.empty() && activeTaskCount_ == 0U;
    });
}

void ThreadPool::requestStop()
{
    {
        const std::lock_guard lock(mutex_);
        accepting_ = false;
    }

    for (auto& worker : workers_) {
        worker.request_stop();
    }

    notEmpty_.notify_all();
    notFull_.notify_all();
    idle_.notify_all();
}

std::size_t ThreadPool::workerCount() const noexcept
{
    return workers_.size();
}

std::size_t ThreadPool::queuedTaskCount() const
{
    const std::lock_guard lock(mutex_);
    return tasks_.size();
}

std::size_t ThreadPool::activeTaskCount() const
{
    const std::lock_guard lock(mutex_);
    return activeTaskCount_;
}

std::size_t ThreadPool::queueCapacity() const noexcept
{
    return queueCapacity_;
}

void ThreadPool::workerLoop(std::stop_token stopToken)
{
    while (true) {
        std::packaged_task<void()> task;
        {
            std::unique_lock lock(mutex_);
            const bool hasWork = notEmpty_.wait(lock, stopToken, [this]() {
                return !tasks_.empty() || !accepting_;
            });

            if (!hasWork && tasks_.empty()) {
                break;
            }

            if (tasks_.empty() && !accepting_) {
                break;
            }

            if (tasks_.empty()) {
                continue;
            }

            task = std::move(tasks_.front());
            tasks_.pop_front();
            ++activeTaskCount_;
        }

        notFull_.notify_one();
        task();

        {
            const std::lock_guard lock(mutex_);
            --activeTaskCount_;
            if (tasks_.empty() && activeTaskCount_ == 0U) {
                idle_.notify_all();
            }
        }
    }

    {
        const std::lock_guard lock(mutex_);
        if (tasks_.empty() && activeTaskCount_ == 0U) {
            idle_.notify_all();
        }
    }
}

} // namespace colorcore::threading
