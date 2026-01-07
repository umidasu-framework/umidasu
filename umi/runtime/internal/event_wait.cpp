#include <mutex>

#include <umi/runtime/internal/event_wait.hpp>

namespace umi::internal {

EventWait::EventWait() : occured(false), canceled(false) {
}

bool EventWait::Wait() {
    std::unique_lock guard(mutex);
    while (!occured && !canceled) {
        cond.wait(guard);
    }
    const bool res = !canceled;
    occured = false;
    canceled = false;
    return res;
}

void EventWait::Occur() {
    std::unique_lock guard(mutex);
    if (canceled || occured) {
        cond.notify_one();
        return;
    }
    occured = true;
    cond.notify_one();
}

void EventWait::CancelWaiting() {
    std::unique_lock guard(mutex);
    if (canceled || occured) {
        cond.notify_one();
        return;
    }
    canceled = true;
    cond.notify_one();
}

}  // namespace umi::internal
