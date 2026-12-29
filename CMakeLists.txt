# Host build from the repository root: the Mac simulator and its tests, so editors
# and CMake tooling can open the project at the top level.
#
#   cmake -G Ninja -B build && cmake --build build
#   ./build/simulator/solis_sim
#   ctest --test-dir build
#
# The firmware is a separate ESP-IDF project: build it with idf.py in firmware/.
cmake_minimum_required(VERSION 3.20)
project(solis C)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
enable_testing()

add_subdirectory(simulator)
