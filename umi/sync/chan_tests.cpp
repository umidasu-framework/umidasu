#include <gtest/gtest.h>
#include <thread>

#include <umi/sync/wait_group.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/sync/launch.hpp>
#include <umi/sync/chan.hpp>
#include <umi/sync/select.hpp>

class GlobalEnv : public ::testing::Environment {
public:
    void SetUp() override {}

public: umi::Scheduler sched;
};

GlobalEnv* global_env = nullptr;

using CoAssert = umi::Co<testing::AssertionResult>;

umi::Co<void> Producer(umi::WaitGroup& wg, umi::WChan<int> out_chan) {
    umi::Defer _([&]{
        out_chan.Close();
        wg.Done();
    });

    std::cout << "Producer started" << std::endl;
    for (int i = 0; i <= 100; i++) {
        std::cout << "Before sending " << i << std::endl;
        std::ignore = co_await out_chan.Write(umi::ownership::Pass(i));
        std::cout << "Sended " << i << std::endl;
    }
    std::this_thread::sleep_for(std::chrono::microseconds(300));
    out_chan.Close();
    co_return;
}


CoAssert BasicChanUsageTest() {
    static constexpr std::size_t kChanSize = 1;
    umi::RWChan<int> channel(umi::Buffered, kChanSize);

    umi::WaitGroup wg;
    wg.Add(1);

    umi::Go(Producer(wg, channel));
    std::cout << "Producer launched " << std::endl;
    int sum = 0;
    bool chan_closed = false;
    while (!chan_closed) {
        std::cout << "Step into while" << std::endl;

        co_await umi::Select(
            umi::CaseRead(channel, [&](umi::SelectionResult& res) -> umi::CaseBody {
                if (!res.ChanClosed()) {
                    sum += res.As<int>();
                    std::cout << "Recived" << sum << std::endl;
                } else {
                    chan_closed = true;
                }
                co_return;
            })
        );

    }

    co_await wg.Wait();

    std::cout  << "Accumulated sum = " << sum << std::endl;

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



