# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# ngui-gallery: one window that shows how NewGUI looks, for the README and the
# docs site. With --snapshot it draws that window in every look, light and
# dark, into PNG files without a screen. It needs ngui::svg, ngui::text and a
# drawing backend (ngui::skia or ngui::blend2d); with ngui::sdl3 it also opens
# the window on the screen, without it only takes the screenshots. The
# workspace builds it with NEWGUI_BUILD_DEMO (presets skia, skia-msvc, tidy)
# or NEWGUI_BUILD_GALLERY (preset docs, whose workflow publishes the pictures).
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(ngui_gallery VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

# In a workspace build the targets come from the sibling package; standalone
# they are found as an installed package. Same names in both cases.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
foreach(library IN ITEMS svg text)
    if(NOT TARGET ngui::${library})
        message(FATAL_ERROR "ngui_gallery needs ngui::${library}: build libngui with "
            "LIBNGUI_WITH_SVG and LIBNGUI_WITH_TEXT")
    endif()
endforeach()
if(NOT TARGET ngui::skia AND NOT TARGET ngui::blend2d)
    message(FATAL_ERROR "ngui_gallery needs a drawing backend: build libngui with "
        "LIBNGUI_WITH_SKIA or LIBNGUI_WITH_BLEND2D")
endif()

add_executable(ngui_gallery
    ngui_gallery/gallery_views.cpp
    ngui_gallery/gallery_window.cpp
    ngui_gallery/ngui_gallery.cpp)
set_target_properties(ngui_gallery PROPERTIES OUTPUT_NAME ngui-gallery)
target_include_directories(ngui_gallery PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# ngui::remote: remote control and recording for ngui-hey and ngui-replay,
# always built (ADR-154)
target_link_libraries(ngui_gallery PRIVATE ngui::remote ngui::svg ngui::text)
# Skia, Blend2D and SDL3 where libngui has them: the backend the registry
# prefers draws (NGUI_BACKEND=blend2d chooses Blend2D where both are there),
# and without SDL3 only the screenshots work.
foreach(library IN ITEMS skia blend2d sdl3)
    if(TARGET ngui::${library})
        string(TOUPPER "${library}" upper)
        target_link_libraries(ngui_gallery PRIVATE ngui::${library})
        target_compile_definitions(ngui_gallery PRIVATE NGUI_GALLERY_WITH_${upper}=1)
    endif()
endforeach()
# Stripped in Release (ADR-121), as ngui_demo: GCC and Clang on ELF drop the
# symbol table, Apple's linker the debug information and local symbols;
# MSVC writes no symbol table into an .exe. C++23 comes with ngui::ngui, the
# other compiler settings from the presets (ADR-097).
target_link_options(ngui_gallery PRIVATE
    "$<$<AND:$<CONFIG:Release>,$<PLATFORM_ID:Darwin>>:LINKER:-S,-x>"
    "$<$<AND:$<CONFIG:Release>,$<NOT:$<OR:$<PLATFORM_ID:Darwin>,$<CXX_COMPILER_ID:MSVC>>>>:-s>")
# Haiku's icons beside it, where it points IconUtils::set_system_icon_directory()
# (icons/haiku): nearly every icon of the window is one NewGUI does not build
# in. The gallery reaches nothing outside its directory (LAY-6 of the
# template): the presets name them, built on its own the gallery is told,
# -DNGUI_GALLERY_ICON_DIR=<libngui>/data/icons/haiku/svg or, against an
# installation with the component libngui_icons, the directory the package
# names in LIBNGUI_ICON_DIR (<prefix>/share/libngui/icons/haiku). Without
# them the window shows only the icons NewGUI builds in.
set(NGUI_GALLERY_ICON_DIR "" CACHE PATH "The SVG icons the gallery copies beside it (libngui/data/icons/haiku/svg)")
if(IS_DIRECTORY "${NGUI_GALLERY_ICON_DIR}")
    add_custom_command(TARGET ngui_gallery POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${NGUI_GALLERY_ICON_DIR}"
            "$<TARGET_FILE_DIR:ngui_gallery>/icons/haiku"
        VERBATIM)
else()
    message(WARNING "ngui_gallery: NGUI_GALLERY_ICON_DIR names no directory, so Haiku's icons "
        "are not copied beside the gallery and its window and screenshots lack most icons")
endif()
# The program is not installed: it reads its icons from beside the executable,
# which a bin/ directory shared with other programs does not offer. Its
# license is, as that of every package (the template's rule LIC-4).
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/ngui_gallery)
