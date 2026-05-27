umi_cpp_test(
  NAME test_parallel_sort
  SRCS "test_parallel_sort.cpp"
  DEPS
    umi::runtime
    umi::safety
    umi::sync
    GTest::gtest
)

umi_cpp_test(
  NAME test_co_inegration
  SRCS "test_co_integration.cpp"
  DEPS
    umi::runtime
    umi::safety
    umi::sync
    GTest::gtest
    GTest::gtest_main
)
