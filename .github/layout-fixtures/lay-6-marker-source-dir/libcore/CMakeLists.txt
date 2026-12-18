cmake_minimum_required(VERSION 3.28...4.4)
project(libcore VERSION 0.1.0 LANGUAGES CXX)
add_library(libcore INTERFACE)
set(paths "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}")  # LAY-6: build tree root
