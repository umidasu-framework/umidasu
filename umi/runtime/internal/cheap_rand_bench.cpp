#include <benchmark/benchmark.h>
#include <umi/runtime/internal/cheap_rand.hpp>
#include <random>
#include <vector>

using umi::internal::CheapRand;

// --- SCENARIO 1: Fair Comparison in Thread Local Storage ---
// Previously mt19937 was on the stack, while CheapRand accessed TLS.
// Now both pay the TLS access penalty.
static void BM_FastRand_Pure_TLS(benchmark::State &state) {
    for (auto _: state) {
        benchmark::DoNotOptimize(CheapRand::Generate());
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_FastRand_Pure_TLS);

static void BM_Std_Mt19937_Pure_TLS(benchmark::State &state) {
    // mt19937 now also incurs TLS overhead
    thread_local std::mt19937 gen(0x9E3779B9);
    for (auto _: state) {
        benchmark::DoNotOptimize(gen());
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_Std_Mt19937_Pure_TLS);


// --- SCENARIO 2: Range Generation (Modulo vs Distribution) ---
// In real-world scenarios, we almost always need a number within a range [0, N).
static void BM_FastRand_Range_Modulo(benchmark::State &state) {
    for (auto _: state) {
        // Common fast approach using modulo
        benchmark::DoNotOptimize(CheapRand::Generate() % 100);
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_FastRand_Range_Modulo);

static void BM_Std_Range_Distribution(benchmark::State &state) {
    thread_local std::mt19937 gen(0x9E3779B9);
    // The standard requires using distributions for fair range generation
    std::uniform_int_distribution<uint32_t> dist(0, 99);
    for (auto _: state) {
        benchmark::DoNotOptimize(dist(gen));
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_Std_Range_Distribution);


// --- SCENARIO 3: Bulk Generation (Filling a Vector) ---
// This allows the compiler to unroll loops and apply auto-vectorization.
static void BM_FastRand_FillVector(benchmark::State &state) {
    std::vector<uint32_t> vec(1024);
    for (auto _: state) {
        for (size_t i = 0; i < vec.size(); ++i) {
            vec[i] = CheapRand::Generate();
        }
        benchmark::DoNotOptimize(vec.data());
    }
    state.SetItemsProcessed(state.iterations() * 1024);
}

BENCHMARK(BM_FastRand_FillVector);

static void BM_Std_Mt19937_FillVector(benchmark::State &state) {
    thread_local std::mt19937 gen(0x9E3779B9);
    std::vector<uint32_t> vec(1024);
    for (auto _: state) {
        for (size_t i = 0; i < vec.size(); ++i) {
            vec[i] = gen();
        }
        benchmark::DoNotOptimize(vec.data());
    }
    state.SetItemsProcessed(state.iterations() * 1024);
}

BENCHMARK(BM_Std_Mt19937_FillVector);


// --- SCENARIO 4: On-demand Creation (Initialization Cost) ---
// Measures the cost when a generator is created locally, used once, and destroyed.
static void BM_FastRand_Creation_Cost(benchmark::State &state) {
    for (auto _: state) {
        CheapRand fr; // Triggers state == 0 check and TSC read
        benchmark::DoNotOptimize(fr());
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_FastRand_Creation_Cost);

static void BM_Std_Mt19937_Creation_Cost(benchmark::State &state) {
    for (auto _: state) {
        std::mt19937 gen(12345); // Heavy initialization: seeds 624 state elements!
        benchmark::DoNotOptimize(gen());
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_Std_Mt19937_Creation_Cost);

constexpr uint32_t kNumWorkers = 16;

// --- SCENARIO 5: Work Stealing Simulation ---
// A worker is idle/starving and attempts to quickly find a "victim" (another thread)
// to steal a task from. Low latency is critical here.
static void BM_WorkStealing_FastRand(benchmark::State &state) {
    for (auto _: state) {
        // Select a random worker (simple % kNumWorkers for the benchmark)
        uint32_t victim = CheapRand::Generate() % kNumWorkers;
        benchmark::DoNotOptimize(victim);
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_WorkStealing_FastRand);

static void BM_WorkStealing_Mt19937(benchmark::State &state) {
    thread_local std::mt19937 gen(0x9E3779B9);
    for (auto _: state) {
        uint32_t victim = gen() % kNumWorkers;
        benchmark::DoNotOptimize(victim);
    }
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_WorkStealing_Mt19937);


// --- SCENARIO 6: Random Yield Decision (Dice Roll) ---
// A coroutine performs work and decides every N iterations whether to yield.
// Simulates a 1/64 chance of interruption.
// Vital that the generator doesn't cause pipeline stalls (bubbles).
static void BM_Coroutine_Yield_Decision_FastRand(benchmark::State &state) {
    size_t yields_count = 0;
    for (auto _: state) {
        // Check lower 6 bits (1/64 probability)
        if ((CheapRand::Generate() & 63) == 0) {
            yields_count++; // Simulate yield
        }
    }
    benchmark::DoNotOptimize(yields_count);
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_Coroutine_Yield_Decision_FastRand);

static void BM_Coroutine_Yield_Decision_Mt19937(benchmark::State &state) {
    thread_local std::mt19937 gen(0x9E3779B9);
    size_t yields_count = 0;
    for (auto _: state) {
        if ((gen() & 63) == 0) {
            yields_count++;
        }
    }
    benchmark::DoNotOptimize(yields_count);
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_Coroutine_Yield_Decision_Mt19937);

BENCHMARK_MAIN();
