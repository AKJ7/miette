# The consumer project with CMake: uses an installed miette, as a project that doesn't use cx does. scripts/check-cmake.sh
# builds and runs it, and test_package/ does for the Conan recipe.

cmake_minimum_required(VERSION 3.23)
project(miette-consumer LANGUAGES CXX)

find_package(miette 0.1 CONFIG REQUIRED)

add_executable(miette-consumer src/main.cpp)
target_compile_features(miette-consumer PRIVATE cxx_std_23)
target_link_libraries(miette-consumer PRIVATE miette::miette)
