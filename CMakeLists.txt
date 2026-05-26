cmake_minimum_required(VERSION 3.20)
project(umi LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(CTest)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND UMI_COMMON_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR})
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

########################## SANITIZERS SUPPORT ##########################
option(UMI_WITH_ASAN "Enable AddressSanitizer" OFF)
option(UMI_WITH_TSAN "Enable ThreadSanitizer" OFF)
option(UMI_WITH_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)

include(UmiSanitizers)

if(UMI_WITH_ASAN)
    message(STATUS "Building under ASan")
    _umi_add_sanitizer_interface(umi_asan_interface address)
endif()

if(UMI_WITH_TSAN)
    message(STATUS "Building under TSan")
    _umi_add_sanitizer_interface(umi_tsan_interface thread)
endif()

if(UMI_WITH_UBSAN)
    message(STATUS "Building under UBSan")
    _umi_add_sanitizer_interface(umi_ubsan_interface undefined)
endif()

include(UmiHelpers)
########################################################################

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

if (${UMI_BUILD_TESTS})
    add_subdirectory(tests)
endif()

# TODO: INSTALLING
if (UMI_ENABLE_INSTALL)
    message(ERROR "CURRENTLY INSTALLATION IS NOT SUPPORTED")
endif()
