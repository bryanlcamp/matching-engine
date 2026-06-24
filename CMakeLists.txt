cmake_minimum_required(VERSION 3.25)
project(matching-engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Expose top-level include and library header directories globally
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/matching_engine/include
)

if(NOT MSVC)
    add_compile_options(-O3 -march=native -Wall -Wextra -Wconversion -Werror)
else()
    add_compile_options(/O2 /Oi /Ot /W4 /WX /std:c++latest)
endif()

# Routes compilation down to apps/MatchingEngine/CMakeLists.txt
add_subdirectory(apps/MatchingEngine)