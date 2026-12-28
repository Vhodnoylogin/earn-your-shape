cmake_minimum_required(VERSION 3.25)
project(LivingPhysique VERSION 0.3.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build directory such as target/native")
endif()

option(LP_BUILD_TESTS "Build the offline simulation and configuration tests" ON)
if(LP_BUILD_TESTS)
    enable_testing()
endif()

# The package and the test runner consume the binaries at the build root.
if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
if(CMAKE_GENERATOR MATCHES "^Ninja" AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    include(development/living-physique/tools/cmake/MsvcIncludes.cmake)
endif()
add_subdirectory(development/living-physique game)
