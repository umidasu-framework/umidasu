umi_cpp_library(
  NAME runtime_internals
  HDRS
    "internal/barrier.hpp"
    "internal/event_wait.hpp"
    "internal/mpmc_queue.hpp"
    "internal/ws_deque.hpp"
  SRCS
    "internal/event_wait.cpp"
    "internal/barrier.cpp"
  DEPS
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
