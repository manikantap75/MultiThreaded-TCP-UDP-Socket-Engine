#pragma once

/**
 * @file ThreadPool.hpp
 * @brief Fixed-size worker thread pool with mutex + condition_variable task queue.
 */

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <vector>

namespace net {

class ThreadPool {
public:
    explicit ThreadPool(std::size_t numThreads);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    /**
     * @brief Enqueues a callable task and returns a std::future for its result.
     */
    template <typename Func, typename... Args>
    auto enqueue(Func&& f, Args&&... args)
        -> std::future<typename std::invoke_result<Func, Args...>::type> {
        using ReturnType = typename std::invoke_result<Func, Args...>::type;

        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<Func>(f), std::forward<Args>(args)...)
        );

        std::future<ReturnType> res = task->get_future();
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            if (stop_) {
                throw std::runtime_error("Cannot enqueue task on stopped ThreadPool");
            }
            tasks_.emplace([task]() { (*task)(); });
        }
        condition_.notify_one();
        return res;
    }

    std::size_t workerCount() const { return workers_.size(); }
    std::size_t pendingTasks() const;
    std::uint64_t completedTasks() const { return completedCount_.load(); }

    void shutdown();

private:
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;

    mutable std::mutex queueMutex_;
    std::condition_variable condition_;
    bool stop_{false};
    std::atomic<std::uint64_t> completedCount_{0};
};

} // namespace net
