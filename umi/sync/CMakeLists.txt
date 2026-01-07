umi_cpp_library(
  NAME sync
  HDRS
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
    "chan_tests.cpp"
    "wait_group_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::sync
)
