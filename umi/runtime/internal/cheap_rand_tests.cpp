#include <umi/runtime/internal/cheap_rand.hpp>
#include <gtest/gtest.h>
#include <vector>
#include <unordered_set>

using namespace umi::internal;

TEST(FastRand, Distribution) {
    static constexpr std::size_t kIterations = 1'000'000;
    static constexpr std::size_t kBuckets = 100;
    std::vector<size_t> buckets(kBuckets, 0);

    CheapRand fr;
    for (size_t i = 0; i < kIterations; ++i) {
        buckets[fr() % kBuckets]++;
    }

    constexpr double expected = static_cast<double>(kIterations) / kBuckets;
    for (const size_t count: buckets) {
        EXPECT_NEAR(count, expected, expected * 0.1);
    }
}

TEST(FastRand, NoSequentialPattern) {
    CheapRand fr;
    static constexpr std::size_t kSamples = 1000;
    std::unordered_set<int64_t> diffs;

    uint32_t prev = fr();
    for (std::size_t i = 0; i < kSamples; ++i) {
        uint32_t curr = fr();
        // Store the difference between consecutive values
        diffs.insert(static_cast<int64_t>(curr) - prev);
        prev = curr;
    }

    // If this were a counter (even with a step > 1), diffs.size() would be 1.
    // If it were a Round Robin pattern, the number of unique differences would be very small.
    // For a PRNG, the number of unique differences should be close to the number of samples.
    ASSERT_GT(diffs.size(), kSamples * 0.9);
}
