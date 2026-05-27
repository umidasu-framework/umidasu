#pragma once

#include <coroutine>
#include <cstddef>
#include <utility>

namespace umi::internal {

struct SchedTask;

struct TaskQueueHook {
    SchedTask* prev{nullptr};
    SchedTask* next{nullptr};
};

struct SchedTask {
    std::coroutine_handle<> coro{nullptr};

    TaskQueueHook global_queue_hook;
    TaskQueueHook channel_hook;

    template<typename PromiseType>
    void Init(PromiseType& promise) {
        coro = std::coroutine_handle<PromiseType>::from_promise(promise);
    }
};

template <TaskQueueHook SchedTask::*HookMember>
class TaskQueue final {
public:
    struct [[nodiscard]] TaskBatch {
        SchedTask* front{nullptr};
        SchedTask* tail{nullptr};
        std::size_t size{0};

        [[nodiscard]] bool Empty() const noexcept {
            return size == 0;
        }
    };

public:
    TaskQueue() = default;

    TaskQueue(const TaskQueue&) = delete;
    TaskQueue& operator=(const TaskQueue&) = delete;

    TaskQueue(TaskQueue&& other) noexcept
        : head_(std::exchange(other.head_, nullptr))
        , tail_(std::exchange(other.tail_, nullptr))
        , size_(std::exchange(other.size_, 0))
    {}

    TaskQueue& operator=(TaskQueue&& other) noexcept {
        if (this != &other) {
            head_ = std::exchange(other.head_, nullptr);
            tail_ = std::exchange(other.tail_, nullptr);
            size_ = std::exchange(other.size_, 0);
        }
        return *this;
    }

    ~TaskQueue() = default;

    void PushBack(SchedTask* task) noexcept {
        TaskQueueHook& task_hook = task->*HookMember;

        task_hook.next = nullptr;
        task_hook.prev = tail_;

        if (tail_) {
            (tail_->*HookMember).next = task;
        } else {
            head_ = task;
        }

        tail_ = task;
        size_++;
    }

    [[nodiscard]] TaskBatch PopBatch() noexcept {
        TaskBatch result;

        if (size_ == 0) {
            return result;
        }

        static constexpr std::size_t kThreshold = 256;

        if (size_ < kThreshold) {
            result.front = std::exchange(head_, nullptr);
            result.tail  = std::exchange(tail_, nullptr);
            result.size  = std::exchange(size_, 0);
            return result;
        }

        std::size_t half_size = size_ / 2;
        result.front = head_;

        SchedTask* curr = head_;
        for (std::size_t i = 0; i < half_size - 1; ++i) {
            curr = (curr->*HookMember).next;
        }

        result.tail = curr;
        result.size = half_size;

        head_ = (curr->*HookMember).next;
        if (head_) {
            (head_->*HookMember).prev = nullptr;
        }

        (result.tail->*HookMember).next = nullptr;

        size_ -= half_size;
        return result;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return size_; }
    [[nodiscard]] bool Empty() const noexcept { return size_ == 0; }

    [[nodiscard]] SchedTask* Head() const noexcept { return head_; }
    [[nodiscard]] SchedTask* Tail() const noexcept { return tail_; }

private:
    SchedTask* head_{nullptr};
    SchedTask* tail_{nullptr};
    std::size_t size_{0};
};

} // namespace umi::internal
