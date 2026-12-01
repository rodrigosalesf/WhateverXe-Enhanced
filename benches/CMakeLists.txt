cmake_minimum_required(VERSION 3.16)
include(FetchContent)

project(whateverxe_benchmarks LANGUAGES CXX)

# Optimized code with debug symbols, so CodSpeed flame graphs show function names.
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  google_benchmark
  GIT_REPOSITORY https://github.com/CodSpeedHQ/codspeed-cpp
  GIT_TAG v3.0.1
  SOURCE_SUBDIR google_benchmark
)
FetchContent_MakeAvailable(google_benchmark)

# The kext headers are self-contained CPU logic, as in tests/*.cpp.
add_executable(wex_bench
  tgl_csb.cpp
  display13_irq.cpp
  display13_wm.cpp
  vbt.cpp
  submit_history.cpp
)
target_include_directories(wex_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../WhateverXe)
target_link_libraries(wex_bench PRIVATE benchmark::benchmark_main)
