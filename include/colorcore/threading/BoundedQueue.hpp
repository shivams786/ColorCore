#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <utility>

namespace colorcore::threading {

template <typename T>
class BoundedQueue final {
public:
    explicit BoundedQueue(std::size_t capacity)
        : capacity_(capacity)
    {
        if (capacity_ == 0U) {
            throw std::invalid_argument("BoundedQueue capacity must be non-zero");
        }
    }

    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    bool push(T item, std::stop_token stopToken = {})
    {
        std::unique_lock lock(mutex_);
        const bool canPush = notFull_.wait(lock, stopToken, [this]() {
            return closed_ || queue_.size() < capacity_;
        });

        if (!canPush || closed_) {
            return false;
        }

        queue_.push_back(std::move(item));
        notEmpty_.notify_one();
        return true;
    }

    bool tryPush(T item)
    {
        const std::lock_guard lock(mutex_);
        if (closed_ || queue_.size() >= capacity_) {
            return false;
        }

        queue_.push_back(std::move(item));
        notEmpty_.notify_one();
        return true;
    }

    std::optional<T> pop(std::stop_token stopToken = {})
    {
        std::unique_lock lock(mutex_);
        const bool canPop = notEmpty_.wait(lock, stopToken, [this]() {
            return closed_ || !queue_.empty();
        });

        if (!canPop || queue_.empty()) {
            return std::nullopt;
        }

        T item = std::move(queue_.front());
        queue_.pop_front();
        notFull_.notify_one();
        return item;
    }

    std::optional<T> tryPop()
    {
        const std::lock_guard lock(mutex_);
        if (queue_.empty()) {
            return std::nullopt;
        }

        T item = std::move(queue_.front());
        queue_.pop_front();
        notFull_.notify_one();
        return item;
    }

    void clear()
    {
        const std::lock_guard lock(mutex_);
        queue_.clear();
        notFull_.notify_all();
    }

    void close()
    {
        {
            const std::lock_guard lock(mutex_);
            closed_ = true;
        }
        notEmpty_.notify_all();
        notFull_.notify_all();
    }

    [[nodiscard]] bool isClosed() const
    {
        const std::lock_guard lock(mutex_);
        return closed_;
    }

    [[nodiscard]] std::size_t size() const
    {
        const std::lock_guard lock(mutex_);
        return queue_.size();
    }

    [[nodiscard]] std::size_t capacity() const noexcept
    {
        return capacity_;
    }

private:
    const std::size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable_any notEmpty_;
    std::condition_variable_any notFull_;
    std::deque<T> queue_;
    bool closed_ = false;
};

} // namespace colorcore::threading
