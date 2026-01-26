#include <gtest/gtest.h>
#include <umi/sync/wait_group.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/sync/launch.hpp>
#include <umi/sync/chan.hpp>

class GlobalEnv : public ::testing::Environment {
public:
    void SetUp() override {}

public:
    umi::Scheduler sched;
};

GlobalEnv* global_env = nullptr;

using CoAssert = umi::Co<testing::AssertionResult>;


umi::Co<void> Producer(umi::WaitGroup& wg, umi::RWChan<int> out_chan) {
    umi::Defer _([&wg]{wg.Done();});

    if (auto status = co_await out_chan.Write(213); status.Failed()) {
    } else {
    }

    co_return;
}

umi::Co<void> Consumer(umi::WaitGroup& wg, umi::RWChan<int> in_chan) {
    umi::Defer _([&wg]{wg.Done();});

    if (auto status  = co_await in_chan.Read(); status.Failed()) {
    } else {
        int res = umi::ownership::Invade(status).Value();
    }

    co_return;
}

CoAssert BasicChanUsageTest() {
    umi::RWChan<int> chan(umi::Buffered, 11);
    umi::WaitGroup wg;
    co_await umi::SyncLaunch(wg, {Producer(wg, chan), Consumer(wg, chan)});
    co_return testing::AssertionSuccess();
}

TEST(ChanTests, BasicUsage) {
    ASSERT_FALSE(global_env == nullptr) << "Global environment is not configured";
    ASSERT_TRUE(umi::threadlock::SyncLaunch(global_env->sched, BasicChanUsageTest()));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    global_env = new GlobalEnv;
    ::testing::AddGlobalTestEnvironment(global_env);
    return RUN_ALL_TESTS();
}



