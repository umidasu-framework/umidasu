umi_cpp_library(
  NAME safety
  HDRS
    "defer.hpp"
    "expect.hpp"
    "ownership.hpp"
    "internal/defer_storage.hpp"
  DEPS
    umi::concepts
  PUBLIC
)

umi_cpp_test(
  NAME safety_test
  SRCS
    "expect_tests.cpp"
    "ownership_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::safety
)
