#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <thread>

#include "core/commons/uint128.h"

#if defined(__cpp_lib_atomic_wait) && (__cplusplus >= 202002L || (defined(_MSVC_LANG) && _MSVC_LANG >= 202002L))
#define U128_TEST_ATOMIC_WAIT 1
#else
#define U128_TEST_ATOMIC_WAIT 0
#endif

namespace
{
    void ArriveAndWait(std::atomic<std::size_t>& remaining)
    {
        --remaining;
        while (remaining.load() != 0)
            std::this_thread::yield();
    }

    void Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    template<class Counter>
    void CheckTransition(bool force_promotion)
    {
        constexpr int workers = 8;
        constexpr int batch = 1024;
        const uint128 first = force_promotion ? uint128{1} : uint128{UINT64_MAX - 4096};
        Counter counter{first};
        std::array<uint128, workers * batch> ids;
        std::array<std::thread, workers> threads;
        std::atomic<std::size_t> remaining{workers};
        for (int worker = 0; worker < workers; ++worker)
        {
            threads[worker] = std::thread([&, worker] {
                ArriveAndWait(remaining);
                for (int i = 0; i < batch; ++i)
                {
                    if (force_promotion && worker == 0 && i == batch / 2)
                    {
                        uint128 expected{0};
                        Check(!counter.compare_exchange_strong(expected, 0) && expected != 0,
                              "Failed CAS did not report the current ID");
                    }
                    ids[worker * batch + i] = counter.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }
        for (auto& thread : threads)
            thread.join();

        std::sort(ids.begin(), ids.end());
        for (std::size_t i = 0; i < ids.size(); ++i)
            Check(ids[i] == first + i, "Duplicate or missing ID during promotion");
        Check(counter.load() == first + ids.size(), "Wrong final counter value");
    }

#if U128_TEST_ATOMIC_WAIT
    template<class Counter, std::size_t Waiters>
    void CheckNotification(bool allow_blocking)
    {
        const uint128 first{UINT64_MAX - 1};
        Counter counter{first};
        std::atomic<std::size_t> remaining{Waiters + 1};
        std::array<std::thread, Waiters> threads;
        for (auto& thread : threads)
        {
            thread = std::thread([&] {
                ArriveAndWait(remaining);
                counter.wait(first, std::memory_order_acquire);
                Check(counter.load() == first + 1, "Wait returned before the update");
            });
        }
        ArriveAndWait(remaining);
        if (allow_blocking)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        Check(counter.fetch_add(1, std::memory_order_release) == first, "Wrong boundary ID");
        if constexpr (Waiters == 1)
            counter.notify_one();
        else
            counter.notify_all();
        for (auto& thread : threads)
            thread.join();
    }

#endif

    template<class Counter>
    void CheckOperations()
    {
        Counter counter{1};
        const uint128 high{1, 0};
        Check(counter.exchange(high) == 1, "Exchange lost the narrow value");
        auto expected = high;
        Check(counter.compare_exchange_strong(expected, U128_MAX, std::memory_order_acq_rel,
                                              std::memory_order_acquire), "Wide CAS failed");
        Check(counter.fetch_add(1) == U128_MAX && counter.load() == 0, "Incorrect wraparound");

#if U128_TEST_ATOMIC_WAIT
        std::thread waiter([&] { counter.wait(0); });
#endif
        counter.store(high);
#if U128_TEST_ATOMIC_WAIT
        counter.notify_all();
        waiter.join();
#endif
        Check(counter.load() == high, "Store lost the high word");
    }
}

int main()
{
    std::cout << "Atomic wait/notify tests: " << (U128_TEST_ATOMIC_WAIT ? "enabled" : "skipped") << '\n';
    for (int trial = 0; trial < 10; ++trial)
    {
#if U128_TEST_ATOMIC_WAIT
        const bool allow_blocking = trial % 2 == 0;
        CheckNotification<atomic_uint128_t, 1>(allow_blocking);
        CheckNotification<atomic_uint128_t, 4>(allow_blocking);
        CheckNotification<std::atomic<uint128>, 1>(allow_blocking);
        CheckNotification<std::atomic<uint128>, 4>(allow_blocking);
#endif
        for (bool force : {false, true})
        {
            CheckTransition<atomic_uint128_t>(force);
            CheckTransition<std::atomic<uint128>>(force);
        }
    }
    CheckOperations<atomic_uint128_t>();
    CheckOperations<std::atomic<uint128>>();
    std::ostringstream output;
    output << uint128{1, 0};
    Check(output.str() == "18446744073709551616", "Stream truncated the high word");
}
