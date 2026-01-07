#include <umi/runtime/internal/barrier.hpp>

namespace umi::internal {

Expect<bool, BarrierFailure> Barrier::Block() {
    std::unique_lock ul(mutex);

    num_to_block--;
    if (num_to_block < 0) [[unlikely]] {
        return Failure(BarrierFailure::kTooManyBlock);
    } else if (num_to_block == 0) [[unlikely]] {
        cond.notify_all();
    }

    cond.wait(ul, [this](){
        return num_to_block == 0;
    });

    num_to_exit--;

    if (num_to_exit < 0) [[unlikely]] {
         return Failure(BarrierFailure::kBarrierUnderflow);
    }

    return Ok(num_to_exit == 0);
}

} // namespace umi::internal
