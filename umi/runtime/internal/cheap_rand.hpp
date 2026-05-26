#pragma once

#include <cstdint>
#include <limits>

namespace umi::internal {

class CheapRand {
public:
    using ResultType = std::uint32_t;
    static constexpr ResultType min() { return std::numeric_limits<ResultType>::min(); }
    static constexpr ResultType max() { return std::numeric_limits<ResultType>::max(); }

    ResultType operator()() const noexcept {
        return Generate();
    }

    static ResultType Generate() noexcept;

private:
    static thread_local std::uint64_t state_;

    static void InitSeed() noexcept;
};

inline thread_local std::uint64_t CheapRand::state_ = 0;

} // namespace umi::internal
