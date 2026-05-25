umi_cpp_library(
  NAME expect
  HDRS
    "expect.hpp"
    "ownership.hpp"
  DEPS
     umi::concepts
  PUBLIC
)

umi_cpp_test(
  NAME expect_test
  SRCS
    "expect_tests.cpp"
    "ownership_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::safety
)

umi_cpp_executable(
  NAME
    expect_bench
  SRCS
    "expect_bench.cpp"
  DEPS
    umi::internal_cheap_rand
    benchmark::benchmark
  COPTS
    "-O3"
  BENCH
)

umi_cpp_library(
  NAME safety
  HDRS
    "defer.hpp"
    "internal/defer_storage.hpp"
  DEPS
    umi::concepts
    umi::expect
  PUBLIC
)

