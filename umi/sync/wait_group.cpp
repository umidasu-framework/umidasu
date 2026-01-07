#include <utility>
#include <umi/sync/wait_group.hpp>
#include <umi/runtime/scheduler.hpp>

namespace umi {

WaitGroup::WaitGroup()
    : score_(0)
    , parked_(nullptr)
{}

WaitGroup& WaitGroup::Add(int delta) {
    std::lock_guard _(mutex_);
    score_ += delta;
    return *this;
}

void WaitGroup::Done() {
    std::lock_guard _(mutex_);

    if (--score_ == 0 && parked_) {
        umi::Scheduler& curr = umi::GetScheduler();
        curr.Post(std::exchange(parked_, {}));
    }
}

bool WaitGroup::WaitGroupAwaiter::await_ready() noexcept {
    return parent->Score() == 0;
}

bool WaitGroup::WaitGroupAwaiter::await_suspend(umi::CoHandle waiter) const {
    std::lock_guard _(parent->mutex_);
    parent->parked_ = waiter;

    bool need_real_suspend = true;
    if (parent->score_ <= 0) {
        parent->parked_ = {};
        return !need_real_suspend;
    }

    return need_real_suspend;
}

}  // namespace umi
