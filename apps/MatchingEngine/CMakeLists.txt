cmake_minimum_required(VERSION 3.25)

# Establish execution target file name
add_executable(MatchingEngineApp main.cpp)

# Link the core matching matrix objects directly into the compiled binary layout
target_link_libraries(MatchingEngineApp PRIVATE matching_engine)

# Enforce clean executable naming targets for production shell script lookups
set_target_properties(MatchingEngineApp PROPERTIES
  OUTPUT_NAME "MatchingEngine"
)

# Cross-platform thread package resolution management pass
find_package(Threads REQUIRED)
target_link_libraries(MatchingEngineApp PRIVATE Threads::Threads)

message(STATUS "[CMAKE] Driver application source target mapped successfully.")
