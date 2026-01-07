#pragma once

#include <mutex>
#include <umi/runtime/co_handle.hpp>

namespace umi {

class [[nodiscard]] WaitGroup final {
public:

    WaitGroup();

    ~WaitGroup() = default;

    WaitGroup(const WaitGroup&) = delete;
    WaitGroup& operator=(const WaitGroup&) = delete;
    WaitGroup(WaitGroup&&) noexcept = delete;
    WaitGroup& operator=(WaitGroup&&) noexcept = delete;

    WaitGroup& Add(int delta);

    inline WaitGroup& Increment() {
        return Add(1);
    }

    void Done();

    struct WaitGroupAwaiter {
        bool await_ready() noexcept;

        bool await_suspend(umi::CoHandle waiter) const;

        void await_resume() const noexcept {}

        WaitGroup* parent;
    };

    WaitGroupAwaiter Wait() {
        return WaitGroupAwaiter{this};
    }

    std::int32_t Score() {
        std::lock_guard _(mutex_);
        return score_;
    }

private:
    std::mutex mutex_;
    umi::CoHandle parked_;
    std::int32_t score_;
};

} // namespace umi
