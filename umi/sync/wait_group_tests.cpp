#include <gtest/gtest.h>

#include <umi/sync/wait_group.hpp>
#include <umi/sync/launch.hpp>
#include <umi/runtime/scheduler.hpp>

umi::Co<void> Incrementer(umi::WaitGroup& wg, std::atomic<int>& cnt) {
    umi::Defer _([&](){ wg.Done(); });
    cnt++;
    co_return;
}

using CoAssert = umi::Co<testing::AssertionResult>;

CoAssert TrampolineCoro() {
    umi::WaitGroup  wg;

    std::atomic<int> cnt = 0;
    umi::Go(wg, {
        Incrementer(wg, cnt),
        Incrementer(wg, cnt),
        Incrementer(wg, cnt),
        Incrementer(wg, cnt),
        Incrementer(wg, cnt),
    });

    co_await wg.Wait();
    if (cnt != 5) {
        co_return testing::AssertionFailure();
    }

    co_return testing::AssertionSuccess();
}

TEST(UmiSync, WaitGroup) {
    umi::Scheduler sched{5};
    testing::AssertionResult res = umi::threadlock::SyncLaunch(sched, TrampolineCoro());
    ASSERT_TRUE(res);
}

CoAssert ConfigurableTrampoline(std::int32_t n) {
    std::atomic<int> cnt = 0;
    umi::WaitGroup wg;

    for (int i = 0; i < n; i++) {
        umi::Go(Incrementer(wg.Increment(), cnt));
    }

    co_await wg.Wait();
    if (cnt != n) {
        co_return testing::AssertionFailure();
    }

    // Reuse of WaitGroup
    cnt = 0;
    for (int i = 0; i < n; i++) {
        umi::Go(Incrementer(wg.Increment(), cnt));
    }
    co_await wg.Wait();
    if (cnt != n) {
        co_return testing::AssertionFailure();
    }
    co_return testing::AssertionSuccess();
}

TEST(UmiSync, WaitGroupMultipleThreads) {
    umi::Scheduler sched{};
    for (std::int32_t i = 0; i < 1000; i++) {
        testing::AssertionResult res = umi::threadlock::SyncLaunch(sched, ConfigurableTrampoline(i));
        ASSERT_TRUE(res) << "Iteration: " << i;
    }
}

