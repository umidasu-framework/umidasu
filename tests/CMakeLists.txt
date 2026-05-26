umi_cpp_test(
  NAME test_parallel_sort
  SRCS "test_parallel_sort.cc"
  DEPS
    umi::runtime
    umi::safety
    umi::sync
    GTest::gtest
)
