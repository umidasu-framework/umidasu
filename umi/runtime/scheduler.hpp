#pragma once

#include <vector>
#include <thread>
#include <umi/runtime/co_handle.hpp>
#include <umi/runtime/internal/mpmc_queue.hpp>

namespace umi {

namespace internal {

struct SchedTask;

} // namespace internal

class Scheduler final {
public:
    using MPMCQueue = umi::internal::MPMCQueue<CoHandle>;
public:
    explicit Scheduler(std::uint64_t hint = std::thread::hardware_concurrency());

    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    Scheduler(Scheduler&&) noexcept = delete;
    Scheduler& operator=(Scheduler&&) noexcept = delete;

    void Post(CoHandle handle);

    void Post(internal::SchedTask* sched_task);

    ~Scheduler();

    inline std::uint64_t WorkersNum() const noexcept {
        return workers.size();
    }

    bool HasRemainingWork();

private:
    class WorkerThreadState;

private:

    void RunSchedulingInThisThread(std::uint64_t thread_idx);

    void Shutdown();

private:
    std::vector<std::thread> workers;
    std::unique_ptr<WorkerThreadState[]> thread_states;
    MPMCQueue global_queue;
    std::atomic<bool> shutdown_requested;
};

Scheduler& GetScheduler();
CoHandle ThisCoroHandle();

}  // namespace umi
