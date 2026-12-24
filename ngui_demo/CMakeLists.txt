# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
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

include(GNUInstallDirs)

# In a workspace build the targets come from the sibling package; standalone
# they are found as an installed package. Same names in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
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
        ngui::remote
        ngui::sdl3
        ngui::skia
        ngui::svg
        ngui::text)
# Stripped in Release (ADR-121): GCC and Clang on ELF drop the symbol table,
# Apple's linker the debug information and local symbols (its -s is
# obsolete); MSVC writes no symbol table into an .exe. C++23 comes with
# ngui::ngui, the other compiler settings from the presets (ADR-097).
target_link_options(ngui_demo PRIVATE
    "$<$<AND:$<CONFIG:Release>,$<PLATFORM_ID:Darwin>>:LINKER:-S,-x>"
    "$<$<AND:$<CONFIG:Release>,$<NOT:$<OR:$<PLATFORM_ID:Darwin>,$<CXX_COMPILER_ID:MSVC>>>>:-s>")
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
# files. The demo reaches nothing outside its directory (LAY-6 of the
# template): the presets name them, built on its own the demo is told,
# -DNGUI_DEMO_ICON_DIR=<libngui>/data/icons/haiku/svg or, against an
# installation with the component libngui_icons, the directory the package
# names in LIBNGUI_ICON_DIR (<prefix>/share/libngui/icons/haiku).
# Without them the pages show the icons NewGUI builds in.
set(NGUI_DEMO_ICON_DIR "" CACHE PATH "The SVG icons the demo copies beside it (libngui/data/icons/haiku/svg)")
if(IS_DIRECTORY "${NGUI_DEMO_ICON_DIR}")
    add_custom_command(TARGET ngui_demo POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${NGUI_DEMO_ICON_DIR}"
            "$<TARGET_FILE_DIR:ngui_demo>/icons/haiku"
        VERBATIM)
else()
    message(STATUS "ngui_demo: NGUI_DEMO_ICON_DIR names no directory, so Haiku's icons are not copied beside the demo")
endif()
# The program is not installed: it reads its translations and icons from
# beside the executable, which a bin/ directory shared with other programs
# does not offer. Its license is, as that of every package (the template's
# rule LIC-4).
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/ngui_demo)
