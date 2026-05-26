#include <gtest/gtest.h>

#include <umi/runtime/internal/cheap_rand.hpp>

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

TEST(WaitGroupTest, WaitWithoutAdd) {
    umi::Scheduler sched(1);

    auto orchestrator = []() -> umi::Co<void> {
        umi::WaitGroup wg;
        // Ничего не добавили, сразу ждем.
        // await_ready должно вернуть true, suspend не произойдет.
        co_await wg.Wait();
        SUCCEED();
    };

    umi::threadlock::SyncLaunch(sched, orchestrator());
}

TEST(WaitGroupTest, SequentialAddDoneWait) {
    umi::Scheduler sched(1);

    auto orchestrator = []() -> umi::Co<void> {
        umi::WaitGroup wg;
        wg.Add(1);
        EXPECT_EQ(wg.Score(), 1);
        wg.Done();
        EXPECT_EQ(wg.Score(), 0);

        // К моменту вызова Wait счетчик уже 0
        co_await wg.Wait();
        SUCCEED();
    };

    umi::threadlock::SyncLaunch(sched, orchestrator());
}

TEST(WaitGroupTest, AsyncWakeup) {
    umi::Scheduler sched(4); // Используем несколько потоков

    auto orchestrator = []() -> umi::Co<void> {
        umi::WaitGroup wg;
        std::atomic<int> counter{0};
        const int num_tasks = 100;

        wg.Add(num_tasks);

        auto worker = [&]() -> umi::Co<void> {
            counter.fetch_add(1, std::memory_order_relaxed);
            wg.Done();
            co_return;
        };

        // Закидываем задачи в планировщик
        for (int i = 0; i < num_tasks; ++i) {
            umi::Go(worker());
        }

        // Засыпаем
        co_await wg.Wait();

        // Проверяем, что к моменту пробуждения ВСЕ воркеры отработали
        EXPECT_EQ(counter.load(), num_tasks);
        EXPECT_EQ(wg.Score(), 0);
    };

    umi::threadlock::SyncLaunch(sched, orchestrator());
}

TEST(WaitGroupTest, StressContentionWaitAndDone) {
    // 8 потоков для максимальной давки за мьютекс
    umi::Scheduler sched(8);

    auto orchestrator = []() -> umi::Co<void> {
        const int iterations = 1000;

        for (int i = 0; i < iterations; ++i) {
            umi::WaitGroup wg;
            wg.Add(1);

            std::atomic<bool> worker_started{false};

            auto fast_worker = [&]() -> umi::Co<void> {
                worker_started.store(true, std::memory_order_relaxed);
                wg.Done();
                co_return;
            };

            // Запускаем воркера, который мгновенно сделает Done()
            umi::Go(fast_worker());

            // Немного ждем (Spin wait), чтобы воркер успел запуститься
            // и с высокой вероятностью сделал Done() ровно в момент нашего co_await
            while (!worker_started.load(std::memory_order_relaxed)) {
                // Ждем...
            }

            // Либо мы заблокируемся и нас разбудят,
            // либо вернется !need_real_suspend
            co_await wg.Wait();

            EXPECT_EQ(wg.Score(), 0);
        }
        co_return;
    };

    umi::threadlock::SyncLaunch(sched, orchestrator());
}

TEST(WaitGroupTest, Sanity) {
    umi::Scheduler sched;

    auto entry = [&] () -> umi::Co<void> {
        umi::WaitGroup wg;


        auto worker_code = [&] () -> umi::Co<void> {
            wg.Done();
            co_return;
        };


        for (int i = 0; i < 1000; i++) {
            wg.Add(1);
            umi::Go(sched, worker_code());
        }

        co_await wg.Wait();

        co_return;
    };

    umi::threadlock::SyncLaunch(sched, entry());
}
