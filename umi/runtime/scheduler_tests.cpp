#include <gmock/gmock-matchers.h>
#include <gtest/gtest.h>
#include <umi/runtime/co.hpp>
#include <umi/runtime/scheduler.hpp>


TEST(Scheduler, simple) {
    umi::Scheduler sched(5);
    ASSERT_EQ(sched.WorkersNum(), 5);
}


#if 0

umi::Co<void> TaskB(std::vector<int>& input) {
    input.push_back(2);
    co_await umi::Yield();
    input.push_back(4);
    co_await umi::Yield();
    co_return;
}

umi::Co<void> StartTask(std::vector<int>& input) {

    auto& sched = umi::GetScheduler();
    umi::Go(sched, TaskB(input));

    input.push_back(1);
    co_await umi::Yield();
    input.push_back(3);
    co_await umi::Yield();
    input.push_back(5);
    co_await umi::Yield();
    co_return;
}

TEST(Scheduler, basic_posting) {
    umi::Scheduler sched(1);
    std::vector<int> input;
    umi::threadlock::SyncLaunch(sched, StartTask(input));
    EXPECT_THAT(input, testing::ElementsAreArray({1, 2, 3, 4, 5}));
}

#endif
