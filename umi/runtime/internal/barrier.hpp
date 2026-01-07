#pragma once

#include <umi/safety/expect.hpp>
#include <condition_variable>

namespace umi::internal {

enum class BarrierFailure {
    kTooManyBlock,
    kBarrierUnderflow,
};

class Barrier {
public:

    explicit Barrier(std::uint64_t n)
        : num_to_block(n)
        , num_to_exit(n)
    {}

    Barrier(const Barrier&) = delete;
    Barrier& operator=(const Barrier&) = delete;

    [[nodiscard]] Expect<bool, BarrierFailure> Block();

private:
    std::condition_variable cond;
    std::mutex mutex;
    std::int32_t num_to_block;
    std::int32_t num_to_exit;
};

} // namespace umi::internal
