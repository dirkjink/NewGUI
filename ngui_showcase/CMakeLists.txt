# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# ngui-showcase: NewGUI's functions, one topic per window, each with a
# monitor of the messages it receives; the look and the light or dark colors
# switch independently, and a look plugin loads from a file. It needs
# ngui::svg, ngui::text and a drawing backend (ngui::skia or ngui::blend2d);
# with ngui::sdl3 it opens real windows, without it runs on the headless
# platform only. The workspace builds it with NEWGUI_BUILD_DEMO (presets
# skia, skia-msvc, tidy).
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(ngui_showcase VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

# In a workspace build the targets come from the sibling package; standalone
# they are found as an installed package. Same names in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
foreach(library IN ITEMS svg text)
    if(NOT TARGET ngui::${library})
        message(FATAL_ERROR "ngui_showcase needs ngui::${library}: build libngui with "
            "LIBNGUI_WITH_SVG and LIBNGUI_WITH_TEXT")
    endif()
endforeach()
if(NOT TARGET ngui::skia AND NOT TARGET ngui::blend2d)
    message(FATAL_ERROR "ngui_showcase needs a drawing backend: build libngui with "
        "LIBNGUI_WITH_SKIA or LIBNGUI_WITH_BLEND2D")
endif()

add_executable(ngui_showcase
    ngui_showcase/commands.cpp
    ngui_showcase/controls_window.cpp
    ngui_showcase/drag_drop_window.cpp
    ngui_showcase/drawing_window.cpp
    ngui_showcase/layout_window.cpp
    ngui_showcase/lists_window.cpp
    ngui_showcase/looks_window.cpp
    ngui_showcase/message_monitor.cpp
    ngui_showcase/messaging_window.cpp
    ngui_showcase/ngui_showcase.cpp
    ngui_showcase/overview_window.cpp
    ngui_showcase/showcase_window.cpp
    ngui_showcase/text_window.cpp)
set_target_properties(ngui_showcase PROPERTIES OUTPUT_NAME ngui-showcase)
target_include_directories(ngui_showcase PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# ngui::remote: remote control and recording for ngui-hey and ngui-replay,
# always built (ADR-154)
target_link_libraries(ngui_showcase PRIVATE ngui::remote ngui::svg ngui::text)
# Skia, Blend2D and SDL3 where libngui has them: the backend the registry
# prefers draws (NGUI_BACKEND=blend2d chooses Blend2D where both are there),
# and without SDL3 the windows run on the headless platform only.
foreach(library IN ITEMS skia blend2d sdl3)
    if(TARGET ngui::${library})
        string(TOUPPER "${library}" upper)
        target_link_libraries(ngui_showcase PRIVATE ngui::${library})
        target_compile_definitions(ngui_showcase PRIVATE NGUI_SHOWCASE_WITH_${upper}=1)
    endif()
endforeach()
# Stripped in Release (ADR-121), as ngui_demo: GCC and Clang on ELF drop the
# symbol table, Apple's linker the debug information and local symbols;
# MSVC writes no symbol table into an .exe. C++23 comes with ngui::ngui, the
# other compiler settings from the presets (ADR-097).
target_link_options(ngui_showcase PRIVATE
    "$<$<AND:$<CONFIG:Release>,$<PLATFORM_ID:Darwin>>:LINKER:-S,-x>"
    "$<$<AND:$<CONFIG:Release>,$<NOT:$<OR:$<PLATFORM_ID:Darwin>,$<CXX_COMPILER_ID:MSVC>>>>:-s>")
# Haiku's icons beside it, where it points IconUtils::set_system_icon_directory()
# (icons/haiku): those NewGUI does not build in, for the windows "Drawing" and
# "Drag and drop". The showcase reaches nothing outside its directory (LAY-6
# of the template): the presets name them, built on its own the showcase is
# told, -DNGUI_SHOWCASE_ICON_DIR=<libngui>/data/icons/haiku/svg or, against
# an installation with the component libngui_icons, the directory the
# package names in LIBNGUI_ICON_DIR (<prefix>/share/libngui/icons/haiku).
# Without them those windows show only the icons NewGUI builds in.
set(NGUI_SHOWCASE_ICON_DIR "" CACHE PATH "The SVG icons the showcase copies beside it (libngui/data/icons/haiku/svg)")
if(IS_DIRECTORY "${NGUI_SHOWCASE_ICON_DIR}")
    add_custom_command(TARGET ngui_showcase POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${NGUI_SHOWCASE_ICON_DIR}"
            "$<TARGET_FILE_DIR:ngui_showcase>/icons/haiku"
        VERBATIM)
else()
    message(WARNING "ngui_showcase: NGUI_SHOWCASE_ICON_DIR names no directory, so Haiku's icons "
        "are not copied beside the showcase and its windows lack some icons")
endif()
# The program is not installed: it reads its icons from beside the executable,
# which a bin/ directory shared with other programs does not offer. Its
# license is, as that of every package (the template's rule LIC-4).
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/ngui_showcase)
