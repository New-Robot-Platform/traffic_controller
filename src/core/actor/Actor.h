#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/commons/uint128.h"
#include "core/task/TaskMgr.h"

class Actor
{
public:
    using ActorId = uint128;  // Reserved for UUID format
    using ByteBuffer = std::vector<std::byte>;

    virtual ~Actor() = default;

    Actor(const Actor&) = delete;
    Actor(Actor&&) = delete;
    Actor& operator=(const Actor&) = delete;
    Actor& operator=(Actor&&) = delete;

    ActorId GetId() const noexcept { return id_; }

    void Send(ByteBuffer message)
    {
        queue_.Post(
            [this, message = std::move(message)]() mutable
            {
                this->Receive(std::move(message));
            }
        );
    }

protected:
    Actor()
        : id_(next_id_.fetch_add(1, std::memory_order_relaxed))
        , queue_(TaskMgr::Instance().AcquireQueue())
    {
    }

    virtual void Receive(ByteBuffer message) = 0;

private:
    inline static std::atomic<ActorId> next_id_{1};

    const ActorId id_;
    TaskQueue& queue_;
};
