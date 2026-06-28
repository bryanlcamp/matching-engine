cmake_minimum_required(VERSION 3.25)

# Utilize CMake's native configuration detection tools to locate the local framework
find_package(GTest REQUIRED)

# Define the local unit testing validation target application binary
add_executable(MatchingEngineTests
  # Feeding the bootstrap entry point keeps CMake happy and satisfies source invariants
  MatchingEngineTests.cpp
)

# Bind links across our compilation layers to authorize validation sweeps inside the core matrix
target_link_libraries(MatchingEngineTests 
  PRIVATE 
    matching_engine
    GTest::gtest_main
    GTest::gtest
    Threads::Threads
)

# Integrates GoogleTest discovery tools to map execution sequences into IDE target browsers
include(GoogleTest)
gtest_discover_tests(MatchingEngineTests)

message(STATUS "[CMAKE] Local Testing Suite configuration finalized.")