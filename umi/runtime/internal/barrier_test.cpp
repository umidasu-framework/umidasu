#include <cstdint>
#include <gtest/gtest.h>
#include <mutex>
#include <thread>
#include <umi/runtime/internal/barrier.hpp>

using Barrier = umi::internal::Barrier;
using namespace std::chrono_literals;

TEST(RuntimeInternals, Barrier) {
    static constexpr std::uint32_t threads_num = 10;
    Barrier* b = new Barrier(threads_num);

    std::mutex m;
    int counter =  0;

    std::vector<std::thread> threads;
    threads.reserve(threads_num);
    bool delete_called = false;
    auto routine = [b, &m, &counter, &delete_called] () {
        if (bool clean = b->Block().OrCrashProgram()) {
            delete b;
            delete_called = true;
        }

        std::lock_guard grd(m);
        counter++;
    };

    for (std::uint32_t i = 0; i < threads_num-1; i++) {
        threads.emplace_back(routine);
    }

    std::this_thread::sleep_for(1s);
    {
        std::unique_lock _(m);
        ASSERT_EQ(counter, 0) << "Threads should not work at this moment";
    }

    threads.emplace_back(routine);

    for (std::thread& th : threads) {
        th.join();
    }

    std::unique_lock _(m);
    ASSERT_EQ(counter, threads_num) << "All threads must reach this point";
    ASSERT_TRUE(delete_called) << "Barrier should not leak";
}

// TEST(RuntimeInternals, ErrorsSends) {
//     {
//         Barrier* b
//     }
// }
