# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# ngui-demo: a window with a page for each part of the toolkit, to try it by
# hand. It opens real windows, so CI builds it but does not run it. It needs
# the libraries ngui::skia, ngui::sdl3, ngui::svg and ngui::text; the
# workspace builds it with NEWGUI_BUILD_DEMO (presets skia, skia-msvc).
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(ngui_demo VERSION 0.1.0 LANGUAGES CXX)

# In a workspace build the targets come from the sibling package; standalone
# they are found as an installed package. Same names in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
if(NOT COMMAND ngui_configure_target)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../libngui/cmake")
    include(NguiCompilerOptions)
endif()
foreach(library IN ITEMS skia sdl3 svg text)
    if(NOT TARGET ngui::${library})
        message(FATAL_ERROR "ngui_demo needs ngui::${library}: build libngui with "
            "LIBNGUI_WITH_SKIA, LIBNGUI_WITH_SDL3, LIBNGUI_WITH_SVG and LIBNGUI_WITH_TEXT")
    endif()
endforeach()

add_executable(ngui_demo ngui_demo/ngui_demo.cpp)
set_target_properties(ngui_demo PROPERTIES OUTPUT_NAME ngui-demo)
target_link_libraries(ngui_demo
    PRIVATE
        ngui::sdl3
        ngui::skia
        ngui::svg
        ngui::text)
ngui_configure_target(ngui_demo)
ngui_strip_in_release(ngui_demo)
# Blend2D as a second backend to choose with NGUI_BACKEND=blend2d.
if(TARGET ngui::blend2d)
    target_link_libraries(ngui_demo PRIVATE ngui::blend2d)
    target_compile_definitions(ngui_demo PRIVATE NGUI_DEMO_WITH_BLEND2D=1)
endif()
# Its translations beside it, where LocaleRoster::load_catalog() looks
# (data/po/*.po, compiled with msgfmt into data/locale/; the job "Format
# and spelling" checks that msgfmt gives the committed catalog).
add_custom_command(TARGET ngui_demo POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/data/locale"
        "$<TARGET_FILE_DIR:ngui_demo>/locale"
    VERBATIM)
# Haiku's icons beside it, where it points IconUtils::set_system_icon_directory()
# (icons/haiku): those NewGUI does not build in, for its pages of icons and
# files. libngui does not install them, so they come from its sources, as
# NguiCompilerOptions above does.
set(NGUI_DEMO_ICON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../libngui/data/icons/haiku/svg"
    CACHE PATH "The SVG icons the demo copies beside it (libngui/data/icons/haiku/svg)")
add_custom_command(TARGET ngui_demo POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${NGUI_DEMO_ICON_DIR}"
        "$<TARGET_FILE_DIR:ngui_demo>/icons/haiku"
    VERBATIM)
# Not installed: it reads its translations and icons from beside the
# executable, which a bin/ directory shared with other programs does not
# offer.
