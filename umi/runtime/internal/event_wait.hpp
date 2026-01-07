#pragma once

#include <condition_variable>
#include <mutex>

namespace umi::internal {

class EventWait final {
public:
    EventWait();

    void Occur();

    void CancelWaiting();

    bool Wait();

private:
    std::mutex mutex;
    std::condition_variable cond;
    bool occured;
    bool canceled;
};

}  // namespace umi::internal
