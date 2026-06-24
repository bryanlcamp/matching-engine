## Overview 

matching-engine is a cross-platform, ultra-low latency matching engine core implemented in modern C++23. The architecture is designed with mechanical sympathy in mind, focusing on minimal cache misses, deterministic execution paths, and zero dynamic memory allocations on the hot path. Develop is ongoing.

## Design and Architecture Overview

The system is split into distinct layers to maintain separation of concerns while keeping the processing loop entirely tight:

1. Note the exchange makes use of my existing (SPSC) ring buffer that eliminates false sharing and cache line bouncing.
2. Execution Core: The matching engine itself operates as a purely single-threaded, isolated state machine. It handles price priority and time priority order matching using contiguous arrays completely bypassing the heap.

## Build Requirements

* CMake 3.25 or higher
* A modern C++ compiler supporting C++23 features (Clang 16+, GCC 13+, or MSVC 2022)

## Compilation via CLI

A unified shell script is provided to manage the workspace build configurations:

Purge the existing build directory cache:
$ ./build.sh clean

Initialize the project build architecture:
$ ./build.sh init

Compile the high-performance application executable binary:
$ ./build.sh MatchingEngine