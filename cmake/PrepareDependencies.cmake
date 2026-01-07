include(FetchContent)
include(CPM)

if (UMI_BUILD_TESTS)
    CPMAddPackage(
      NAME googletest
      GITHUB_REPOSITORY google/googletest
      GIT_TAG release-1.12.1
      VERSION 1.12.1
      OPTIONS "INSTALL_GTEST OFF" "BUILD_GMOCK ON" "gtest_force_shared_crt"
    )
endif()

if (UMI_BUILD_BENCH)
    CPMAddPackage(
      NAME benchmark
      GITHUB_REPOSITORY google/benchmark
      VERSION 1.9.3
      OPTIONS "BENCHMARK_ENABLE_TESTING Off"
    )
endif()

