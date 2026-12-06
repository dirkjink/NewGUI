# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Every public header compiles after the window system's own headers (ADR-129).
# A program may include <windows.h> or <X11/Xlib.h> before NewGUI, and their
# macros (min and max, CreateWindow, X11's None and Bool ...) must not break a
# NewGUI header. One translation unit per header: the system headers as such a
# program has them (PlatformMacros*.h), then the header. Building the object
# library is the check; it runs no test.
if(WIN32)
    set(prelude WindowsPlatformMacros.h)
elseif(UNIX AND NOT APPLE)
    find_path(NGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
    if(NOT NGUI_XLIB_INCLUDE_DIR)
        message(STATUS "No X11 headers: the public headers are not checked against X11's macros")
        return()
    endif()
    set(prelude X11PlatformMacros.h)
else()
    return()
endif()

file(GLOB_RECURSE publicHeaders RELATIVE "${PROJECT_SOURCE_DIR}/include" CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/include/ngui/*.h")
set(sources)
foreach(header IN LISTS publicHeaders)
    string(MAKE_C_IDENTIFIER "${header}" name)
    set(first "")
    if(header STREQUAL "ngui/test/GTest.h")
        # GoogleTest's own names (testing::Bool() against X11's Bool) are not
        # NewGUI's to keep free.
        set(first "#include <gtest/gtest.h>\n")
    endif()
    set(source "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
    file(CONFIGURE OUTPUT "${source}"
        CONTENT "${first}#include \"${prelude}\"\n#include <${header}>\n")
    list(APPEND sources "${source}")
endforeach()

add_library(ngui_platform_macro_check OBJECT ${sources})
target_include_directories(ngui_platform_macro_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT WIN32)
    target_include_directories(ngui_platform_macro_check SYSTEM PRIVATE "${NGUI_XLIB_INCLUDE_DIR}")
endif()
target_link_libraries(ngui_platform_macro_check PRIVATE ngui::ngui ngui::testkit GTest::gtest)
ngui_configure_target(ngui_platform_macro_check)
