cmake_minimum_required(VERSION 3.28...4.4)
project(fixture-workspace VERSION 0.1.0 LANGUAGES CXX)
include(CTest)
# Nested workspaces first: they may be producers of the root's packages.
add_subdirectory(workspaces/dsl)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/libcore")
add_subdirectory(app)
