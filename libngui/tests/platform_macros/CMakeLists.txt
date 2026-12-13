# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Every public header compiles after the window system's own headers (ADR-129).
# A program may include <windows.h> or <X11/Xlib.h> before NewGUI, and their
# macros (min and max, CreateWindow, X11's None and Bool ...) must not break a
# NewGUI header. One translation unit per header: the system headers as such a
# program has them (*PlatformMacros.hpp), then the header. Building the object
# library is the check; it runs no test.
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
    set(headerRoot "${libngui_root}")
endif()
file(GLOB_RECURSE publicHeaders RELATIVE "${headerRoot}" CONFIGURE_DEPENDS
    "${headerRoot}/libngui/*.hpp")
list(FILTER publicHeaders EXCLUDE REGEX "(^|/)private/")
set(sources)
foreach(header IN LISTS publicHeaders)
    string(MAKE_C_IDENTIFIER "${header}" name)
    set(first "")
    if(header STREQUAL "libngui/test/gtest.hpp")
        # GoogleTest's own names (testing::Bool() against X11's Bool) are not
        # NewGUI's to keep free.
        set(first "#include <gtest/gtest.h>  // IWYU pragma: keep\n")
    endif()
    set(source "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
    # The includes are the check: misc-include-cleaner must keep them.
    set(keep "  // IWYU pragma: keep")
    file(CONFIGURE OUTPUT "${source}"
        CONTENT "${first}#include \"${prelude}\"${keep}\n#include <${header}>${keep}\n")
    list(APPEND sources "${source}")
endforeach()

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
# The headers of the optional libraries come with them; standalone, only
# those of the installed ones are there.
ngui_configure_target(ngui_platform_macro_check)
