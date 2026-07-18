cmake_minimum_required(VERSION 3.20)
project(grok-hft VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Put all binaries under build/bin for a stable path
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

option(HFT_BUILD_TESTS "Build unit/integration/stress tests" ON)
option(HFT_BUILD_BENCHMARKS "Build performance benchmarks" ON)
option(HFT_ENABLE_LIVE "Build live trading binary (needs OpenSSL)" ON)
option(HFT_NATIVE_ARCH "Enable -march=native" ON)
option(HFT_ASAN "AddressSanitizer" OFF)
option(HFT_TSAN "ThreadSanitizer" OFF)

# ---------------------------------------------------------------------------
# Compiler flags
# ---------------------------------------------------------------------------
add_library(hft_warnings INTERFACE)
target_compile_options(hft_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow
  -Wno-unused-parameter
)

add_library(hft_options INTERFACE)
target_compile_features(hft_options INTERFACE cxx_std_23)

if(CMAKE_BUILD_TYPE MATCHES "Release|RelWithDebInfo")
  target_compile_options(hft_options INTERFACE -O3 -DNDEBUG)
  if(HFT_NATIVE_ARCH)
    target_compile_options(hft_options INTERFACE -march=native)
  endif()
else()
  target_compile_options(hft_options INTERFACE -O0 -g)
endif()

if(HFT_ASAN)
  target_compile_options(hft_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(hft_options INTERFACE -fsanitize=address,undefined)
endif()
if(HFT_TSAN)
  target_compile_options(hft_options INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
  target_link_options(hft_options INTERFACE -fsanitize=thread)
endif()

# ---------------------------------------------------------------------------
# Include roots
# ---------------------------------------------------------------------------
set(HFT_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

# ---------------------------------------------------------------------------
# Dependencies (optional system libs)
# ---------------------------------------------------------------------------
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)

# ---------------------------------------------------------------------------
# Libraries (each compiles independently in dependency order)
# ---------------------------------------------------------------------------
add_subdirectory(src/memory)
add_subdirectory(src/core)
add_subdirectory(src/utils)
add_subdirectory(src/market_data)
add_subdirectory(src/execution)
add_subdirectory(src/risk)
add_subdirectory(src/strategy)
add_subdirectory(src/exchange)
add_subdirectory(src/backtest)
add_subdirectory(src/metrics)
add_subdirectory(src/ml)
add_subdirectory(src/net)
add_subdirectory(src/app)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(HFT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(HFT_BUILD_BENCHMARKS)
  add_subdirectory(tests/benchmarks)
endif()

message(STATUS "grok-hft ${PROJECT_VERSION}")
message(STATUS "  C++ standard : ${CMAKE_CXX_STANDARD}")
message(STATUS "  Build type   : ${CMAKE_BUILD_TYPE}")
message(STATUS "  Live trading : ${HFT_ENABLE_LIVE}")
message(STATUS "  OpenSSL      : ${OpenSSL_FOUND}")
