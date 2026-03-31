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
  NAME sync
  HDRS
    "internal/circular_buffer.hpp"
    "internal/wait_slots.hpp"
    "chan.hpp"
    "launch.hpp"
    "wait_group.hpp"
  SRCS
    "wait_group.cpp"
    "internal/cheap_rand.cpp"
  DEPS
    umi::runtime
    umi::internal_cheap_rand
  PUBLIC
)

#umi_cpp_test(
#  NAME sync_test
#  SRCS
#    "wait_group_tests.cpp"
#    "internal/circular_buffer_tests.cpp"
#  DEPS
#    GTest::gmock
#    GTest::gtest_main
#    umi::sync
#)

#umi_cpp_test(
#  NAME chan_tests
#  SRCS
#    "chan_tests.cpp"
#  DEPS
#    umi::sync
#    GTest::gtest
#    GTest::gmock
#)
