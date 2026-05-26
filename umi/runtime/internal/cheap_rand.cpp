#include <umi/runtime/internal/cheap_rand.hpp>
#include <chrono>

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <x86intrin.h>
#endif

namespace umi::internal {

CheapRand::ResultType CheapRand::Generate() noexcept {
    if (state_ == 0) [[unlikely]] {
        InitSeed();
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
        // Fallback for 64-bit systems without 128-bit multiplication support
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

void CheapRand::InitSeed() noexcept {
    std::uintptr_t stack_addr = reinterpret_cast<std::uintptr_t>(&state_);
    std::uint64_t tsc = 0;

#if defined(_MSC_VER)
    // MSVC supports __rdtsc() for x86/x64 as well as ARM64
    tsc = __rdtsc();
#elif defined(__i386__) || defined(__x86_64__) || defined(__amd64__)
    // This works for both GCC and Clang on x86 platforms
    tsc = __rdtsc();
#elif defined(__aarch64__)
    // For ARM64 (Linux / Apple Silicon)
    asm volatile("mrs %0, cntvct_el0" : "=r" (tsc));
#else
    // Safe cross-platform fallback with nanosecond precision
    tsc = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif

    // Mix using SplitMix64 to prevent correlation between threads
    std::uint64_t seed = static_cast<std::uint64_t>(stack_addr) ^ tsc ^ 0x9E3779B97F4A7C15ULL;
    seed = (seed ^ (seed >> 30)) * 0xBF58476D1CE4E5B9ULL;
    seed = (seed ^ (seed >> 27)) * 0x94D049BB133111EBULL;

    state_ = seed ^ (seed >> 31);

    // Generator state must not be zero
    if (state_ == 0) state_ = 1;
}

} // namespace umi::internal
