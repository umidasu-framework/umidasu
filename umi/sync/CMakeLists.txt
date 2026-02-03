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
  PUBLIC
)

umi_cpp_test(
  NAME sync_test
  SRCS
    "wait_group_tests.cpp"
    "internal/circular_buffer_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::sync
)

umi_cpp_test(
  NAME chan_tests
  SRCS
    "chan_tests.cpp"
  DEPS
    umi::sync
    GTest::gtest
    GTest::gmock
)
