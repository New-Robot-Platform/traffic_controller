#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <functional>

class TaskQueue
{
public:
    TaskQueue() = default;

    TaskQueue(const TaskQueue&) = delete;
    TaskQueue& operator=(const TaskQueue&) = delete;

    ~TaskQueue()
    {
        Stop();
    }

    template <typename F, typename... Args>
    void Post(F&& function, Args&&... args)
    {
        {
            std::lock_guard lock(mutex_);
            if (stopping_)
            {
                throw std::runtime_error("Lane is stopping");
            }

            tasks_.emplace_back(
                std::bind(std::forward<F>(function), std::forward<Args>(args)...)
            );
        }
        cv_.notify_one();
    }

    void Start()
    {
        worker_ = std::thread([this]
        {
            WorkerLoop();
        });
    }

    void Stop()
    {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }

        cv_.notify_one();

        if (worker_.joinable())
        {
            worker_.join();
        }
    }

private:
    using Task = std::function<void()>;

    void WorkerLoop()
    {
        while (true)
        {
            Task task;

            {
                std::unique_lock lock(mutex_);

                cv_.wait(lock, [this]
                {
                    return stopping_ || !tasks_.empty();
                });

                if (stopping_ && tasks_.empty())
                {
                    return;
                }

                task = std::move(tasks_.front());
                tasks_.pop_front();
            }

            task();
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Task> tasks_;

    bool stopping_ = false;
    std::thread worker_;
};