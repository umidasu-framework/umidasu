cmake_minimum_required(VERSION 3.20)
project(umi LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(CTest)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND UMI_COMMON_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR})
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(UmiHelpers)


option(UMI_BUILD_TESTS "If ON UMI will build all of umi's own tests" ON)
option(UMI_BUILD_BENCH "If ON UMI will build all of umi's own benchmarks" ON)

message(STATUS "Building tests: ${UMI_BUILD_TESTS}")
message(STATUS "Building benchmarks: ${UMI_BUILD_BENCH}")

# If project included using `add_subdirectory(umidasu)`
# we don't need to perform proper installation
if(NOT CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    option(UMI_ENABLE_INSTALL "Enable installing" OFF)
else()
    option(UMI_ENABLE_INSTALL "Enable installing" ON)
endif()

include(PrepareDependencies)
add_subdirectory(umi)

# TODO: INSTALLING
if (UMI_ENABLE_INSTALL)
    message(ERROR "CURRENTLY INSTALLATION IS NOT SUPPORTED")
endif()
