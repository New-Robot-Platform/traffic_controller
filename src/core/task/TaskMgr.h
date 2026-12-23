#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/task/TaskQueue.h"


class TaskMgr
{
public:
    static TaskMgr& Instance(std::size_t queue_count = 0)
    {
        static TaskMgr instance(queue_count);
        return instance;
    }

    TaskMgr(const TaskMgr&) = delete;
    TaskMgr& operator=(const TaskMgr&) = delete;

    TaskQueue& AcquireQueue()
    {
        std::lock_guard lock(mutex_);

        if (stopping_)
        {
            throw std::runtime_error("all task runner are stopped");
        }

        auto& queue = queues_[next_queue_];

        next_queue_ = (next_queue_ + 1) % queues_.size();

        return *queue;
    }

    void Shutdown()
    {
        {
            std::lock_guard lock(mutex_);

            if (stopping_)
            {
                return;
            }

            stopping_ = true;
        }

        for (auto& queue : queues_)
        {
            queue->Stop();
        }
    }

private:
    explicit TaskMgr(std::size_t queue_count)
    {
        if (queue_count == 0)
        {
            queue_count = std::thread::hardware_concurrency();
        }

        queue_count = std::max<std::size_t>(1, queue_count);

        queues_.reserve(queue_count);

        for (std::size_t i = 0; i < queue_count; ++i)
        {
            queues_.push_back(std::make_unique<TaskQueue>());
            queues_.back()->Start();
        }
    }

    ~TaskMgr()
    {
        Shutdown();
    }

    std::mutex mutex_;
    std::vector<std::unique_ptr<TaskQueue>> queues_;

    std::size_t next_queue_ = 0;
    bool stopping_ = false;
};