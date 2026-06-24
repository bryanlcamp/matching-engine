cmake_minimum_required(VERSION 3.25)

add_library(matching_engine INTERFACE)

target_include_directories(matching_engine INTERFACE 
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_features(matching_engine INTERFACE cxx_std_23)