cmake_minimum_required(VERSION 3.25)
project(MatchingEngineWorkspace VERSION 1.0.0 LANGUAGES CXX)

# Enforce strict C++23 standard invariants across all compilers
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON) # Allows gnu++23 extensions on GCC/Clang

# Enforce global release build performance boundaries if not explicitly specified
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose build type: Debug Release RelWithDebInfo" FORCE)
endif()

# Enable Interprocedural Optimization / Link-Time Optimization (LTO)
include(CheckIPOSupported)
check_ipo_supported(RESULT ltoSupported OUTPUT errorReason)
if(ltoSupported)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
  message(STATUS "[CMAKE] Interprocedural Optimization (LTO) enabled successfully.")
else()
  message(WARNING "[CMAKE] LTO is not supported by the current compiler toolchain: ${errorReason}")
endif()

# Configure cross-platform, high-velocity compiler optimization flags
if(MSVC)
  add_compile_options(
    /O2         # Maximum speed optimizations
    /Oi         # Enable native architecture intrinsics
    /Ot         # Favor fast code execution pathways
    /W4         # High warning level parsing
    /permissive- # Enforce strict standard compliance
    /volatile:iso # Standard volatile behavior rules
  )
else()
  add_compile_options(
    -O3         # Aggressive loop unrolling and optimization passes
    -march=native # Generate vectorization lines native to the host CPU core architecture
    -Wall       # Standard warning blocks
    -Wextra     # Supplementary strict analysis
    -Wpedantic  # Enforce rigorous standard constraints
    -fno-plt    # Optimize position-independent code function pointer hops
  )
endif()

# Establish uniform global search paths for header file resolution passes
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# Register project internal architecture subdirectories
add_subdirectory(libs)
add_subdirectory(apps/MatchingEngine)
add_subdirectory(tests)