# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# ngui-hey: scripting from the command line (specification 20.7), as
# Haiku's hey; the parser lives in the library (libngui/remote/details/hey.hpp).
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(ngui_hey VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

# In a workspace build the target comes from the sibling package; standalone
# it is found as an installed package. Same name in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
if(NOT COMMAND ngui_configure_target)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../libngui/cmake")
    include(NguiCompilerOptions)
endif()

add_executable(ngui_hey ngui_hey/ngui_hey.cpp)
set_target_properties(ngui_hey PROPERTIES OUTPUT_NAME ngui-hey)
target_link_libraries(ngui_hey PRIVATE ngui::ngui)
ngui_configure_target(ngui_hey)
ngui_strip_in_release(ngui_hey)

# CMake strips the build RPATH on install. A relative install RPATH keeps a
# shared libngui in the same prefix loadable and the install relocatable.
if(APPLE)
    set(rpath_origin @loader_path)
else()
    set(rpath_origin $ORIGIN)
endif()
file(RELATIVE_PATH bin_to_lib
    ${CMAKE_INSTALL_FULL_BINDIR} ${CMAKE_INSTALL_FULL_LIBDIR})
set_target_properties(ngui_hey PROPERTIES
    INSTALL_RPATH ${rpath_origin}/${bin_to_lib})

install(TARGETS ngui_hey)
