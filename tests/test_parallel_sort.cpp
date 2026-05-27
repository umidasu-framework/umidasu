#include <umi/safety/defer.hpp>
#include <random>
#include <algorithm>
#include <gtest/gtest.h>
#include <gtest/gtest_prod.h>
#include <gtest/gtest-param-test.h>

#include <umi/sync/launch.hpp>
#include <umi/runtime/co.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/sync/wait_group.hpp>

#include <vector>

namespace tst = ::testing;
namespace stdr = std::ranges;

struct SortingCase {
    std::string description;
    std::vector<int> input;
};

static std::vector<SortingCase> GenerateSortingDataset() {
    std::vector<SortingCase> cases;

    cases.emplace_back("Empty_array", std::vector<int>{});
    cases.emplace_back("Single_element", std::vector<int>{8});
    cases.emplace_back("Small_array", std::vector<int>{89, 12, 32, 10});

    std::random_device entropy;
    std::mt19937 rand_alg(entropy());
    std::uniform_int_distribution random_value(0, 100'000);

    for (std::size_t size = 1; size < 1024 * 1024 ; size *= 2) {
        std::vector<int> testcase;
        testcase.reserve(size);

        for (std::size_t i = 0; i < size; i++) {
            testcase.emplace_back(random_value(rand_alg));
        }

        cases.emplace_back("Generated_size_" + std::to_string(size), std::move(testcase));
    }

    return cases;
}

static std::vector<std::size_t> GenerateThreadNumberRange() {
    return {1, 2, 3, 4, 5, 6, 7, 8, 16, 32, 64};
}

class MyParamTest : public tst::TestWithParam<std::tuple<SortingCase, std::size_t>> {};

template<typename Iter>
umi::Co<void> QSort(Iter begin, Iter end) {

    if (begin == end || std::next(begin) == end) {
        co_return;
    }

    auto pivot = *(begin + std::distance(begin, end)/2);

    // Values after first_part is bigger than *mid
    auto first_part = std::partition(begin, end, [&pivot] (auto&& v) {
        return v <= pivot;
    });

    // Values in first part are partitioned as [<p <p <p, p p p p] where p is pivot
    auto second_part = std::partition(begin, first_part, [&pivot](auto&& v) {
        return v < pivot;
    });


    umi::WaitGroup wg;

    auto task = [] (umi::WaitGroup& wg, Iter b, Iter e) -> umi::Co<void> {
        umi::Defer dfr{[&wg]{wg.Done();}};
        co_await QSort(b, e);
        co_return;
    };

    wg.Add(2);
    umi::Go(task(wg, begin, second_part));
    umi::Go(task(wg, first_part, end));

    co_await wg.Wait();

    co_return;
}

TEST_P(MyParamTest, ParallelSorting) {
    const auto& [params, threads_num] = GetParam();

    std::vector<int> umi_sorted = params.input;
    std::vector<int> std_sorted = umi_sorted;
    stdr::sort(std_sorted);

    {
         umi::Scheduler sched(threads_num);
         umi::WaitGroup wg;

        auto tramp = [&] () -> umi::Co<void> {
            co_await QSort(umi_sorted.begin(), umi_sorted.end());
            co_return;
        };

        umi::threadlock::SyncLaunch(sched, tramp());
    }

    EXPECT_EQ(umi_sorted, std_sorted);
}

struct PrintToStringParamName {
    template <class ParamType>
    std::string operator()(const tst::TestParamInfo<ParamType>& info) const {
        const auto& [sorting_case, threads_num] = info.param;

        std::string name = sorting_case.description + "__Threads_" + std::to_string(threads_num);

        stdr::replace_if(name, [](char c) {
            return !std::isalnum(c) && c != '_';
        }, '_');

        return name;
    }
};

INSTANTIATE_TEST_SUITE_P(
    SchedulerAlgoTests,
    MyParamTest,
    tst::Combine(
        tst::ValuesIn(GenerateSortingDataset()),
        tst::ValuesIn(GenerateThreadNumberRange())
    ),
    PrintToStringParamName()
);

int main(int argc, char** argv) {
    ::tst::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

