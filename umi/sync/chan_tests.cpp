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

umi::Co<void> Producer(umi::WaitGroup& wg, int iterations, umi::WChan<int> out_chan) {
    umi::Defer _([&]{
        out_chan.Close();
        wg.Done();
    });

    for (int i = 0; i <= iterations; i++) {
        std::ignore = co_await out_chan.Write(umi::ownership::Pass(i));
    }

    std::this_thread::sleep_for(std::chrono::microseconds(300));
    co_return;
}

umi::Co<void> Consumer(umi::WaitGroup& wg, umi::RChan<int> in_chan, int& accumulated) {
    umi::Defer _([&wg]{wg.Done();});

    int sum = 0;

    while (auto data = co_await in_chan.Read()) {
        if (data.Failed() && data.GetFailure() == umi::ChanError::kChannelClosed) {
            break;
        }

        sum += data.Value();
    }

    accumulated = sum;

    co_return;
}


CoAssert BasicChanUsageTest() {
    static constexpr std::size_t kMaxIterations = 100;

    int dummy_sum = 0;
    for (int i = 0; i <= kMaxIterations; i++) {
        dummy_sum += i;
    }

    umi::RWChan<int> chan(umi::Buffered, 11);
    umi::WaitGroup wg;

    int accumulated = 0;
    co_await umi::SyncLaunch(wg, {
        Producer(wg, kMaxIterations, chan),
        Consumer(wg, chan, accumulated),
    });

    if (accumulated != dummy_sum) {
        auto report = testing::AssertionFailure() << "Sum without threading: " << dummy_sum << "\n"
                                                  << "Accumulated in consumer: " << accumulated << "\n"
                                                  << "Must be equal!";
        co_return umi::ownership::Pass(report);
    }

    int value = 123;
    co_await umi::Select(

      umi::CaseWrite(chan, 21, [&value](umi::SelectionResult& res) -> umi::CaseBody {
        if (res.ChanClosed()) {
            value = 1213;
        }
        co_return;
      }).OrRecoverValueTo(&value),

      umi::CaseRead(chan, [&value](umi::SelectionResult& res) -> umi::CaseBody {
        if (!res.ChanClosed()) {
            value = umi::ownership::Pass(res).As<int>();
        }
        co_return;
      })

    );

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



