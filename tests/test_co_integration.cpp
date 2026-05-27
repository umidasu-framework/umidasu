#include <gtest/gtest.h>
#include <umi/runtime/internal/sched_task.hpp>
#include <umi/runtime/co.hpp>
#include <vector>
#include <string>

template <typename T>
struct TaskQueueTraits;

template <umi::internal::TaskQueueHook umi::internal::SchedTask::*HookPtr>
struct TaskQueueTraits<umi::internal::TaskQueue<HookPtr>> {
    static constexpr auto hook = HookPtr;
};

template <typename T>
class CoIntegrationTest : public ::testing::Test {};

using TestedQueueTypes = ::testing::Types<
    umi::internal::TaskQueue<&umi::internal::SchedTask::global_queue_hook>
>;

TYPED_TEST_SUITE(CoIntegrationTest, TestedQueueTypes);


TYPED_TEST(CoIntegrationTest, ExecuteRealCoroutineTypesSequentially) {
    using CurrentQueue = TypeParam;
    constexpr auto current_hook = TaskQueueTraits<CurrentQueue>::hook;

    std::vector<std::string> execution_order;

    auto make_void = [&]() -> umi::Co<void> {
        execution_order.push_back("void_run");
        co_return;
    };

    auto make_int = [&]() -> umi::Co<int> {
        execution_order.push_back("int_run");
        co_return 42;
    };

    auto make_float = [&]() -> umi::Co<float> {
        execution_order.push_back("float_run");
        co_return 3.14f;
    };

    auto make_string = [&]() -> umi::Co<std::string> {
        execution_order.push_back("string_run");
        co_return "cedra_and_umi";
    };

    auto co_void   = make_void();
    auto co_int    = make_int();
    auto co_float  = make_float();
    auto co_string = make_string();

    CurrentQueue queue;

    queue.PushBack(co_void.InternalSchedTask());
    queue.PushBack(co_int.InternalSchedTask());
    queue.PushBack(co_float.InternalSchedTask());
    queue.PushBack(co_string.InternalSchedTask());

    EXPECT_EQ(queue.Size(), 4);
    EXPECT_TRUE(execution_order.empty());

    while (!queue.Empty()) {
        auto batch = queue.PopBatch();

        umi::internal::SchedTask* curr = batch.front;
        while (curr != nullptr) {
            umi::internal::SchedTask* next_task = (curr->*current_hook).next;

            if (curr->coro && !curr->coro.done()) {
                curr->coro.resume();
            }

            curr = next_task;
        }
    }

    ASSERT_EQ(execution_order.size(), 4);
    EXPECT_EQ(execution_order[0], "void_run");
    EXPECT_EQ(execution_order[1], "int_run");
    EXPECT_EQ(execution_order[2], "float_run");
    EXPECT_EQ(execution_order[3], "string_run");

    auto* promise_int = static_cast<umi::Co<int>::promise_type*>(co_int.InternalSchedTask());
    auto* promise_float = static_cast<umi::Co<float>::promise_type*>(co_float.InternalSchedTask());
    auto* promise_string = static_cast<umi::Co<std::string>::promise_type*>(co_string.InternalSchedTask());

    EXPECT_EQ(promise_int->Value(), 42);
    EXPECT_FLOAT_EQ(promise_float->Value(), 3.14f);
    EXPECT_EQ(promise_string->Value(), "cedra_and_umi");
}
