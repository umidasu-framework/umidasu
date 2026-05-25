#include <benchmark/benchmark.h>
#include <utility>

#include <umi/safety/expect.hpp>
#include <umi/safety/ownership.hpp>

// ==== CONFIG ====
#if defined(__GNUC__) || defined(__clang__)
#define NOINLINE __attribute__((noinline))
#else
#define NOINLINE __declspec(noinline)
#endif

// ==== TEST TYPE ====
struct alignas(64) HeavyResource {
    uint64_t data[8];

    explicit HeavyResource(uint64_t v = 0) {
        for (uint64_t i = 0; i < 8; ++i) {
            data[i] = v + i;
        }
    }

    HeavyResource(HeavyResource &&other) noexcept {
        for (int i = 0; i < 8; ++i)
            data[i] = std::exchange(other.data[i], 0);
    }

    HeavyResource &operator=(HeavyResource &&other) noexcept {
        for (int i = 0; i < 8; ++i)
            data[i] = std::exchange(other.data[i], 0);
        return *this;
    }

    HeavyResource(const HeavyResource &) = delete;
};

// ==== BASELINE ====
NOINLINE HeavyResource PlainCall(uint64_t v, int64_t depth) {
    HeavyResource res(v);
    for (int i = 0; i < depth; ++i) {
        res.data[0] += 1;
    }
    return res;
}

// ==== EXPECT PATH (umi::Expect) ====
NOINLINE umi::Expect<HeavyResource, uint64_t> CallExpect(uint64_t v, int64_t depth, bool fail) {
    if (fail) {
        return umi::Failure(v);
    }
    HeavyResource res(v);

    for (int i = 0; i < depth; ++i) {
        res.data[0] += 1;
    }

    return umi::Ok<HeavyResource>(std::move(res));
}

// ==== EXPECT PROPAGATION (chain) ====
NOINLINE umi::Expect<HeavyResource, uint64_t>
CallExpectChain(uint64_t v, int64_t depth, bool fail) {
    if (depth == 0) {
        if (fail) return umi::Failure(v);
        return umi::Ok<HeavyResource>(std::in_place, v);
    }

    auto res = CallExpectChain(v + 1, depth - 1, fail);

    if (res.Failed()) {
        return umi::ownership::Pass(res).PropagateFailure();
    }

    auto resource = std::move(res).Value();
    resource.data[0] += 1;

    return umi::Ok<HeavyResource>(std::move(resource));
}

// ==== EXCEPTION PATH ====
NOINLINE HeavyResource
CallException(uint64_t v, int64_t depth, bool fail) {
    if (fail) {
        throw v;
    }

    HeavyResource res(v);

    for (int i = 0; i < depth; ++i) {
        res.data[0] += 1;
    }

    return res;
}

// ==== EXCEPTION CHAIN ====

NOINLINE HeavyResource
CallExceptionChain(uint64_t v, int depth, bool fail) {
    if (depth == 0) {
        if (fail) {
            throw v;
        }
        return HeavyResource(v);
    }

    auto res = CallExceptionChain(v + 1, depth - 1, fail);
    res.data[0] += 1;
    return res;
}

// ==== FAILURE PATTERN ====
struct FailurePattern {
    uint64_t counter = 0;
    uint64_t period;

    explicit FailurePattern(uint64_t p) : period(p) {
    }

    bool next() {
        return (++counter % period) == 0;
    }
};

// ==== BASELINE ====
static void BM_Plain(benchmark::State &state) {
    int64_t depth = state.range(0);

    for (auto _: state) {
        auto res = PlainCall(42, depth);
        benchmark::DoNotOptimize(res);
        benchmark::ClobberMemory();
    }
}


// ==== EXPECT SUCCESS ====
static void BM_Expect_Success(benchmark::State &state) {
    int64_t depth = state.range(0);

    for (auto _: state) {
        auto res = CallExpect(42, depth, false);
        benchmark::DoNotOptimize(res);
        benchmark::ClobberMemory();
    }
}


// ==== EXPECT FAILURE ====
static void BM_Expect_Failure(benchmark::State &state) {
    int64_t depth = state.range(0);

    for (auto _: state) {
        auto res = CallExpect(42, depth, true);
        benchmark::DoNotOptimize(res.GetFailure());
        benchmark::ClobberMemory();
    }
}


// ==== EXPECT CHAIN ====
static void BM_Expect_Chain_Mixed(benchmark::State &state) {
    int64_t depth = state.range(0);
    FailurePattern pattern(10); // 10%

    for (auto _: state) {
        bool fail = pattern.next();

        auto res = CallExpectChain(42, depth, fail);

        if (res.Failed())
            benchmark::DoNotOptimize(res.GetFailure());
        else
            benchmark::DoNotOptimize(res.Value());

        benchmark::ClobberMemory();
    }
}


// ==== EXCEPTION SUCCESS ====
static void BM_Exception_Success(benchmark::State &state) {
    int64_t depth = state.range(0);

    for (auto _: state) {
        try {
            auto res = CallException(42, depth, false);
            benchmark::DoNotOptimize(res);
        } catch (...) {
        }
        benchmark::ClobberMemory();
    }
}


// ==== EXCEPTION FAILURE ====
static void BM_Exception_Failure(benchmark::State &state) {
    int64_t depth = state.range(0);

    for (auto _: state) {
        try {
            auto res = CallException(42, depth, true);
            benchmark::DoNotOptimize(res);
        } catch (uint64_t e) {
            benchmark::DoNotOptimize(e);
        }
        benchmark::ClobberMemory();
    }
}


// ==== EXCEPTION CHAIN ====
static void BM_Exception_Chain_Mixed(benchmark::State &state) {
    int64_t depth = state.range(0);
    FailurePattern pattern(10);

    for (auto _: state) {
        bool fail = pattern.next();

        try {
            auto res = CallExceptionChain(42, static_cast<int>(depth), fail);
            benchmark::DoNotOptimize(res);
        } catch (uint64_t e) {
            benchmark::DoNotOptimize(e);
        }

        benchmark::ClobberMemory();
    }
}


// ==== Batch processing ====
constexpr int BATCH_SIZE = 10000;

static void BM_Expect_Batch(benchmark::State &state) {
    int64_t error_percent = state.range(0); // Получаем процент от 0 до 100

    for (auto _: state) {
        uint64_t accum = 0;
        for (unsigned int i = 0; i < BATCH_SIZE; ++i) {
            // Идеально ровное распределение ошибок
            bool fail = (i % 100) < error_percent;
            auto res = CallExpectChain(i, 4, fail);

            if (res.Failed()) {
                benchmark::DoNotOptimize(res.GetFailure());
            } else {
                accum += res.Value().data[0];
            }
        }
        benchmark::DoNotOptimize(accum);
    }
}

static void BM_Exception_Batch(benchmark::State &state) {
    int64_t error_percent = state.range(0);

    for (auto _: state) {
        uint64_t accum = 0;
        for (unsigned int i = 0; i < BATCH_SIZE; ++i) {
            bool fail = (i % 100) < error_percent;
            try {
                auto res = CallExceptionChain(i, 4, fail);
                accum += res.data[0];
            } catch (uint64_t e) {
                benchmark::DoNotOptimize(e);
            }
        }
        benchmark::DoNotOptimize(accum);
    }
}


BENCHMARK(BM_Plain)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 2. Expect Success (No errors)
BENCHMARK(BM_Expect_Success)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 3. Expect Failure (Returning of error)
BENCHMARK(BM_Expect_Failure)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 4. Expect Chain (Реальный проброс через цепочку с 10% ошибок)
BENCHMARK(BM_Expect_Chain_Mixed)->Arg(2)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 5. Exception Success (Путь без throw)
BENCHMARK(BM_Exception_Success)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 6. Exception Failure (Прямой throw)
BENCHMARK(BM_Exception_Failure)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

// 7. Exception Chain (Реальная раскрутка стека через 128 фреймов при 10%
// ошибок)
BENCHMARK(BM_Exception_Chain_Mixed)->Arg(2)->Arg(4)->Arg(16)->Arg(64)->Arg(128);

BENCHMARK(BM_Expect_Batch)
    ->Arg(0)
    ->Arg(1)
    ->Arg(5)
    ->Arg(10)
    ->Arg(25)
    ->Arg(50)
    ->Arg(75)
    ->Arg(100)
;

BENCHMARK(BM_Exception_Batch)
    ->Arg(0)
    ->Arg(1)
    ->Arg(5)
    ->Arg(10)
    ->Arg(25)
    ->Arg(50)
    ->Arg(75)
    ->Arg(100)
;

BENCHMARK_MAIN();
