cmake_minimum_required(VERSION 3.20)

project(loom
    VERSION 0.1.0
    DESCRIPTION "GPU resource management and scheduling system"
    LANGUAGES CXX
)

# ============================================================
# C++ Configuration
# ============================================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for clang-tidy / IDEs
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ============================================================
# Options
# ============================================================

option(SANITIZE_ADDRESS
    "Enable AddressSanitizer"
    OFF
)

option(SANITIZE_THREAD
    "Enable ThreadSanitizer"
    OFF
)

if(SANITIZE_ADDRESS AND SANITIZE_THREAD)
    message(FATAL_ERROR
        "SANITIZE_ADDRESS and SANITIZE_THREAD cannot both be enabled"
    )
endif()

# ============================================================
# Compiler Warnings
# ============================================================

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# ============================================================
# AddressSanitizer
# ============================================================

if(SANITIZE_ADDRESS)

    message(STATUS "AddressSanitizer: ENABLED")

    add_compile_options(
        -fsanitize=address
        -fno-omit-frame-pointer
    )

    add_link_options(
        -fsanitize=address
    )

endif()

# ============================================================
# ThreadSanitizer
# ============================================================

if(SANITIZE_THREAD)

    message(STATUS "ThreadSanitizer: ENABLED")

    add_compile_options(
        -fsanitize=thread
        -fno-omit-frame-pointer
    )

    add_link_options(
        -fsanitize=thread
    )

endif()

# ============================================================
# Testing
# ============================================================

include(CTest)

enable_testing()

include(FetchContent)

# ============================================================
# GoogleTest
# ============================================================

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
)

# Prevent GoogleTest from overriding our compiler/runtime settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# ============================================================
# Google Benchmark
# ============================================================

FetchContent_Declare(
    googlebenchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.9.4.zip
)

# We don't need Benchmark's own tests
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googlebenchmark)

# ============================================================
# loom-core
# ============================================================

add_library(loom-core
    src/FdHandle.cpp
)

target_include_directories(loom-core
    PUBLIC
    include
)

target_compile_features(loom-core
    PUBLIC
    cxx_std_20
)

# ============================================================
# loom-sim
# ============================================================

add_library(loom-sim-core
    sim/TraceLoader.cpp
    sim/Simulator.cpp
)

target_include_directories(loom-sim-core
    PUBLIC
    sim
)

target_compile_features(loom-sim-core
    PUBLIC
    cxx_std_20
)

add_executable(loom-sim
    sim/main.cpp
)

target_link_libraries(loom-sim
    PRIVATE
    loom-sim-core
)

target_compile_features(loom-sim
    PRIVATE
    cxx_std_20
)

# ============================================================
# Tests
# ============================================================

add_executable(loom-tests
    tests/test_main.cpp
    tests/fd_handle_test.cpp
    tests/sim/trace_loader_test.cpp
    tests/sim/simulator_test.cpp
)

target_link_libraries(loom-tests
    PRIVATE
    loom-core
    loom-sim-core
    GTest::gtest_main
)

target_compile_features(loom-tests
    PRIVATE
    cxx_std_20
)

include(GoogleTest)

gtest_discover_tests(loom-tests)

# ============================================================
# Benchmarks
# ============================================================

add_executable(loom-bench
    bench/main.cpp
    bench/simulator_bench.cpp
)

target_link_libraries(loom-bench
    PRIVATE
    benchmark::benchmark
    loom-sim-core
)

target_compile_features(loom-bench
    PRIVATE
    cxx_std_20
)

# ============================================================
# Build Summary
# ============================================================

message(STATUS "")
message(STATUS "========================================")
message(STATUS " Loom Build Configuration")
message(STATUS "========================================")
message(STATUS " C++ Standard : C++${CMAKE_CXX_STANDARD}")
message(STATUS " Compiler     : ${CMAKE_CXX_COMPILER_ID}")
message(STATUS " Build Type   : ${CMAKE_BUILD_TYPE}")
message(STATUS " ASan         : ${SANITIZE_ADDRESS}")
message(STATUS " TSan         : ${SANITIZE_THREAD}")
message(STATUS "========================================")
message(STATUS "")
