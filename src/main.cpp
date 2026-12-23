#include <chrono>
#include <cstddef>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/actor/Actor.h"
#include "core/task/TaskMgr.h"

namespace
{
    Actor::ByteBuffer MakeBytes(const std::string& s)
    {
        auto* p = reinterpret_cast<const std::byte*>(s.data());
        return Actor::ByteBuffer(p, p + s.size());
    }
};

class TestActor : public Actor
{
protected:
    void Receive(ByteBuffer message) override
    {
        std::string text(reinterpret_cast<const char*>(message.data()), message.size());
        std::cout << "[Actor " << GetId() << "] " << text << '\n';
    }
};

int main()
{
    auto& queue = TaskMgr::Instance(2);

    TestActor actor;
    actor.Post(MakeBytes("hello"));
    actor.Post(MakeBytes("world"));

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    queue.Shutdown();
    return 0;
}
