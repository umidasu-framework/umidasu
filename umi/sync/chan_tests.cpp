#if  0
#include <gtest/gtest.h>
#include <core/ax/sync/chan.hpp>
#include <core/ax/co.hpp>
#include "core/ax/launch.hpp"
#include "core/ax/sync/wait_group.hpp"

auto Read() -> ax::CoExpect<void, ax::ChanError> {
    if (true) {
        co_return ax::Ok();
    }
    co_return ax::Failure(ax::ChanError::kChannelFull);
}

ax::Co<void> AsyncCommunicationTest() {
    ax::WaitGroup wg;
    wg.Add(2);

    if (auto res = co_await Read(); res.Failed()) {
        ax::ChanError err = res.Failure();
        co_return;
    }

    co_return;
}

TEST(Chan, Construction) {
    ax::Scheduler sched{1};
    ax::threadlock::SyncLaunch(sched, AsyncCommunicationTest());
}

#endif
