# ==============================================================================
# UMI CMake Build Helpers
#
# This file defines a set of CMake functions that provide a lightweight
# abstraction layer similar to Bazel build rules.
#
# These functions follow a consistent naming convention and automatically
# prefix all generated targets with `umi_`, while also providing convenient
# alias targets of the form `umi::<name>`.
#
# Defined functions:
#   - umi_cpp_library()     — define a C++ library (shared or header-only)
#   - umi_cpp_test()        — define a unit test target (integrated with CTest)
#   - umi_cpp_executable()  — define a standalone or benchmark executable
#
# All functions respect the following build-time options:
#   UMI_BUILD_TESTS   — enable or disable test targets
#   UMI_BUILD_BENCH   — enable or disable benchmark targets
#
# Dependencies:
#   include(GNUInstallDirs)
#   include(CMakeParseArguments)
#
# Example:
#   umi_cpp_library(
#     NAME math
#     SRCS "math_utils.cpp"
#     HDRS "math_utils.h"
#     DEPS umi::core
#   )
#
#   umi_cpp_test(
#     NAME math_test
#     SRCS "math_test.cc"
#     DEPS umi::math GTest::gtest_main
#   )
#
#   umi_cpp_executable(
#     NAME benchmark_runner
#     SRCS "bench_main.cc"
#     DEPS umi::core benchmark::benchmark
#     BENCH
#   )
# ==============================================================================
include(GNUInstallDirs)
include(CMakeParseArguments)

# umi_cpp_library()
#
# CMake function to create a C++ library in the UMI project style.
#
# Parameters:
#   NAME:        Name of the library (required)
#   HDRS:        List of header files (optional)
#   SRCS:        List of source files (.cc, .cpp, etc.)
#   DEPS:        List of dependent libraries to link against
#   COPTS:       List of private compile options
#
# Options:
#   PUBLIC:      Marks the library as publicly visible (for installation)
#   TESTONLY:    Builds the library only when UMI_BUILD_TESTS is enabled
#   BENCHONLY:   Builds the library only when UMI_BUILD_BENCH is enabled
#
# Behavior:
#   - Automatically prefixes target names with 'umi_' (e.g., umi_math).
#   - Creates alias target `umi::<name>` for convenient linking.
#   - If no source files are provided, creates a header-only INTERFACE library.
#   - Includes default UMI include directories for both build and install interfaces.
#   - Automatically filters out header files from SRCS if accidentally listed.
#
# Note:
#   Header-only libraries are created as INTERFACE targets,
#   while others are built as SHARED libraries.
#
# Usage:
#   umi_cpp_library(
#     NAME
#       math
#     HDRS
#       "math_utils.h"
#     SRCS
#       "math_utils.cc"
#     DEPS
#       umi::core
#     COPTS
#       "-Wall" "-Wextra"
#     PUBLIC
#   )
function(umi_cpp_library)
    set(options PUBLIC TESTONLY BENCHONLY)
    set(oneValueArgs NAME)
    set(multiValueArgs HDRS SRCS DEPS COPTS)
    cmake_parse_arguments(ARGS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(_NAME "umi_${ARGS_NAME}")

    if (ARGS_NAME STREQUAL "")
        message(FATAL_ERROR "Name of library is required")
    endif()

    if (NOT ${UMI_BUILD_TESTS} AND ${ARGS_TESTONLY})
        return()
    endif()

    if (NOT ${UMI_BUILD_BENCH} AND ${ARGS_BENCHONLY})
        return()
    endif()

    set(UMI_SOURCES "${ARGS_SRCS}")
    foreach(src_file IN LISTS UMI_SOURCES)
        if(${src_file} MATCHES ".*\\.(h|inc|hpp|hh)")
            list(REMOVE_ITEM UMI_SOURCES "${src_file}")
        endif()
    endforeach()

    if(UMI_SOURCES STREQUAL "")
        set(UMI_LIB_IS_HEADER_ONLY 1)
    else()
        set(UMI_LIB_IS_HEADER_ONLY 0)
    endif()


    if (UMI_LIB_IS_HEADER_ONLY)
        add_library(${_NAME} INTERFACE)
        target_include_directories(${_NAME}
            INTERFACE
            "$<BUILD_INTERFACE:${UMI_COMMON_INCLUDE_DIRS}>"
            "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        )
        target_link_libraries(${_NAME} INTERFACE ${ARGS_DEPS})
    else()
        add_library(${_NAME} SHARED ${ARGS_SRCS})
        target_include_directories(${_NAME}
            PUBLIC
            "$<BUILD_INTERFACE:${UMI_COMMON_INCLUDE_DIRS}>"
            "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        )

        target_link_libraries(${_NAME} PUBLIC ${ARGS_DEPS})
        target_compile_options(${_NAME} PRIVATE ${ARGS_COPTS})
    endif()

    add_library(umi::${ARGS_NAME} ALIAS ${_NAME})
    #TODO: Installation
endfunction()

# umi_cpp_test()
#
# CMake function to define a unit test target in the UMI project style.
# This imitates Bazel's cc_test rule.
#
# Parameters:
#   NAME:   Name of the test target (required)
#   SRCS:   List of source files for the test binary
#   DEPS:   List of dependent libraries to link with the test
#   COPTS:  List of private compile options
#
# Behavior:
#   - Creates an executable target with the specified sources.
#   - Links it against the listed dependencies.
#   - Registers it as a CTest target with `add_test`.
#   - Skips creation if UMI_BUILD_TESTS is disabled.
#
# Usage:
#   umi_cpp_test(
#     NAME
#       math_test
#     SRCS
#       "math_test.cpp"
#     DEPS
#       umi::math
#       GTest::gmock
#       GTest::gtest_main
#     COPTS
#       "-O0" "-g"
#   )
function(umi_cpp_test)
    if (NOT ${UMI_BUILD_TESTS})
        return()
    endif()

    cmake_parse_arguments(
        ARGS
        ""
        "NAME"
        "SRCS;COPTS;DEPS"
        ${ARGN}
    )

    set(_NAME ${ARGS_NAME})
    if (${_NAME} STREQUAL "")
        message(FATAL_ERROR "Test must have name")
    endif()

    add_executable(${_NAME} ${ARGS_SRCS})
    target_compile_options(${_NAME} PRIVATE ${ARGS_COPTS})
    target_link_libraries(${_NAME} PUBLIC ${ARGS_DEPS})
    add_test(NAME ${_NAME} COMMAND ${_NAME})

    if(UMI_WITH_ASAN AND TARGET umi_asan_interface)
        target_link_libraries(${_NAME} PRIVATE umi_asan_interface)
    endif()

    if(UMI_WITH_TSAN AND TARGET umi_tsan_interface)
        target_link_libraries(${_NAME} PRIVATE umi_tsan_interface)
    endif()

    if(UMI_WITH_UBSAN AND TARGET umi_ubsan_interface)
        target_link_libraries(${_NAME} PRIVATE umi_ubsan_interface)
    endif()

endfunction()

# umi_cpp_executable()
#
# CMake function to define an executable target in the UMI project style.
#
# Parameters:
#   NAME:   Name of the executable (required)
#   SRCS:   List of source files
#   HDRS:   List of header files (optional)
#   DEPS:   List of dependent libraries to link against
#   COPTS:  List of private compile options
#
# Options:
#   BENCH:  If specified, the target is built only when UMI_BUILD_BENCH is enabled.
#
# Behavior:
#   - Creates an executable with the given sources.
#   - Applies compile options and links dependencies.
#   - Skips creation if BENCH is specified and UMI_BUILD_BENCH is disabled.
#
# Note:
#   Future versions may include installation rules for executables.
#
# Usage:
#   umi_cpp_executable(
#     NAME
#       benchmark_runner
#     SRCS
#       "bench_main.cc"
#     DEPS
#       umi::core
#       benchmark::benchmark
#     COPTS
#       "-O3"
#     BENCH
#   )
function(umi_cpp_executable)

    cmake_parse_arguments(
        ARGS
        "BENCH"
        "NAME"
        "SRCS;COPTS;HDRS;DEPS"
        ${ARGN}
    )

    set(_NAME ${ARGS_NAME})

    if (${_NAME} STREQUAL "")
        message(FATAL_ERROR "Name for executable must be provided")
    endif()

    if (NOT ${UMI_BUILD_BENCH} AND ${ARGS_BENCH})
        return()
    endif()

    add_executable(${_NAME} ${ARGS_SRCS})
    target_compile_options(${_NAME} PRIVATE ${ARGS_COPTS})
    target_link_libraries(${_NAME} PUBLIC ${ARGS_DEPS})

    # TODO: Installation

endfunction()
