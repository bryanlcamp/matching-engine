cmake_minimum_required(VERSION 3.25)

# Target defined as an INTERFACE library since it consists entirely of header templates
add_library(matching_engine INTERFACE)

# Bind the target's explicit header search horizons cleanly using INTERFACE scopes
target_include_directories(matching_engine 
  INTERFACE 
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

message(STATUS "[CMAKE] Core matching_engine interface matrix library layer registered.")