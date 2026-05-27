umi_cpp_library(
  NAME internal_cheap_rand
  HDRS
    "internal/cheap_rand.hpp"
  SRCS
    "internal/cheap_rand.cpp"
)

umi_cpp_test(
  NAME cheap_rand_test
  SRCS
    "internal/cheap_rand_tests.cpp"
  DEPS
    umi::internal_cheap_rand
    GTest::gmock
    GTest::gtest_main
)

umi_cpp_executable(
  NAME
    cheap_rand_bench
  SRCS
    "internal/cheap_rand_bench.cpp"
  DEPS
    umi::internal_cheap_rand
    benchmark::benchmark
  COPTS
    "-O3"
  BENCH
)

umi_cpp_library(
  NAME internal_sched_task
  HDRS
    "internal/sched_task.hpp"
)

umi_cpp_test(
  NAME sched_task_test
  SRCS
    "internal/sched_task_tests.cpp"
  DEPS
    umi::internal_sched_task
    GTest::gmock
    GTest::gtest_main
)

umi_cpp_library(
  NAME runtime_internals
  HDRS
    "internal/barrier.hpp"
    "internal/event_wait.hpp"
    "internal/mpmc_queue.hpp"
    "internal/ws_deque.hpp"
    "internal/sched_task.hpp"
  SRCS
    "internal/event_wait.cpp"
    "internal/barrier.cpp"
  DEPS
    umi::internal_cheap_rand
    umi::internal_sched_task
)

umi_cpp_library(
  NAME runtime
  HDRS
    "co.hpp"
    "co_handle.hpp"
    "scheduler.hpp"
  SRCS
    "scheduler.cpp"
  DEPS
    umi::internal_sched_task
    umi::runtime_internals
    umi::safety
  PUBLIC
)


umi_cpp_test(
  NAME runtime_internals_test
  SRCS
    "internal/barrier_tests.cpp"
  DEPS
    umi::runtime_internals
    GTest::gmock
    GTest::gtest_main
)

umi_cpp_test(
  NAME scheduler_test
  SRCS
    "scheduler_tests.cpp"
  DEPS
    umi::runtime
    GTest::gmock
    GTest::gtest_main
)
