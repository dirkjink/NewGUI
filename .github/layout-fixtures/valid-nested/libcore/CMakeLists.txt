cmake_minimum_required(VERSION 3.28...4.4)
project(libcore VERSION 0.1.0 LANGUAGES CXX)
# A root package may consume a package of a nested workspace.
if(NOT TARGET dsl::dsl)
  find_package(libdsl 0.1 CONFIG REQUIRED)
endif()
include(cmake/libcore-api-docs.cmake)
