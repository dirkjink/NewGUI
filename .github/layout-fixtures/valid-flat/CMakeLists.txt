cmake_minimum_required(VERSION 3.28...4.4)
project(fixture-workspace VERSION 0.1.0 LANGUAGES CXX)
include(CTest)
add_subdirectory(libcore)
# Command names in any case: the checker must still see the package added.
ADD_SUBDIRECTORY(app)
