
umi_cpp_library(
  NAME sync
  HDRS
    "internal/circular_buffer.hpp"
    "internal/wait_slots.hpp"
    "chan.hpp"
    "launch.hpp"
    "wait_group.hpp"
  SRCS
    "wait_group.cpp"
  DEPS
    umi::runtime
    umi::internal_cheap_rand
    umi::internal_sched_task
  PUBLIC
)

umi_cpp_test(
  NAME circular_buffer_tests
  SRCS
    "internal/circular_buffer_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::sync
)

umi_cpp_test(
  NAME wait_group_tests
  SRCS
    "wait_group_tests.cpp"
  DEPS
    umi::runtime
    GTest::gmock
    GTest::gtest_main
    umi::sync
)

