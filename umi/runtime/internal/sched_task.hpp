#pragma once
#include <coroutine>

namespace umi::internal {

struct SchedTask {

    std::coroutine_handle<> coro{nullptr};
    SchedTask* global_queue_next{nullptr};

    inline SchedTask* FromCoHandle(std::coroutine_handle<> ch) {
        return reinterpret_cast<SchedTask*>(ch.address());
    }

    template<typename PromiseType>
    void Init(PromiseType& promise) {
        coro = std::coroutine_handle<PromiseType>::from_promise(promise);
    }
};

} // namespace umi
