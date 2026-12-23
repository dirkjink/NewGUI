# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The optional libraries next to the core, each with its own dependency and
# its own option LIBNGUI_WITH_*: the backends of Skia and Blend2D, the text
# subsystem and the vector icons. Included by the package's CMakeLists.txt,
# whose libngui_add_library() they are made with; each adds itself to
# libngui_installed_targets.

# --- Skia backend -----------------------------------------------------------------
# The Skia backend (specification 13), its own library: Skia headers appear
# in its sources only (13.5).
if(LIBNGUI_WITH_SKIA)
    find_package(unofficial-skia CONFIG REQUIRED)
    libngui_add_library(skia skia EXPORT_HEADER export_skia.hpp
        SOURCES
            libngui/gfx/skia/pdf_document.cpp
            libngui/gfx/skia/skia_backend.cpp
            libngui/print/skia_print_service.cpp
        HEADERS
            libngui/gfx/skia_backend.hpp
            libngui/gfx/pdf_document.hpp
            libngui/print/skia_print_service.hpp)
    # The print systems: GDI on Windows, CUPS (loaded with dlopen) elsewhere.
    if(WIN32)
        target_sources(libngui_skia PRIVATE libngui/print/gdi_printers.cpp)
        target_link_libraries(libngui_skia PRIVATE winspool gdi32)
    else()
        target_sources(libngui_skia PRIVATE libngui/print/cups_printers.cpp)
        target_link_libraries(libngui_skia PRIVATE ${CMAKE_DL_LIBS})
    endif()
    # vcpkg's Skia names libpng and zlib by their files, the test kit by
    # the targets PNG::PNG and ZLIB::ZLIB; Apple's ld warns about the same
    # archive twice on a line. Under Apple the files become those targets,
    # which CMake then lists once (CMP0156).
    if(APPLE)
        find_package(PNG REQUIRED)
        find_package(ZLIB REQUIRED)
        get_target_property(skiaLinks unofficial::skia::skia INTERFACE_LINK_LIBRARIES)
        string(REGEX REPLACE "[^;<>:]*/libpng16d?\\.a" "PNG::PNG" skiaLinks "${skiaLinks}")
        string(REGEX REPLACE "[^;<>:]*/libzd?\\.a" "ZLIB::ZLIB" skiaLinks "${skiaLinks}")
        set_target_properties(unofficial::skia::skia PROPERTIES
            INTERFACE_LINK_LIBRARIES "${skiaLinks}")
    endif()
    target_link_libraries(libngui_skia PRIVATE unofficial::skia::skia)
    # Skia is built without RTTI: UBSan's vptr check would need the type
    # information of its polymorphic classes (SkCanvas, SkDocument) in the
    # fuzz build.
    if(LIBNGUI_FUZZING)
        target_compile_options(libngui_skia PRIVATE -fno-sanitize=vptr)
    endif()
    list(APPEND libngui_installed_targets libngui_skia)
endif()

# --- Blend2D backend ----------------------------------------------------------------
# The Blend2D backend (specification 14), its own library like Skia's:
# Blend2D headers appear in its sources only.
if(LIBNGUI_WITH_BLEND2D)
    find_package(blend2d CONFIG REQUIRED)
    libngui_add_library(blend2d blend2d EXPORT_HEADER export_blend2d.hpp
        SOURCES
            libngui/gfx/blend2d/blend2d_backend.cpp
        HEADERS
            libngui/gfx/blend2d_backend.hpp)
    target_link_libraries(libngui_blend2d PRIVATE blend2d::blend2d)
    list(APPEND libngui_installed_targets libngui_blend2d)
endif()

# --- Text subsystem -----------------------------------------------------------------
# The text subsystem, its own library: HarfBuzz, SheenBidi,
# libunibreak, and the bundled fonts embedded as generated sources
# (data/fonts/).
if(LIBNGUI_WITH_TEXT)
    find_package(harfbuzz CONFIG REQUIRED)
    find_package(libunibreak CONFIG REQUIRED)
    find_package(SheenBidi CONFIG REQUIRED)
    set(libngui_embedded_fonts)
    foreach(font IN ITEMS
            "NotoSans-Regular|noto_sans_regular"
            "NotoSans-Bold|noto_sans_bold"
            "NotoSansMono-Regular|noto_sans_mono_regular"
            "LiberationSans-Regular|liberation_sans_regular"
            "LiberationSans-Bold|liberation_sans_bold"
            "LiberationMono-Regular|liberation_mono_regular")
        string(REPLACE "|" ";" parts "${font}")
        list(GET parts 0 file)
        list(GET parts 1 symbol)
        set(input "${PROJECT_SOURCE_DIR}/data/fonts/${file}.ttf")
        set(output "${PROJECT_BINARY_DIR}/generated/data/fonts/${file}.ttf.cpp")
        add_custom_command(
            OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
                -DNAMESPACE=ngui::text::details "-DSYMBOL=${symbol}"
                -DHEADER=libngui/text/private/embedded_fonts.hpp
                -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            COMMENT "Embedding ${file}.ttf"
            VERBATIM)
        list(APPEND libngui_embedded_fonts "${output}")
    endforeach()
    # clang-tidy skips generated sources (the template's rule QA-12).
    set_source_files_properties(${libngui_embedded_fonts} PROPERTIES SKIP_LINTING ON)
    libngui_add_library(text text EXPORT_HEADER export_text.hpp
        SOURCES
            libngui/text/core_text_source.cpp
            libngui/text/directwrite_source.cpp
            libngui/text/font_source.cpp
            libngui/text/font_text_system.cpp
            libngui/text/font_text_system_shaping.cpp
            libngui/text/fontconfig_source.cpp
            libngui/text/named_instances.cpp
            ${libngui_embedded_fonts}
        HEADERS
            libngui/text/font_source.hpp
            libngui/text/font_text_system.hpp)
    target_link_libraries(libngui_text
        PRIVATE
            harfbuzz::harfbuzz
            libunibreak::libunibreak
            SheenBidi::SheenBidi
            # dlopen() of the system's fontconfig (none where libc has it)
            ${CMAKE_DL_LIBS})
    if(WIN32)
        # the system's fonts (directwrite_source.cpp)
        target_link_libraries(libngui_text PRIVATE dwrite)
    elseif(APPLE)
        # the system's fonts (core_text_source.cpp)
        target_link_libraries(libngui_text PRIVATE "-framework CoreText"
            "-framework CoreFoundation")
    endif()
    list(APPEND libngui_installed_targets libngui_text)
endif()

# --- Vector icons -------------------------------------------------------------------
# Vector icons: lunasvg draws SVG into bitmaps, its own library:
# lunasvg headers appear in its sources only.
if(LIBNGUI_WITH_SVG)
    find_package(lunasvg CONFIG REQUIRED)
    libngui_add_library(svg svg EXPORT_HEADER export_svg.hpp
        SOURCES
            libngui/svg/icon_gamma.cpp
            libngui/svg/lunasvg_renderer.cpp
            libngui/svg/media_queries.cpp
        HEADERS
            libngui/svg/lunasvg_renderer.hpp
            libngui/svg/media_queries.hpp)
    target_link_libraries(libngui_svg PRIVATE lunasvg::lunasvg)
    list(APPEND libngui_installed_targets libngui_svg)
endif()
