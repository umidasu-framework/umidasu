#pragma once

#include <cstdint>
#include <limits>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace umi::internal {

class FastRand {
public:
    using result_type = std::uint32_t;
    static constexpr result_type min() { return std::numeric_limits<result_type>::min(); }
    static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }

    result_type operator()() noexcept {
        return generate();
    }

    static result_type generate() noexcept {
        if (state_ == 0) [[unlikely]] {
            init_seed();
        }

        if constexpr (sizeof(void*) == 8) {
            // wyrand implementation
            state_ += 0xa0761d6478bd642fULL;
            std::uint64_t hi, lo;

#if defined(__SIZEOF_INT128__)
            unsigned __int128 m = static_cast<unsigned __int128>(state_) * (state_ ^ 0xe7037ed1a0b428dbULL);
            hi = static_cast<std::uint64_t>(m >> 64);
            lo = static_cast<std::uint64_t>(m);
#elif defined(_MSC_VER) && defined(_M_X64)
            lo = _umul128(state_, state_ ^ 0xe7037ed1a0b428dbULL, &hi);
#else
            // Fallback для 64-бит без поддержки 128-бит умножения
            std::uint64_t x = state_;
            std::uint64_t y = x ^ 0xe7037ed1a0b428dbULL;
            return static_cast<std::uint32_t>((x * y) >> 32);
#endif
            return static_cast<std::uint32_t>(hi ^ lo);
        } else {
            // xorshift64+ implementation
            std::uint32_t s0 = static_cast<std::uint32_t>(state_ >> 32);
            std::uint32_t s1 = static_cast<std::uint32_t>(state_);

            s1 ^= s1 << 17;
            s1 = s1 ^ s0 ^ (s1 >> 7) ^ (s0 >> 16);

            state_ = (static_cast<std::uint64_t>(s0) << 32) | s1;
            return s0 + s1;
        }
    }

private:
    static thread_local std::uint64_t state_;

    static void init_seed() noexcept {
        std::uintptr_t stack_addr = reinterpret_cast<std::uintptr_t>(&state_);
        std::uint64_t tsc = 0;
#if defined(_MSC_VER)
        tsc = __rdtsc();
#elif defined(__GNUC__) || defined(__clang__)
        tsc = __builtin_readcyclecounter();
#endif
        state_ = static_cast<std::uint64_t>(stack_addr) ^ tsc ^ 0x9E3779B97F4A7C15ULL;
        if (state_ == 0) state_ = 1; // Состояние не должно быть нулем
    }
};

inline thread_local std::uint64_t FastRand::state_ = 0;

} // namespace umi::internal
