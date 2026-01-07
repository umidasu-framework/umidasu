umi_cpp_library(
  NAME safety
  HDRS
    "defer.h"
    "expect.h"
    "internal/defer_storage.h"
  DEPS
    umi::concepts
  PUBLIC
)

umi_cpp_test(
  NAME safety_test
  SRCS "expect_tests.cpp"
  DEPS
    GTest::gmock
    GTest::gtest_main
    umi::safety
)
