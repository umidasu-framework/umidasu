#include <gtest/gtest.h>
#include <umi/runtime/internal/sched_task.hpp>
#include <vector>
#include <memory>
#include <utility>

namespace umi::internal {

enum class HookType {
    Global,
    Channel
};

class TaskQueueTest : public ::testing::TestWithParam<HookType> {
protected:

    std::vector<std::unique_ptr<SchedTask>> CreateTasks(std::size_t count) {
        std::vector<std::unique_ptr<SchedTask>> tasks;
        tasks.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            tasks.push_back(std::make_unique<SchedTask>());
        }
        return tasks;
    }

    template <typename TestLogic>
    void RunWithQueue(TestLogic&& logic) {
        switch (GetParam()) {
            case HookType::Global: {
                TaskQueue<&SchedTask::global_queue_hook> queue;
                logic(queue, &SchedTask::global_queue_hook);
                break;
            }
            case HookType::Channel: {
                TaskQueue<&SchedTask::channel_hook> queue;
                logic(queue, &SchedTask::channel_hook);
                break;
            }
        }
    }

    template <TaskQueueHook SchedTask::*HookMember>
    void VerifyIntegrity(SchedTask* head, SchedTask* tail, std::size_t expected_size) {
        if (expected_size == 0) {
            EXPECT_EQ(head, nullptr);
            EXPECT_EQ(tail, nullptr);
            return;
        }

        ASSERT_NE(head, nullptr);
        ASSERT_NE(tail, nullptr);
        EXPECT_EQ((head->*HookMember).prev, nullptr);
        EXPECT_EQ((tail->*HookMember).next, nullptr);

        std::size_t actual_size = 0;
        SchedTask* current = head;
        SchedTask* previous = nullptr;

        while (current != nullptr) {
            actual_size++;
            EXPECT_EQ((current->*HookMember).prev, previous);
            previous = current;
            current = (current->*HookMember).next;
        }

        EXPECT_EQ(actual_size, expected_size);
        EXPECT_EQ(previous, tail);
    }
};

// --- САМИ ТЕСТЫ ---

TEST_P(TaskQueueTest, EmptyQueue) {
    RunWithQueue([](auto& queue, auto hook_ptr) {
        EXPECT_TRUE(queue.Empty());
        EXPECT_EQ(queue.Size(), 0);
        EXPECT_EQ(queue.Head(), nullptr);
        EXPECT_EQ(queue.Tail(), nullptr);

        auto batch = queue.PopBatch();
        EXPECT_TRUE(batch.Empty());
        EXPECT_EQ(batch.size, 0);
    });
}

TEST_P(TaskQueueTest, PushBackBelowThreshold) {
    auto tasks = CreateTasks(5);

    RunWithQueue([&](auto& queue, auto hook_ptr) {
        for (const auto& task : tasks) {
            queue.PushBack(task.get());
        }

        EXPECT_FALSE(queue.Empty());
        EXPECT_EQ(queue.Size(), 5);

        EXPECT_EQ(queue.Head(), tasks.front().get());
        EXPECT_EQ(queue.Tail(), tasks.back().get());
    });
}

TEST_P(TaskQueueTest, PopBatchBelowThreshold) {
    auto tasks = CreateTasks(10);

    RunWithQueue([&](auto& queue, auto hook_ptr) {
        for (const auto& task : tasks) {
            queue.PushBack(task.get());
        }

        auto batch = queue.PopBatch();

        EXPECT_TRUE(queue.Empty());
        EXPECT_EQ(queue.Size(), 0);

        EXPECT_EQ(batch.size, 10);
        EXPECT_EQ(batch.front, tasks.front().get());
        EXPECT_EQ(batch.tail, tasks.back().get());
    });
}

TEST_P(TaskQueueTest, PopBatchAboveThresholdSplitting) {
    constexpr std::size_t kTotalTasks = 300;
    auto tasks = CreateTasks(kTotalTasks);

    RunWithQueue([&](auto& queue, auto) {
        for (const auto& task : tasks) {
            queue.PushBack(task.get());
        }

        auto batch1 = queue.PopBatch();
        EXPECT_EQ(batch1.size, 150);
        EXPECT_EQ(queue.Size(), 150);

        EXPECT_EQ(batch1.front, tasks[0].get());
        EXPECT_EQ(batch1.tail, tasks[149].get());
        EXPECT_EQ(queue.Head(), tasks[150].get());
        EXPECT_EQ(queue.Tail(), tasks[299].get());

        auto batch2 = queue.PopBatch();
        EXPECT_EQ(batch2.size, 150);
        EXPECT_TRUE(queue.Empty());

        EXPECT_EQ(batch2.front, tasks[150].get());
        EXPECT_EQ(batch2.tail, tasks[299].get());
    });
}

INSTANTIATE_TEST_SUITE_P(
    TaskQueueVariations,
    TaskQueueTest,
    ::testing::Values(
        HookType::Global,
        HookType::Channel
    ),
    [](const ::testing::TestParamInfo<TaskQueueTest::ParamType>& info) {
        switch (info.param) {
            case HookType::Global: return "GlobalQueueHook";
            case HookType::Channel: return "ChannelQueueHook";
            default: return "Unknown";
        }
    }
);

} // namespace umi::internal
