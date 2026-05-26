#pragma once

#include <umi/runtime/internal/event_wait.hpp>
#include <umi/safety/defer.hpp>
#include <initializer_list>
#include <umi/concepts/non_void.hpp>
#include <umi/runtime/co.hpp>
#include <umi/sync/wait_group.hpp>

namespace umi {

template<typename T>
inline void Go(Scheduler& sched, const Co<T>& co) {
    sched.Post(co.GetHandle());
}

template<typename T>
inline void Go(const Co<T>& co) {
    umi::Scheduler& sched = umi::GetScheduler();
    sched.Post(co.InternalSchedTask());
}

inline void Go(std::initializer_list<Co<void>> coros) {
    umi::Scheduler& sched = umi::GetScheduler();
    for (const auto& co : coros) {
        sched.Post(co.GetHandle());
    }
}

inline void Go(WaitGroup& wg, std::initializer_list<Co<void>> coros) {
    wg.Add(coros.size());
    Go(coros);
}

inline WaitGroup::WaitGroupAwaiter
SyncLaunch(WaitGroup& wg, std::initializer_list<Co<void>> coros) {
    wg.Add(coros.size());
    Go(coros);
    return wg.Wait();
}

namespace threadlock {

template<typename T>
inline T SyncLaunch(Scheduler& sched, Co<T>&& co) {
    umi::internal::EventWait completed;

    alignas(T) std::byte storage[sizeof(T)];

    Go(sched, [&, co = std::move(co)] () mutable -> Co<void> {
        umi::Defer _([&completed](){completed.Occur();});
        // On g++13 causes an error if we are trying to
        // new(&storage) T(co_await std::move(co))
        auto res = co_await std::move(co);
        new(&storage) T(std::move(res));
        co_return;
    }());

    completed.Wait();

    return  *reinterpret_cast<T*>(storage);
}

template<>
inline void SyncLaunch<void>(Scheduler& sched, Co<void>&& co) {
    umi::internal::EventWait completed;

    Go(sched, [&, co = std::move(co)] () mutable -> Co<void> {
        umi::Defer _([&completed](){completed.Occur();});
        co_await std::move(co);
        co_return;
    }());

    completed.Wait();
}

} // namespace umi::threadlock

} // namespace umi
