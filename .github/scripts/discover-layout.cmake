# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Taken over from the cmake-canonical template
# (https://github.com/dirkjink/cmake-canonical, .github/scripts/): docs/spec/
# below is the template's specification; CONVENTION.md says where NewGUI
# deviates (ADR-144). Only the copyright line and this note differ from
# the template's file.
#
# Prints the layout found by layout.cmake as one line of JSON, for the
# workflows (build matrix, standalone builds, docs, fuzz targets) and the
# Python scripts (layout.py). The rules themselves are checked by
# check-layout.cmake; this script lists what it finds, valid or not.
#
#   {"nested": [{"path": "workspaces/greet", "name": "greet"}],
#    "packages": [{"path": "workspaces/greet/libgreet", "name": "libgreet",
#                  "workspace": "workspaces/greet", "kind": "library",
#                  "tests": true}, ...]}
#
# Packages come in build order: a producer before its consumers.
#
# Usage: cmake [-D LAYOUT_ROOT=<dir>] [-D LAYOUT_SELECT=nested|packages]
#              -P .github/scripts/discover-layout.cmake
# LAYOUT_ROOT defaults to the current directory; LAYOUT_SELECT prints only
# that array.

cmake_minimum_required(VERSION 3.28...4.4)
include(${CMAKE_CURRENT_LIST_DIR}/layout.cmake)

if(NOT DEFINED LAYOUT_ROOT)
  set(LAYOUT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
layout_discover("${LAYOUT_ROOT}")

layout_get(nested LAYOUT_NESTED)
set(items "")
foreach(ws IN LISTS nested)
  get_filename_component(name "${ws}" NAME)
  list(APPEND items "{\"path\": \"${ws}\", \"name\": \"${name}\"}")
endforeach()
list(JOIN items ", " nested_json)
set(nested_json "[${nested_json}]")

layout_get(packages LAYOUT_PACKAGES)
set(items "")
foreach(path IN LISTS packages)
  layout_id(id "${path}")
  layout_get(name LAYOUT_PKG_${id}_NAME)
  layout_get(ws LAYOUT_PKG_${id}_WORKSPACE)
  layout_get(kind LAYOUT_PKG_${id}_KIND)
  layout_get(tests LAYOUT_PKG_${id}_TESTS)
  if(tests)
    set(tests true)
  else()
    set(tests false)
  endif()
  list(APPEND items "{\"path\": \"${path}\", \"name\": \"${name}\", \"workspace\": \"${ws}\", \"kind\": \"${kind}\", \"tests\": ${tests}}")
endforeach()
list(JOIN items ", " packages_json)
set(packages_json "[${packages_json}]")

if(NOT DEFINED LAYOUT_SELECT)
  set(output "{\"nested\": ${nested_json}, \"packages\": ${packages_json}}")
elseif(LAYOUT_SELECT STREQUAL "nested")
  set(output "${nested_json}")
elseif(LAYOUT_SELECT STREQUAL "packages")
  set(output "${packages_json}")
else()
  message(FATAL_ERROR "LAYOUT_SELECT must be nested or packages, not '${LAYOUT_SELECT}'")
endif()
# To standard output: message() would write to standard error.
execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${output}")
