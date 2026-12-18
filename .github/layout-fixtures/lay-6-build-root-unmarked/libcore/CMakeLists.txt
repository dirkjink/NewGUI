cmake_minimum_required(VERSION 3.28...4.4)
project(libcore VERSION 0.1.0 LANGUAGES CXX)
add_library(libcore INTERFACE)
target_compile_options(libcore INTERFACE "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")
