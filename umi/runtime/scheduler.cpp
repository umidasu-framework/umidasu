#include <umi/runtime/co.hpp>
#include <algorithm>
#include <atomic>
#include <optional>
#include <thread>
#include <cstdint>
#include <random>

#include <umi/runtime/internal/sched_task.hpp>
#include <umi/runtime/internal/barrier.hpp>
#include <umi/safety/defer.hpp>
#include <umi/safety/expect.hpp>
#include <umi/runtime/co_handle.hpp>
#include <umi/runtime/internal/event_wait.hpp>
#include <umi/runtime/internal/ws_deque.hpp>
#include <umi/runtime/scheduler.hpp>

namespace umi {

thread_local Scheduler* gCurrentScheduler = nullptr;
thread_local std::optional<std::uint32_t> gCurrThreadIdx = -1;
thread_local CoHandle gCurrentThreadCoro;
thread_local internal::SchedTask* gCurrSchedTask = nullptr;

class Scheduler::WorkerThreadState {
public:
    using EventWait = internal::EventWait;
    using WSDeque = internal::WorkStealingQueue<CoHandle>;

public:
    WorkerThreadState()
        : is_sleeping(false)
    {}

    void WaitForWork() {
        is_sleeping.store(true, std::memory_order_seq_cst);
        has_work.Wait();
        is_sleeping.store(false, std::memory_order_seq_cst);
    }

    void NotifyAboutWork() {
        has_work.Occur();
    }

    void CancelWorkWaiting() {
        has_work.CancelWaiting();
    }

    [[nodiscard]] bool IsSleeping() const {
        return is_sleeping.load(std::memory_order_seq_cst);
    }

    void Push(CoHandle handle) {
        ws_deque.push(handle);
    }

    // TODO: use expect
    std::optional<CoHandle> TryPop() {
        if (is_sleeping.load()) {
            return std::nullopt;
        }
        return ws_deque.pop();
    }

    // TODO: use expect
    std::optional<CoHandle> TrySteal() {
        if (is_sleeping.load()) {
            return std::nullopt;
        }
        return ws_deque.steal();
    }

private:
    WSDeque ws_deque;
    EventWait has_work;
    std::atomic<bool> is_sleeping;
};

Scheduler::Scheduler(std::uint64_t hint)
    : thread_states(std::make_unique<WorkerThreadState[]>(hint ? hint : 1)),
      global_queue(1 << 16),
      shutdown_requested(false)
{
    const std::uint64_t threads_num = hint ? hint : 1;
    workers.reserve(threads_num);

    auto* barrier_ptr = new internal::Barrier(threads_num + 1);
    for (std::uint64_t i = 0; i < threads_num; i++) {
        workers.emplace_back([this, barrier_ptr, i]() {
            if (bool cleanup = barrier_ptr->Block().OrCrashProgram(); cleanup) {
                delete barrier_ptr;
            }
            RunSchedulingInThisThread(i);
        });
    }

    if (bool cleanup = barrier_ptr->Block().OrCrashProgram(); cleanup) {
        delete barrier_ptr;
    }
}

void Scheduler::Post(CoHandle handle) {
    if (shutdown_requested.load()) {
        return;
    }
    global_queue.push(handle);

    for (std::uint32_t i = 0; i < WorkersNum(); i++) {
        if (!thread_states[i].IsSleeping()) {
            continue;
        }

        thread_states[i].NotifyAboutWork();
        break;
    }
}

void Scheduler::Post(internal::SchedTask* task) {
    std::lock_guard  guard{global_queue_mutex};
    gqueue.PushBack(task);
}

Scheduler::TaskBatch Scheduler::PickTaskBatchGlobal() {
    std::unique_lock grd{global_queue_mutex};
    TaskBatch tb = gqueue.PopBatch();
    return tb;
}

void Scheduler::RunSchedulingInThisThread(std::uint64_t thread_idx) {
    WorkerThreadState& local_state = thread_states[thread_idx];
    gCurrentScheduler = this;
    gCurrThreadIdx = thread_idx;

    umi::Defer dfr([](){
        gCurrThreadIdx = 0;
        gCurrentScheduler = nullptr;
    });

    std::random_device rd;
    std::mt19937_64 bitgen(rd());
    std::uniform_int_distribution<std::uint64_t> dist(0, WorkersNum() - 1);

    auto GrabOrStealTask = [&]() -> std::optional<CoHandle> {
        if (CoHandle res; global_queue.try_pop(res)) {
            return std::make_optional(res);
        }
        if (WorkersNum() == 1) {
            return std::nullopt;
        }

        std::uint64_t victim_idx = 0;
        do {
            victim_idx = dist(bitgen);
        } while (victim_idx == thread_idx);

        WorkerThreadState& victim = thread_states[victim_idx];
        const std::optional<CoHandle> ch = victim.TrySteal();
        return ch;
    };

    while (true) {
        while (true) {
            std::optional<CoHandle> ch = local_state.TryPop();
            if (!ch) {
                ch = GrabOrStealTask();
                if (!ch) {
                    break;
                }
            }
            void* promise_address = ch->address();
            if (!ch->done()) {
                gCurrentThreadCoro = ch.value();
                ch->resume();
            }
        }

        if (shutdown_requested.load()) {
            break;
        }

        // TODO: SpinWait for a while
        local_state.WaitForWork();
    }
}

void Scheduler::Shutdown() {
    shutdown_requested.store(true, std::memory_order_relaxed);

    for (std::uint64_t i = 0; i < WorkersNum(); i++) {
        // Wait till all task completed
        WorkerThreadState& state = thread_states[i];

        if (state.IsSleeping()) {
            state.CancelWorkWaiting();
            continue;
        }
    }

    // Workers should not be running tasks when this method called
    for (std::thread& worker : workers) {
        worker.join();
    }
}

Scheduler::~Scheduler() {
    Shutdown();
}

enum class SchedulerError {
    kThisThreadIsNotScheduled,
};

inline Expect<Scheduler*, SchedulerError> GetSchedulerPtr() {
    if (gCurrentScheduler) [[likely]] {
        return Ok(gCurrentScheduler);
    }
    return Failure(SchedulerError::kThisThreadIsNotScheduled);
}

Scheduler& GetScheduler() {
    Scheduler* ptr = GetSchedulerPtr().OrCrashProgram() << "Scheduler is not running in this thread";
    return *ptr;
}

bool Scheduler::HasRemainingWork() {
    std::uint64_t n = WorkersNum();
    std::vector<bool> lhs(n, false);
    std::vector<bool> rhs(n, false);

    do {
        for (std::uint64_t i = 0; i < n; i++) {
            WorkerThreadState& state = thread_states[i];
            lhs[i] = !state.IsSleeping();
        }

        for (std::uint64_t i = 0; i < n; i++) {
            // Wait till all task completed
            WorkerThreadState& state = thread_states[i];
            rhs[i] = !state.IsSleeping();
        }

    } while (!std::ranges::equal(lhs, rhs));

    return std::ranges::any_of(lhs, [](bool is_working) { return is_working; });
}

CoHandle ThisCoroHandle() {
    return gCurrentThreadCoro;
}

namespace internal {

SchedTask* GetCurrentSchedTask() {
    return gCurrSchedTask;
}

} // namespace internal

}  // namespace umi
