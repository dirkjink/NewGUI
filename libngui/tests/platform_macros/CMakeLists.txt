# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Every public header compiles after the window system's own headers (ADR-129).
# A program may include <windows.h> or <X11/Xlib.h> before NewGUI, and their
# macros (min and max, CreateWindow, X11's None and Bool ...) must not break a
# NewGUI header. One source includes the system headers as such a program has
# them (*_platform_macros.hpp), then all public headers. Building the object
# library is the check; it runs no test.
option(LIBNGUI_CHECK_EACH_HEADER
    "Compile each public header in a source of its own, so that one that needs another's includes fails"
    OFF)
if(WIN32)
    set(prelude windows_platform_macros.hpp)
elseif(UNIX AND NOT APPLE)
    find_path(LIBNGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
    if(NOT LIBNGUI_XLIB_INCLUDE_DIR)
        message(STATUS "No X11 headers: the public headers are not checked against X11's macros")
        return()
    endif()
    set(prelude x11_platform_macros.hpp)
else()
    return()
endif()

# The public headers of the package: in-tree everything below
# libngui/libngui/ except the internal ones (private/); against an
# installation the headers it holds, which are those of the libraries it
# was built with.
get_target_property(headerRoot ngui::ngui IMPORTED)
if(headerRoot)
    # The base directory of the installed header file set.
    get_target_property(headerRoot ngui::ngui HEADER_DIRS)
    list(GET headerRoot 0 headerRoot)
else()
    # in-tree: the package whose project() is libngui
    set(headerRoot "${libngui_SOURCE_DIR}")
endif()
file(GLOB_RECURSE publicHeaders RELATIVE "${headerRoot}" CONFIGURE_DEPENDS
    "${headerRoot}/libngui/*.hpp")
list(FILTER publicHeaders EXCLUDE REGEX "(^|/)private/")
# The includes are the check: misc-include-cleaner must keep them.
set(keep "  // IWYU pragma: keep")
set(sources)
set(allHeaders "")
foreach(header IN LISTS publicHeaders)
    set(first "")
    if(header STREQUAL "libngui/test/gtest.hpp")
        # GoogleTest's own names (testing::Bool() against X11's Bool) are not
        # NewGUI's to keep free: in a source of its own, after GoogleTest.
        set(first "#include <gtest/gtest.h>${keep}\n")
    elseif(NOT LIBNGUI_CHECK_EACH_HEADER)
        string(APPEND allHeaders "#include <${header}>${keep}\n")
        continue()
    endif()
    string(MAKE_C_IDENTIFIER "${header}" name)
    set(source "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
    file(CONFIGURE OUTPUT "${source}"
        CONTENT "${first}#include \"${prelude}\"${keep}\n#include <${header}>${keep}\n")
    list(APPEND sources "${source}")
endforeach()
if(allHeaders)
    set(source "${CMAKE_CURRENT_BINARY_DIR}/all_public_headers.cpp")
    file(CONFIGURE OUTPUT "${source}" CONTENT "#include \"${prelude}\"${keep}\n${allHeaders}")
    list(APPEND sources "${source}")
endif()

add_library(ngui_platform_macro_check OBJECT ${sources})
target_include_directories(ngui_platform_macro_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT WIN32)
    target_include_directories(ngui_platform_macro_check SYSTEM PRIVATE "${LIBNGUI_XLIB_INCLUDE_DIR}")
endif()
target_link_libraries(ngui_platform_macro_check PRIVATE ngui::ngui ngui::testkit GTest::gtest)
# The headers of an optional library come with its export macro
# (<libngui/export_skia.hpp> ...), which CMake writes only when the library
# is built. Without the library they are still checked, with an empty macro.
foreach(target IN ITEMS skia blend2d text svg)
    if(TARGET ngui::${target})
        target_link_libraries(ngui_platform_macro_check PRIVATE ngui::${target})
    else()
        string(TOUPPER "${target}" upper)
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/stand-in/libngui/export_${target}.hpp"
            CONTENT "#pragma once\n#define LIBNGUI_${upper}_EXPORT\n")
    endif()
endforeach()
target_include_directories(ngui_platform_macro_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/stand-in")
