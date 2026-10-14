cmake_minimum_required(VERSION 3.25)
project(Facet VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(manifold REQUIRED)

# ---- geometry kernel (no UI): the part that holds the IP ----
add_library(facet_core STATIC
  src/core/data.cpp
  src/core/solid.cpp
  src/core/gems.cpp
  src/core/graph.cpp
  src/core/builders.cpp)
target_include_directories(facet_core PUBLIC src)
target_link_libraries(facet_core PUBLIC manifold::manifold)

add_executable(core_test tests/core_test.cpp)
target_link_libraries(core_test PRIVATE facet_core)
enable_testing()
add_test(NAME core COMMAND core_test)
