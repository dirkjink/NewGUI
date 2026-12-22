# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The library package libngui (P1204R0): the core library ngui::ngui and the
# optional libraries next to it (Skia, Blend2D, text, SVG, SDL3, test kit),
# their unit tests and fuzz targets next to the code, the functional tests
# in tests/. Builds on its own or as part of the workspace
# (../CMakeLists.txt).
cmake_minimum_required(VERSION 3.28...4.4)

# In-source builds would drop generated headers (version.hpp, export.hpp)
# right next to the real ones in libngui/libngui/. Checked before project()
# so it fails before compiler detection.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()

# Static libraries appear on a link line only as often as the linker needs
# them (CMake 3.29+): Apple's ld warns about repeated ones, which CMake adds
# for linkers that resolve in one pass.
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()

# The vcpkg features follow from the CMake options (API consistency analysis
# 2026-12-16T15-02-14, finding 75); when libngui is built on its own, its
# project() is the first, where the toolchain reads them: no project() has
# run yet.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/NguiVcpkgFeatures.cmake)
if(NOT DEFINED PROJECT_NAME)
    ngui_vcpkg_features_from_options()
endif()

project(libngui VERSION 0.1.0
    DESCRIPTION "Cross-platform C++ UI toolkit inspired by the Haiku Interface Kit"
    HOMEPAGE_URL "https://github.com/dirkjink/NewGUI"
    LANGUAGES CXX)

# Compatibility (ADR-142): while the major version is 0, every minor version
# may break the API and the ABI, so the soname and the installed package
# configuration name the minor version; from 1.0 the major version alone.
if(PROJECT_VERSION_MAJOR EQUAL 0)
    set(LIBNGUI_SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
    set(LIBNGUI_COMPATIBILITY SameMinorVersion)
else()
    set(LIBNGUI_SOVERSION ${PROJECT_VERSION_MAJOR})
    set(LIBNGUI_COMPATIBILITY SameMajorVersion)
endif()

# Objective-C++ for the Cocoa parts of the SDL3 platform and their tests.
if(APPLE)
    enable_language(OBJCXX)
endif()

# Tests are on by default only when this package is the top-level project.
# A workspace (superbuild) switches them on explicitly; an application
# pulling libngui in via add_subdirectory/FetchContent does not.
if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
option(LIBNGUI_BUILD_TESTS "Build libngui's unit, fuzz-regression and functional tests"
    ${PROJECT_IS_TOP_LEVEL})
# For applications that include NewGUI with add_subdirectory() and test their
# windows with it, without building NewGUI's own tests. NewGUI's tests build
# the test kit anyway, so it is off by default: with BUILD_TESTING=OFF (CodeQL,
# the benchmarks) nothing needs GoogleTest. A program that drives windows
# without GoogleTest, as the benchmarks (ngui_bench) do, turns off
# LIBNGUI_BUILD_TESTKIT_MAIN and needs only libpng.
option(LIBNGUI_BUILD_TESTKIT "Build the test kit (ngui::testkit, ngui::testkit_main)" OFF)
option(LIBNGUI_BUILD_TESTKIT_MAIN
    "With LIBNGUI_BUILD_TESTKIT, also ngui::testkit_main (needs GoogleTest)" ON)
option(LIBNGUI_BUILD_API_DOCS "Add the target libngui_api_docs (requires Doxygen)" OFF)
option(LIBNGUI_FUZZING "Build the fuzz targets as libFuzzer executables (Clang)" OFF)
option(LIBNGUI_WITH_SKIA "Build with Skia (vcpkg feature skia)" OFF)
option(LIBNGUI_WITH_BLEND2D "Build with Blend2D (vcpkg feature blend2d)" OFF)
option(LIBNGUI_WITH_SDL3 "Build the SDL3 platform (vcpkg feature sdl3)" OFF)
option(LIBNGUI_WITH_TEXT "Build the text subsystem (vcpkg feature text)" OFF)
option(LIBNGUI_WITH_SVG "Build the vector icon renderer (vcpkg feature svg)" OFF)
# Off on macOS for now: Apple's ld -r leaves two of SDL's symbols global
# there (ADR-120, implementation status). Remove the exception once
# cmake/NguiHideSdl.cmake hides all of them.
if(APPLE)
    set(libngui_hide_sdl_default OFF)
else()
    set(libngui_hide_sdl_default ON)
endif()
option(LIBNGUI_HIDE_SDL "Hide SDL from applications using ngui::sdl3 (static SDL, GCC, Clang)"
    ${libngui_hide_sdl_default})
option(LIBNGUI_WITH_ACCESSKIT "Screen readers through AccessKit (vcpkg feature accessibility)" OFF)

# Minimum compilers (CONVENTION.md, section N1). Clang 17 and 18 do get
# C++23, but not std::expected from libstdc++, so they fail later with less
# helpful errors.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
    message(FATAL_ERROR "NewGUI requires GCC 13 or newer")
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19)
    message(FATAL_ERROR "NewGUI requires Clang 19 or newer")
endif()
ngui_vcpkg_features_check()
if(LIBNGUI_WITH_ACCESSKIT AND NOT LIBNGUI_WITH_SDL3)
    message(FATAL_ERROR "LIBNGUI_WITH_ACCESSKIT needs LIBNGUI_WITH_SDL3")
endif()
if(LIBNGUI_FUZZING AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "LIBNGUI_FUZZING requires Clang (libFuzzer); use the preset fuzz with CXX=clang++")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(GenerateExportHeader)
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(NguiCompilerOptions)

# The libraries that are built, in the order they are defined; installed and
# exported together (section "Installation" below).
set(libngui_installed_targets)

# --- Core library ---------------------------------------------------------------
# Target name keeps the lib prefix (unique in a workspace), the file name and
# the exported name drop it: libngui.a, imported as ngui::ngui.
configure_file(libngui/version.hpp.in "${PROJECT_BINARY_DIR}/libngui/version.hpp" @ONLY)

# The system icons NewGUI shows itself, Haiku's (data/icons/haiku/svg/),
# embedded as generated sources; drawn by the vector icon renderer
# (ngui::svg). The list matches system_icons in gfx/icon_utils.cpp and
# gfx/private/embedded_icons.hpp.
set(libngui_embedded_icons)
foreach(icon IN ITEMS
        "Alert_Info|alert_info"
        "Alert_Idea|alert_idea"
        "Alert_Warning|alert_warning"
        "Alert_Stop|alert_stop"
        "Notify_Notice|notify_notice"
        "Notify_Achtung|notify_achtung"
        "Notify_Danger|notify_danger")
    string(REPLACE "|" ";" parts "${icon}")
    list(GET parts 0 file)
    list(GET parts 1 symbol)
    set(input "${PROJECT_SOURCE_DIR}/data/icons/haiku/svg/${file}.svg")
    set(output "${PROJECT_BINARY_DIR}/icons/${file}.cpp")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
            -DNAMESPACE=ngui::gfx::details "-DSYMBOL=${symbol}"
            -DHEADER=libngui/gfx/private/embedded_icons.hpp
            -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        COMMENT "Embedding ${file}.svg"
        VERBATIM)
    list(APPEND libngui_embedded_icons "${output}")
endforeach()

add_library(libngui)
add_library(ngui::ngui ALIAS libngui)
set_target_properties(libngui PROPERTIES
    OUTPUT_NAME ngui
    EXPORT_NAME ngui
    # Debug and Release installed into one prefix (multi-config) must not
    # overwrite each other: libnguid.a next to libngui.a.
    DEBUG_POSTFIX d
    VERSION ${PROJECT_VERSION}
    SOVERSION ${LIBNGUI_SOVERSION}
    # Look plugins link libngui statically (specification 18.6), so it is
    # position independent; they are loaded with dlopen() (CMAKE_DL_LIBS).
    POSITION_INDEPENDENT_CODE ON
    # Only what is marked LIBNGUI_EXPORT leaves a shared library, on Linux and
    # macOS as with a Windows DLL: a missing mark shows on every platform,
    # not only in the Windows build (ADR-131).
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
# LIBNGUI_EXPORT in <libngui/export.hpp>; static builds define
# LIBNGUI_STATIC_DEFINE for everyone who links them, the macro is then empty.
generate_export_header(libngui
    BASE_NAME libngui
    EXPORT_FILE_NAME "${PROJECT_BINARY_DIR}/libngui/export.hpp")

# All file sets are created here, in the package root, with explicit base
# dirs, so that the headers install with their <libngui/...> prefix.
target_sources(libngui
    PRIVATE
        ${libngui_embedded_icons}
        libngui/layout/abstract_layout.cpp
        libngui/layout/abstract_layout_item.cpp
        libngui/widgets/abstract_spinner.cpp
        libngui/widgets/abstract_spinner_parts.cpp
        libngui/accessibility/accessibility.cpp
        libngui/widgets/alert.cpp
        libngui/application.cpp
        libngui/gfx/bitmap.cpp
        libngui/widgets/group_box.cpp
        libngui/widgets/button.cpp
        libngui/layout/card_layout.cpp
        libngui/widgets/channel_control.cpp
        libngui/widgets/channel_slider.cpp
        libngui/widgets/check_box.cpp
        libngui/clipboard.cpp
        libngui/clock.cpp
        libngui/widgets/color_control.cpp
        libngui/gfx/color_conversion.cpp
        libngui/widgets/color_well.cpp
        libngui/widgets/column_list_view.cpp
        libngui/widgets/column_list_view_accessibility.cpp
        libngui/widgets/column_list_view_layout.cpp
        libngui/widgets/column_list_view_tree.cpp
        libngui/widgets/column_list_view_views.cpp
        libngui/widgets/column_types.cpp
        libngui/widgets/control.cpp
        libngui/widgets/control_icon.cpp
        libngui/look/control_look.cpp
        libngui/cursor.cpp
        libngui/widgets/decimal_spinner.cpp
        libngui/drag_data.cpp
        libngui/environment.cpp
        libngui/error.cpp
        libngui/widgets/file_panel.cpp
        libngui/text/font.cpp
        libngui/frame_trace.cpp
        libngui/layout/grid_layout.cpp
        libngui/layout/group_layout.cpp
        libngui/handler.cpp
        libngui/look/hsl.cpp
        libngui/gfx/icon_utils.cpp
        libngui/invoker.cpp
        libngui/layout/layout.cpp
        libngui/layout/layout_context.cpp
        libngui/layout/layout_item.cpp
        libngui/layout/layout_utils.cpp
        libngui/layout/layout_views.cpp
        libngui/widgets/list_item.cpp
        libngui/widgets/list_view.cpp
        libngui/widgets/list_view_scripting.cpp
        libngui/widgets/list_view_selection.cpp
        libngui/locker.cpp
        libngui/look/look_plugins.cpp
        libngui/look/look_registry.cpp
        libngui/looper.cpp
        libngui/looper_port.cpp
        libngui/widgets/menu.cpp
        libngui/widgets/menu_bar.cpp
        libngui/widgets/menu_field.cpp
        libngui/widgets/menu_field_bar.cpp
        libngui/widgets/menu_frame.cpp
        libngui/widgets/menu_item.cpp
        libngui/widgets/menu_layout.cpp
        libngui/widgets/menu_symbols.cpp
        libngui/widgets/menu_tracker.cpp
        libngui/message.cpp
        libngui/message_filter.cpp
        libngui/message_flatten.cpp
        libngui/message_runner.cpp
        libngui/message_text.cpp
        libngui/messenger.cpp
        libngui/mime_table.cpp
        libngui/mime_type.cpp
        libngui/notification.cpp
        libngui/widgets/option_control.cpp
        libngui/widgets/option_pop_up.cpp
        libngui/widgets/outline_list_view.cpp
        libngui/look/palette.cpp
        libngui/gfx/picture.cpp
        libngui/widgets/picture_button.cpp
        libngui/gfx/polygon.cpp
        libngui/widgets/pop_up_menu.cpp
        libngui/print/print_job.cpp
        libngui/print/print_panels.cpp
        libngui/process_info.cpp
        libngui/property_info.cpp
        libngui/widgets/radio_button.cpp
        libngui/widgets/scroll_bar.cpp
        libngui/widgets/scroll_view.cpp
        libngui/widgets/separator.cpp
        libngui/gfx/shape.cpp
        libngui/widgets/slider.cpp
        libngui/layout/space_layout_item.cpp
        libngui/widgets/spinner.cpp
        libngui/layout/split_layout.cpp
        libngui/layout/split_view.cpp
        libngui/widgets/status_bar.cpp
        libngui/widgets/string_item.cpp
        libngui/widgets/label.cpp
        libngui/widgets/switch.cpp
        libngui/widgets/tab_view.cpp
        libngui/widgets/text_field.cpp
        libngui/widgets/text_input.cpp
        libngui/text/text_layout.cpp
        libngui/widgets/text_style_buffer.cpp
        libngui/text/text_system.cpp
        libngui/widgets/text_view.cpp
        libngui/widgets/text_view_accessibility.cpp
        libngui/widgets/text_view_editing.cpp
        libngui/widgets/text_view_keys.cpp
        libngui/widgets/text_view_mouse.cpp
        libngui/widgets/text_view_navigation.cpp
        libngui/widgets/text_view_run_array.cpp
        libngui/widgets/text_view_settings.cpp
        libngui/widgets/tool_tip.cpp
        libngui/text/truncate_string.cpp
        libngui/layout/two_dimensional_layout.cpp
        libngui/version.cpp
        libngui/view.cpp
        libngui/view_drawing.cpp
        libngui/view_geometry.cpp
        libngui/view_layout.cpp
        libngui/view_scripting.cpp
        libngui/layout/view_layout_item.cpp
        libngui/window.cpp
        libngui/window_accessibility.cpp
        libngui/window_drag.cpp
        libngui/window_frame.cpp
        libngui/window_frame_mouse.cpp
        libngui/window_geometry.cpp
        libngui/window_keyboard.cpp
        libngui/window_mouse.cpp
        libngui/window_popup.cpp
        libngui/window_registry.cpp
        libngui/window_scripting.cpp
        libngui/window_surface.cpp
        libngui/look/window_decorator.cpp
        libngui/compat/compat_view.cpp
        libngui/compat/point.cpp
        libngui/compat/rect.cpp
        libngui/look/decorator.cpp
        libngui/gfx/extension/backend.cpp
        libngui/gfx/backend_registry.cpp
        libngui/gfx/canvas.cpp
        libngui/gfx/display_list.cpp
        libngui/gfx/display_list_builder.cpp
        libngui/gfx/dump.cpp
        libngui/gfx/dump_backend.cpp
        libngui/gfx/image_registry.cpp
        libngui/gfx/linear_gradient.cpp
        libngui/gfx/path.cpp
        libngui/gfx/png_writer.cpp
        libngui/gfx/rrect.cpp
        libngui/gfx/region.cpp
        libngui/gfx/region_support.cpp
        libngui/gfx/svg_export_backend.cpp
        libngui/layout/collapsing_layouter.cpp
        libngui/layout/complex_layouter.cpp
        libngui/layout/layout_optimizer.cpp
        libngui/layout/layouter.cpp
        libngui/layout/one_element_layouter.cpp
        libngui/layout/simple_layouter.cpp
        libngui/locale/catalog.cpp
        libngui/locale/formats.cpp
        libngui/locale/languages.cpp
        libngui/locale/locale_roster.cpp
        libngui/locale/number_grouping.cpp
        libngui/locale/plural_forms.cpp
        libngui/look/be/be_control_look.cpp
        libngui/look/be/be_control_look_button.cpp
        libngui/look/be/be_control_look_menu.cpp
        libngui/look/be/be_control_look_scroll_bar.cpp
        libngui/look/be/be_control_look_slider.cpp
        libngui/look/be/be_control_look_tab.cpp
        libngui/look/be/be_decorator.cpp
        libngui/look/be/be_look.cpp
        libngui/look/flat/flat_control_look.cpp
        libngui/look/flat/flat_control_look_button.cpp
        libngui/look/flat/flat_control_look_menu.cpp
        libngui/look/flat/flat_control_look_scroll_bar.cpp
        libngui/look/flat/flat_control_look_slider.cpp
        libngui/look/flat/flat_control_look_tab.cpp
        libngui/look/flat/flat_decorator.cpp
        libngui/look/flat/flat_look.cpp
        libngui/look/haiku/haiku_control_look.cpp
        libngui/look/haiku/haiku_control_look_button.cpp
        libngui/look/haiku/haiku_control_look_menu.cpp
        libngui/look/haiku/haiku_control_look_scroll_bar.cpp
        libngui/look/haiku/haiku_control_look_shapes.cpp
        libngui/look/haiku/haiku_control_look_slider.cpp
        libngui/look/haiku/haiku_control_look_tab.cpp
        libngui/look/haiku/haiku_decorator.cpp
        libngui/look/haiku/haiku_look.cpp
        libngui/platform/cpu_presenter.cpp
        libngui/platform/extension/platform.cpp
        libngui/platform/headless_platform.cpp
        libngui/platform/platform_registry.cpp
        libngui/remote/recorder.cpp
        libngui/remote/recording.cpp
        libngui/remote/details/hey.cpp
        libngui/remote/local_socket.cpp
        libngui/remote/remote_control.cpp
    # The public API and its public-facing details (details/). Base dir is
    # the package root, so the include path is <libngui/...> in the build
    # tree and after installation.
    PUBLIC FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        libngui/layout/abstract_layout.hpp
        libngui/layout/abstract_layout_item.hpp
        libngui/widgets/abstract_spinner.hpp
        libngui/accessibility/accessibility.hpp
        libngui/widgets/alert.hpp
        libngui/app_defs.hpp
        libngui/application.hpp
        libngui/autolock.hpp
        libngui/look/be_look.hpp
        libngui/gfx/bitmap.hpp
        libngui/widgets/group_box.hpp
        libngui/widgets/button.hpp
        libngui/layout/card_layout.hpp
        libngui/layout/card_view.hpp
        libngui/locale/catalog.hpp
        libngui/widgets/channel_control.hpp
        libngui/widgets/channel_slider.hpp
        libngui/widgets/check_box.hpp
        libngui/clipboard.hpp
        libngui/clock.hpp
        libngui/widgets/color_control.hpp
        libngui/widgets/color_well.hpp
        libngui/widgets/column_list_view.hpp
        libngui/widgets/column_types.hpp
        libngui/widgets/control.hpp
        libngui/look/control_look.hpp
        libngui/cursor.hpp
        libngui/locale/date_format.hpp
        libngui/widgets/decimal_spinner.hpp
        libngui/error.hpp
        libngui/widgets/file_panel.hpp
        libngui/flags.hpp
        libngui/look/flat_look.hpp
        libngui/text/font.hpp
        libngui/layout/grid_layout.hpp
        libngui/layout/grid_view.hpp
        libngui/layout/group_layout.hpp
        libngui/layout/group_view.hpp
        libngui/look/haiku_look.hpp
        libngui/handler.hpp
        libngui/gfx/icon_utils.hpp
        libngui/interface_defs.hpp
        libngui/invoker.hpp
        libngui/layout/layout.hpp
        libngui/layout/layout_builder.hpp
        libngui/layout/layout_context.hpp
        libngui/layout/layout_item.hpp
        libngui/layout/layout_utils.hpp
        libngui/widgets/list_item.hpp
        libngui/widgets/list_view.hpp
        libngui/locale/locale_roster.hpp
        libngui/locker.hpp
        libngui/look/extension/look_plugin.hpp
        libngui/look/look_registry.hpp
        libngui/looper.hpp
        libngui/look/material.hpp
        libngui/widgets/menu.hpp
        libngui/widgets/menu_bar.hpp
        libngui/widgets/menu_field.hpp
        libngui/widgets/menu_item.hpp
        libngui/message.hpp
        libngui/message_filter.hpp
        libngui/message_runner.hpp
        libngui/messenger.hpp
        libngui/mime_type.hpp
        libngui/notification.hpp
        libngui/locale/number_format.hpp
        libngui/widgets/option_control.hpp
        libngui/widgets/option_pop_up.hpp
        libngui/widgets/outline_list_view.hpp
        libngui/look/palette.hpp
        libngui/gfx/picture.hpp
        libngui/widgets/picture_button.hpp
        libngui/gfx/polygon.hpp
        libngui/widgets/pop_up_menu.hpp
        libngui/print/print_job.hpp
        libngui/property_info.hpp
        libngui/widgets/radio_button.hpp
        libngui/widgets/range.hpp
        libngui/remote/recording.hpp
        libngui/remote/remote_control.hpp
        libngui/widgets/scroll_bar.hpp
        libngui/widgets/scroll_view.hpp
        libngui/widgets/separator_item.hpp
        libngui/widgets/separator.hpp
        libngui/gfx/shape.hpp
        libngui/widgets/slider.hpp
        libngui/layout/space_layout_item.hpp
        libngui/widgets/spinner.hpp
        libngui/layout/split_view.hpp
        libngui/standard_cursor.hpp
        libngui/widgets/status_bar.hpp
        libngui/widgets/string_item.hpp
        libngui/widgets/label.hpp
        libngui/widgets/switch.hpp
        libngui/widgets/tab_view.hpp
        libngui/widgets/text_field.hpp
        libngui/text/text_layout.hpp
        libngui/text/text_system.hpp
        libngui/widgets/text_view.hpp
        libngui/widgets/tool_tip.hpp
        libngui/layout/two_dimensional_layout.hpp
        libngui/text/unicode_block.hpp
        libngui/view.hpp
        libngui/window.hpp
        libngui/look/window_decorator.hpp
        libngui/remote/details/hey.hpp
        libngui/gfx/extension/backend.hpp
        libngui/gfx/backend_registry.hpp
        libngui/gfx/canvas.hpp
        libngui/gfx/color.hpp
        libngui/gfx/display_list.hpp
        libngui/gfx/dump.hpp
        libngui/gfx/dump_backend.hpp
        libngui/gfx/export_backend.hpp
        libngui/gfx/glyph_run.hpp
        libngui/gfx/image_registry.hpp
        libngui/gfx/insets.hpp
        libngui/gfx/int_rect.hpp
        libngui/gfx/line.hpp
        libngui/gfx/linear_gradient.hpp
        libngui/gfx/extension/native_window.hpp
        libngui/gfx/paint.hpp
        libngui/gfx/path.hpp
        libngui/gfx/point.hpp
        libngui/gfx/rrect.hpp
        libngui/gfx/rect.hpp
        libngui/gfx/region.hpp
        libngui/gfx/size.hpp
        libngui/gfx/svg_export_backend.hpp
        libngui/platform/cpu_presenter.hpp
        libngui/platform/headless_platform.hpp
        libngui/platform/extension/platform.hpp
        libngui/platform/platform_registry.hpp
    # Generated headers need their own file set: base dirs of one file set
    # must not nest, and the binary dir usually sits below the source dir.
    PUBLIC FILE_SET generated TYPE HEADERS
    BASE_DIRS "${PROJECT_BINARY_DIR}"
    FILES
        "${PROJECT_BINARY_DIR}/libngui/export.hpp"
        "${PROJECT_BINARY_DIR}/libngui/version.hpp"
    # Internal headers (private/): usable while building, never installed.
    # The other libraries of this package and the unit tests include them
    # through the base dir of the public file set.
    PRIVATE FILE_SET private TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        libngui/widgets/private/abstract_spinner_parts.hpp
        libngui/private/application_private.hpp
        libngui/look/private/brightness.hpp
        libngui/private/byte_view.hpp
        libngui/gfx/private/color_conversion.hpp
        libngui/widgets/private/column_list_view_private.hpp
        libngui/widgets/private/control_icon.hpp
        libngui/private/current_event.hpp
        libngui/private/cursor_state.hpp
        libngui/private/drag_data.hpp
        libngui/text/private/embedded_fonts.hpp
        libngui/gfx/private/embedded_icons.hpp
        libngui/private/environment.hpp
        libngui/widgets/private/field_layout_item.hpp
        libngui/text/private/font_text_system_font.hpp
        libngui/private/frame_trace.hpp
        libngui/private/function_symbol.hpp
        libngui/text/private/harfbuzz_holders.hpp
        libngui/look/private/hsl.hpp
        libngui/widgets/private/label_layout_item.hpp
        libngui/private/library_symbols.hpp
        libngui/private/looper_port.hpp
        libngui/widgets/private/menu_field_bar.hpp
        libngui/widgets/private/menu_private.hpp
        libngui/widgets/private/menu_symbols.hpp
        libngui/widgets/private/menu_tracker.hpp
        libngui/private/message_fields.hpp
        libngui/private/mime_table.hpp
        libngui/private/platform_event.hpp
        libngui/print/private/print_panels.hpp
        libngui/private/process_info.hpp
        libngui/private/read_file.hpp
        libngui/remote/private/remote_source.hpp
        libngui/private/screen_frame.hpp
        libngui/private/scripting_support.hpp
        libngui/layout/private/split_layout.hpp
        libngui/widgets/private/text_input.hpp
        libngui/widgets/private/text_style_buffer.hpp
        libngui/widgets/private/text_undo_buffer.hpp
        libngui/widgets/private/text_view_internal.hpp
        libngui/widgets/private/tool_tip_popup.hpp
        libngui/text/private/truncate_string.hpp
        libngui/private/utf8_path.hpp
        libngui/private/utf8_text.hpp
        libngui/private/wide_text.hpp
        libngui/layout/private/view_layout_item.hpp
        libngui/private/view_private.hpp
        libngui/private/view_text.hpp
        libngui/private/widget_window_access.hpp
        libngui/private/window_drop.hpp
        libngui/private/window_frame_mouse.hpp
        libngui/private/window_internal.hpp
        libngui/private/window_list.hpp
        libngui/private/window_pictures.hpp
        libngui/private/window_popups.hpp
        libngui/private/window_shortcuts.hpp
        libngui/compat/private/bitmap.hpp
        libngui/compat/private/compat_view.hpp
        libngui/compat/private/control_look.hpp
        libngui/compat/private/font.hpp
        libngui/compat/private/gradient.hpp
        libngui/compat/private/interface_defs.hpp
        libngui/compat/private/layout_utils.hpp
        libngui/compat/private/point.hpp
        libngui/compat/private/rect.hpp
        libngui/compat/private/region.hpp
        libngui/compat/private/shape.hpp
        libngui/compat/private/size.hpp
        libngui/compat/private/string.hpp
        libngui/look/private/decorator.hpp
        libngui/look/private/drawing_engine.hpp
        libngui/gfx/private/display_list_builder.hpp
        libngui/gfx/private/dump_number.hpp
        libngui/gfx/private/png_writer.hpp
        libngui/gfx/private/axis_line.hpp
        libngui/gfx/private/region_support.hpp
        libngui/layout/private/collapsing_layouter.hpp
        libngui/layout/private/complex_layouter.hpp
        libngui/layout/private/layout_optimizer.hpp
        libngui/layout/private/layouter.hpp
        libngui/layout/private/one_element_layouter.hpp
        libngui/layout/private/simple_layouter.hpp
        libngui/locale/private/languages.hpp
        libngui/locale/private/number_grouping.hpp
        libngui/locale/private/plural_forms.hpp
        libngui/look/private/ported_look.hpp
        libngui/look/be/private/be_control_look.hpp
        libngui/look/be/private/be_decorator.hpp
        libngui/look/flat/private/flat_control_look.hpp
        libngui/look/flat/private/flat_control_look_constants.hpp
        libngui/look/flat/private/flat_decorator.hpp
        libngui/look/haiku/private/haiku_control_look.hpp
        libngui/look/haiku/private/haiku_control_look_constants.hpp
        libngui/look/haiku/private/haiku_decorator.hpp
        libngui/platform/sdl3/private/accesskit.hpp
        libngui/platform/sdl3/private/accesskit_bridge.hpp
        libngui/platform/sdl3/private/accesskit_tree.hpp
        libngui/platform/sdl3/private/cocoa_drag_drop.hpp
        libngui/platform/sdl3/private/cocoa_input_shape.hpp
        libngui/platform/sdl3/private/cocoa_materials.hpp
        libngui/platform/sdl3/private/cocoa_menu_bar.hpp
        libngui/platform/sdl3/private/cocoa_notifications.hpp
        libngui/platform/sdl3/private/dbus.hpp
        libngui/platform/sdl3/private/dbus_notifications.hpp
        libngui/platform/sdl3/private/drop_payload.hpp
        libngui/platform/sdl3/private/frame_hit.hpp
        libngui/platform/sdl3/private/linux_input_shape.hpp
        libngui/platform/sdl3/private/ole_drag_drop.hpp
        libngui/platform/sdl3/private/sdl_events.hpp
        libngui/platform/sdl3/private/sdl_gpu.hpp
        libngui/platform/sdl3/private/sdl_native_window.hpp
        libngui/platform/sdl3/private/sdl_platform_state.hpp
        libngui/platform/sdl3/private/sdl_window.hpp
        libngui/platform/sdl3/private/sdl_window_state.hpp
        libngui/platform/sdl3/private/system_accent.hpp
        libngui/platform/sdl3/private/system_drag_drop.hpp
        libngui/platform/sdl3/private/system_notifications.hpp
        libngui/platform/sdl3/private/win_accent.hpp
        libngui/platform/sdl3/private/win_notifications.hpp
        libngui/platform/sdl3/private/window_input_shape.hpp
        libngui/platform/sdl3/private/window_stacking.hpp
        libngui/platform/sdl3/private/x11_drag_drop.hpp
        libngui/platform/sdl3/private/x11_drag_drop_state.hpp
        libngui/print/private/system_printers.hpp
        libngui/remote/private/recorder.hpp
        libngui/remote/private/local_socket.hpp
        libngui/remote/private/remote_server.hpp
        libngui/svg/private/icon_gamma.hpp
        libngui/test/private/report.hpp)
ngui_configure_target(libngui)
if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(libngui PUBLIC LIBNGUI_STATIC_DEFINE)
endif()
target_link_libraries(libngui PRIVATE ${CMAKE_DL_LIBS})
# remote control over AF_UNIX sockets (Winsock); its token from the
# system's random source (bcrypt), its file for the user only (advapi32)
if(WIN32)
    target_link_libraries(libngui PRIVATE ws2_32 bcrypt advapi32)
endif()
list(APPEND libngui_installed_targets libngui)

# libngui_add_library(<name> <export name> [EXPORT_HEADER <file name>]
#                     SOURCES ... HEADERS ...): one of the optional libraries
# next to the core, linked PUBLIC to ngui::ngui: target libngui_<name>, file
# libngui_<name>, imported as ngui::<export name>. With EXPORT_HEADER its
# macro NGUI_<NAME>_EXPORT is in <libngui/<file name>>, as LIBNGUI_EXPORT for
# the core; without it the library is always static (a library with main()
# cannot be a DLL).
function(libngui_add_library name export_name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "EXPORT_HEADER" "SOURCES;HEADERS")
    if(arg_EXPORT_HEADER)
        add_library(libngui_${name})
    else()
        add_library(libngui_${name} STATIC)
    endif()
    add_library(ngui::${export_name} ALIAS libngui_${name})
    set_target_properties(libngui_${name} PROPERTIES
        OUTPUT_NAME ngui_${name}
        EXPORT_NAME ${export_name}
        DEBUG_POSTFIX d
        VERSION ${PROJECT_VERSION}
        SOVERSION ${LIBNGUI_SOVERSION}
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    target_sources(libngui_${name}
        PRIVATE ${arg_SOURCES}
        PUBLIC FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}"
        FILES ${arg_HEADERS})
    if(arg_EXPORT_HEADER)
        string(TOUPPER "${name}" upperName)
        set(exportHeader "${PROJECT_BINARY_DIR}/libngui/${arg_EXPORT_HEADER}")
        generate_export_header(libngui_${name}
            BASE_NAME libngui_${name}
            EXPORT_FILE_NAME "${exportHeader}")
        target_sources(libngui_${name}
            PUBLIC FILE_SET generated TYPE HEADERS
            BASE_DIRS "${PROJECT_BINARY_DIR}"
            FILES "${exportHeader}")
        get_target_property(type libngui_${name} TYPE)
        if(type STREQUAL "STATIC_LIBRARY")
            target_compile_definitions(libngui_${name} PUBLIC LIBNGUI_${upperName}_STATIC_DEFINE)
        endif()
    endif()
    target_link_libraries(libngui_${name} PUBLIC ngui::ngui)
    ngui_configure_target(libngui_${name})
endfunction()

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
        set(output "${PROJECT_BINARY_DIR}/fonts/${file}.cpp")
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
    libngui_add_library(text text EXPORT_HEADER export_text.hpp
        SOURCES
            libngui/text/core_text_source.cpp
            libngui/text/directwrite_source.cpp
            libngui/text/font_source.cpp
            libngui/text/font_text_system.cpp
            libngui/text/font_text_system_shaping.cpp
            libngui/text/fontconfig_source.cpp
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
        # the system's fonts (DirectWriteSource.cpp)
        target_link_libraries(libngui_text PRIVATE dwrite)
    elseif(APPLE)
        # the system's fonts (CoreTextSource.cpp)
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

# --- SDL3 platform ------------------------------------------------------------------
# The SDL3 platform, its own library: SDL headers appear in its
# sources only. libngui_sdl3_exposed is the platform as compiled, beside a
# static SDL whose functions anyone linked with it can call; NewGUI's tests
# of the platform use it. Applications get ngui::sdl3 (below).
if(LIBNGUI_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(libngui_sdl3_exposed STATIC)
    target_sources(libngui_sdl3_exposed
        PRIVATE
            libngui/platform/sdl3/sdl_events.cpp
            libngui/platform/sdl3/sdl_gpu.cpp
            libngui/platform/sdl3/sdl_native_window.cpp
            libngui/platform/sdl3/sdl_platform.cpp
            libngui/platform/sdl3/sdl_platform_services.cpp
            libngui/platform/sdl3/sdl_window.cpp
        PUBLIC FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}"
        FILES
            libngui/platform/sdl_platform.hpp)
    target_link_libraries(libngui_sdl3_exposed
        PUBLIC
            ngui::ngui
        PRIVATE
            SDL3::SDL3)
    # Drag & drop with other programs on Windows (OLE) and the
    # system's notifications there (Shell_NotifyIcon), its accent
    # color (the registry) and the windows' Z order
    # (BWindow::SendBehind(); SetWindowPos); where transparent windows take
    # the mouse is SDL's shape there.
    if(WIN32)
        target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/ole_drag_drop.cpp
            libngui/platform/sdl3/win_notifications.cpp libngui/platform/sdl3/win_accent.cpp
            libngui/platform/sdl3/win_stacking.cpp libngui/platform/sdl3/null_input_shape.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE ole32 shell32 uuid)
    endif()
    # ... and on X11 (XDND, and the windows' order); Xlib's headers only,
    # the library comes with dlopen() as SDL loads it. Without the headers
    # neither (system_drag_drop.hpp, window_stacking.hpp).
    if(UNIX AND NOT APPLE)
        find_path(LIBNGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
        if(LIBNGUI_XLIB_INCLUDE_DIR)
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/x11_drag_drop.cpp
                libngui/platform/sdl3/x11_drag_source.cpp
                libngui/platform/sdl3/x11_drop_target.cpp)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE "${LIBNGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE LIBNGUI_WITH_X11_DND=1)
            target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        else()
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/null_drag_drop.cpp
                libngui/platform/sdl3/null_stacking.cpp)
        endif()
    endif()
    # ... and where transparent windows take the mouse (18.16) under Wayland
    # and X11: the headers of libwayland-client and of the X Shape extension
    # only, the libraries come with dlopen() as SDL loads them. Without the
    # headers linux_input_shape.cpp leaves the windows taking the mouse
    # everywhere (window_input_shape.hpp).
    if(UNIX AND NOT APPLE)
        find_path(LIBNGUI_WAYLAND_INCLUDE_DIR wayland-client-core.h)
        find_path(LIBNGUI_XSHAPE_INCLUDE_DIR X11/extensions/shape.h)
        target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/linux_input_shape.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        if(LIBNGUI_WAYLAND_INCLUDE_DIR)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "${LIBNGUI_WAYLAND_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE
                LIBNGUI_WITH_WAYLAND_INPUT_SHAPE=1)
        endif()
        if(LIBNGUI_XSHAPE_INCLUDE_DIR AND LIBNGUI_XLIB_INCLUDE_DIR)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "${LIBNGUI_XSHAPE_INCLUDE_DIR}" "${LIBNGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE LIBNGUI_WITH_X11_INPUT_SHAPE=1)
        endif()
    endif()
    # The desktop's notifications on Linux and its accent color
    # (through the portal): D-Bus's headers only, the system's
    # libdbus comes with dlopen() as SDL loads it. Without the headers
    # neither (system_notifications.hpp, system_accent.hpp).
    if(UNIX AND NOT APPLE)
        find_package(DBus1 CONFIG QUIET)
        if(TARGET dbus-1)
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/dbus.cpp
                libngui/platform/sdl3/dbus_notifications.cpp libngui/platform/sdl3/dbus_accent.cpp)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "$<TARGET_PROPERTY:dbus-1,INTERFACE_INCLUDE_DIRECTORIES>")
            target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        else()
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/null_notifications.cpp
                libngui/platform/sdl3/null_accent.cpp)
        endif()
    endif()
    # The stand-ins above are chosen where a header is missing, which no CI
    # job lacks: compiled here where they are not, so that they keep up with
    # their interfaces. No program links them.
    if(UNIX AND NOT APPLE AND BUILD_TESTING)
        add_library(libngui_sdl3_stand_ins OBJECT
            libngui/platform/sdl3/null_accent.cpp
            libngui/platform/sdl3/null_drag_drop.cpp
            libngui/platform/sdl3/null_input_shape.cpp
            libngui/platform/sdl3/null_notifications.cpp
            libngui/platform/sdl3/null_stacking.cpp)
        target_link_libraries(libngui_sdl3_stand_ins PRIVATE ngui::ngui)
        # SDL's headers alone: only libngui_sdl3_exposed links SDL (ADR-072)
        target_include_directories(libngui_sdl3_stand_ins SYSTEM PRIVATE
            "$<TARGET_PROPERTY:SDL3::SDL3,INTERFACE_INCLUDE_DIRECTORIES>")
        ngui_configure_target(libngui_sdl3_stand_ins)
    endif()
    # The application's menu bar, drag & drop with other programs, the
    # notifications, the accent color, the windows' order
    # (Window::send_behind()) and where
    # transparent windows take the mouse (18.16) and the materials behind
    # them (18.20) on macOS; Objective-C++.
    if(APPLE)
        set(libngui_cocoa_sources libngui/platform/sdl3/cocoa_drag_drop.mm
            libngui/platform/sdl3/cocoa_menu_bar.mm libngui/platform/sdl3/cocoa_notifications.mm
            libngui/platform/sdl3/cocoa_accent.mm libngui/platform/sdl3/cocoa_stacking.mm
            libngui/platform/sdl3/cocoa_input_shape.mm libngui/platform/sdl3/cocoa_materials.mm)
        target_sources(libngui_sdl3_exposed PRIVATE ${libngui_cocoa_sources})
        set_source_files_properties(${libngui_cocoa_sources} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(libngui_sdl3_exposed PRIVATE "-framework AppKit"
            "-framework UniformTypeIdentifiers" "-framework UserNotifications")
    endif()
    # Screen readers through AccessKit (vcpkg feature
    # accessibility, overlay port vcpkg-ports/accesskit-c).
    if(LIBNGUI_WITH_ACCESSKIT)
        find_package(unofficial-accesskit-c CONFIG REQUIRED)
        target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/accesskit_bridge.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE unofficial::accesskit-c::accesskit)
        target_compile_definitions(libngui_sdl3_exposed PRIVATE LIBNGUI_WITH_ACCESSKIT=1)
    endif()
    ngui_configure_target(libngui_sdl3_exposed)

    # ngui::sdl3 hides SDL from the application (ADR-120): the platform and
    # the parts of the static SDL it needs become one object in which SDL's
    # symbols are local (cmake/NguiHideSdl.cmake). Calling SDL from the
    # application then does not link. Needs a static SDL and ld -r with
    # objcopy (ELF) or Apple's ld; elsewhere, e.g. with MSVC, ngui::sdl3 is
    # libngui_sdl3_exposed.
    set(libngui_hide_sdl OFF)
    if(LIBNGUI_HIDE_SDL AND TARGET SDL3::SDL3-static AND NOT TARGET SDL3::SDL3-shared
            AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
            AND (APPLE OR CMAKE_OBJCOPY))
        set(libngui_hide_sdl ON)
    elseif(LIBNGUI_HIDE_SDL)
        message(STATUS "NewGUI: SDL stays visible to applications (needs a static SDL, "
            "GCC or Clang, and objcopy or Apple's ld)")
    endif()
    if(libngui_hide_sdl)
        set(hidden "${PROJECT_BINARY_DIR}/ngui_sdl3_hidden${CMAKE_CXX_OUTPUT_EXTENSION}")
        add_custom_command(
            OUTPUT "${hidden}"
            COMMAND "${CMAKE_COMMAND}" "-DCXX=${CMAKE_CXX_COMPILER}" "-DNM=${CMAKE_NM}"
                "-DOBJCOPY=${CMAKE_OBJCOPY}" "-DAPPLE=${APPLE}"
                "-DARCHS=${CMAKE_OSX_ARCHITECTURES}"
                "-DPLATFORM=$<TARGET_FILE:libngui_sdl3_exposed>"
                "-DSDL=$<TARGET_FILE:SDL3::SDL3-static>" "-DOUTPUT=${hidden}"
                -P "${PROJECT_SOURCE_DIR}/cmake/NguiHideSdl.cmake"
            DEPENDS libngui_sdl3_exposed "$<TARGET_FILE:SDL3::SDL3-static>"
                "${PROJECT_SOURCE_DIR}/cmake/NguiHideSdl.cmake"
            COMMENT "Hiding SDL in ngui_sdl3"
            VERBATIM)
        add_library(libngui_sdl3 STATIC "${hidden}")
        set_target_properties(libngui_sdl3 PROPERTIES
            LINKER_LANGUAGE CXX
            OUTPUT_NAME ngui_sdl3
            EXPORT_NAME sdl3
            DEBUG_POSTFIX d)
        # The headers of the platform, as libngui_sdl3_exposed has them.
        target_sources(libngui_sdl3
            PUBLIC FILE_SET HEADERS
            BASE_DIRS "${PROJECT_SOURCE_DIR}"
            FILES
            libngui/platform/sdl_platform.hpp)
        # What the platform links besides SDL, and what SDL itself needs
        # (libm, threads, frameworks), but not SDL's headers.
        get_target_property(platformLibraries libngui_sdl3_exposed LINK_LIBRARIES)
        list(FILTER platformLibraries EXCLUDE REGEX "^(SDL3::|ngui::ngui$)")
        get_target_property(sdlLibraries SDL3::SDL3-static INTERFACE_LINK_LIBRARIES)
        get_target_property(sdlOptions SDL3::SDL3-static INTERFACE_LINK_OPTIONS)
        list(FILTER sdlLibraries EXCLUDE REGEX "^SDL3::")
        target_link_libraries(libngui_sdl3
            PUBLIC
                ngui::ngui
            PRIVATE
                ${platformLibraries}
                ${sdlLibraries})
        if(sdlOptions)
            target_link_options(libngui_sdl3 INTERFACE ${sdlOptions})
        endif()
        add_library(ngui::sdl3 ALIAS libngui_sdl3)
        list(APPEND libngui_installed_targets libngui_sdl3)
    else()
        set_target_properties(libngui_sdl3_exposed PROPERTIES
            OUTPUT_NAME ngui_sdl3
            EXPORT_NAME sdl3
            DEBUG_POSTFIX d)
        add_library(ngui::sdl3 ALIAS libngui_sdl3_exposed)
        list(APPEND libngui_installed_targets libngui_sdl3_exposed)
    endif()
endif()

# --- Test kit -----------------------------------------------------------------------
# The test kit (specification 20.5, 21; module M14): offscreen rendering,
# image comparison, snapshots and their reports, for the tests of NewGUI and
# later of applications. Built with the tests, whose vcpkg feature brings
# libpng and GoogleTest, with the fuzz targets, which drive windows with it,
# and for applications and the benchmarks (ngui_bench) with
# LIBNGUI_BUILD_TESTKIT.
if(BUILD_TESTING AND LIBNGUI_BUILD_TESTS)
    set(libngui_tests ON)
else()
    set(libngui_tests OFF)
endif()
if(libngui_tests OR LIBNGUI_BUILD_TESTKIT OR LIBNGUI_FUZZING)
    find_package(PNG REQUIRED)
    libngui_add_library(testkit testkit EXPORT_HEADER export_testkit.hpp
        SOURCES
            libngui/test/driver.cpp
            libngui/test/image.cpp
            libngui/test/image_compare.cpp
            libngui/test/lint.cpp
            libngui/test/render.cpp
            libngui/test/report.cpp
            libngui/test/snapshot.cpp
        HEADERS
            libngui/test/driver.hpp
            libngui/test/image.hpp
            libngui/test/image_compare.hpp
            libngui/test/lint.hpp
            libngui/test/look_calls.hpp
            libngui/test/render.hpp
            libngui/test/snapshot.hpp)
    target_link_libraries(libngui_testkit PRIVATE PNG::PNG)
    list(APPEND libngui_installed_targets libngui_testkit)
endif()
if(libngui_tests OR (LIBNGUI_BUILD_TESTKIT AND LIBNGUI_BUILD_TESTKIT_MAIN))
    # GoogleTest's main plus --update-snapshots.
    find_package(GTest CONFIG REQUIRED)
    libngui_add_library(testkit_main testkit_main
        SOURCES
            libngui/test/gtest_main.cpp
        HEADERS
            libngui/test/gtest.hpp)
    target_link_libraries(libngui_testkit_main PUBLIC ngui::testkit GTest::gtest)
    list(APPEND libngui_installed_targets libngui_testkit_main)
endif()

# --- Unit tests ---------------------------------------------------------------------
# Unit tests (*.test.cpp, *.test.mm next to the code) exercise internals:
# they include private headers. One GoogleTest executable each
# (CONVENTION.md, section N5.1), with the test kit's main; the
# shared helpers come from tests/ (support/, look/, sdl3/). Static
# configurations only, as in the template.
get_target_property(libngui_type libngui TYPE)
if(libngui_tests AND libngui_type STREQUAL "STATIC_LIBRARY")
    set(libngui_unit_tests ON)
    include(GoogleTest)
else()
    set(libngui_unit_tests OFF)
endif()

# Snapshots (specification 20.5): the references are checked in under
# tests/snapshots/, failed comparisons leave their HTML reports in
# LIBNGUI_SNAPSHOT_REPORT_DIR (a CI artifact; the presets put it at the root
# of the build tree, build/<preset>/snapshot-report). As arguments to the
# tests rather than in the environment: gtest_discover_tests keeps only the
# first variable of a list. NGUI_UPDATE_SNAPSHOTS=1 passes through.
set(LIBNGUI_SNAPSHOT_REPORT_DIR "${PROJECT_BINARY_DIR}/snapshot-report" CACHE PATH
    "Where failed snapshot comparisons leave their HTML reports")
set(libngui_snapshot_arguments
    "--snapshot-dir=${PROJECT_SOURCE_DIR}/tests/snapshots"
    "--snapshot-report-dir=${LIBNGUI_SNAPSHOT_REPORT_DIR}")
# A test that hangs fails after five minutes instead of holding the CI job
# until its time limit.
set(libngui_test_timeout 300)
# Under AddressSanitizer: the global state of the system's fontconfig is no
# leak (lsan.supp); without a sanitizer the variable does nothing.
set(libngui_sanitizer_environment
    "LSAN_OPTIONS=suppressions=${PROJECT_SOURCE_DIR}/tests/lsan.supp")

# What the tests of the package get besides the libraries: the directories of
# the test data, and the tools ngui-hey and ngui-replay of the workspace for
# the end-to-end tests (only defined where those packages are built).
function(libngui_test_setup target)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${target}
        PRIVATE
            LIBNGUI_TEST_FONTS_DIR="${PROJECT_SOURCE_DIR}/tests/data/fonts"
            LIBNGUI_BUNDLED_FONTS_DIR="${PROJECT_SOURCE_DIR}/data/fonts"
            LIBNGUI_HAIKU_ICONS_DIR="${PROJECT_SOURCE_DIR}/data/icons/haiku/svg"
            LIBNGUI_TEST_CATALOG="${PROJECT_SOURCE_DIR}/tests/data/catalogs/de.mo"
            "$<$<TARGET_EXISTS:ngui_hey>:LIBNGUI_TEST_HEY=\"$<TARGET_FILE:ngui_hey>\">"
            "$<$<TARGET_EXISTS:ngui_replay>:LIBNGUI_TEST_REPLAY=\"$<TARGET_FILE:ngui_replay>\">")
    # The optional libraries, where they are built.
    foreach(library IN ITEMS text svg skia)
        if(TARGET ngui::${library})
            target_link_libraries(${target} PRIVATE ngui::${library})
        endif()
    endforeach()
    ngui_configure_target(${target})
endfunction()

# libngui_add_unit_test(<source> [LIBRARIES <lib>...] [ENVIRONMENT <var=value>...]
#                       [RESOURCE_LOCK <name>]):
# <source> is relative to the package root.
# libngui/remote/details/hey.test.cpp -> target libngui.remote.details.hey.test
function(libngui_add_unit_test source)
    if(NOT libngui_unit_tests)
        return()
    endif()
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "RESOURCE_LOCK" "LIBRARIES;ENVIRONMENT")
    string(REGEX REPLACE "\\.(cpp|mm)$" "" test_name "${source}")
    string(REPLACE "/" "." test_name "${test_name}")
    add_executable(${test_name} ${source})
    target_link_libraries(${test_name} PRIVATE ngui::ngui ngui::testkit ngui::testkit_main
        ${arg_LIBRARIES})
    libngui_test_setup(${test_name})
    if(source MATCHES "\\.mm$")
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    endif()
    # One variable only: before CMake 4, gtest_discover_tests keeps only the
    # first variable of a list (the runners have 3.31). The test's own, or
    # else the sanitizer's; the tests with their own (SDL) are not part of
    # the sanitizer builds.
    if(arg_ENVIRONMENT)
        list(LENGTH arg_ENVIRONMENT count)
        if(count GREATER 1)
            message(FATAL_ERROR "libngui_add_unit_test(${source}): one ENVIRONMENT variable at most")
        endif()
        set(environment "${arg_ENVIRONMENT}")
    else()
        set(environment "${libngui_sanitizer_environment}")
    endif()
    gtest_discover_tests(${test_name}
        DISCOVERY_MODE PRE_TEST
        EXTRA_ARGS ${libngui_snapshot_arguments}
        PROPERTIES TIMEOUT ${libngui_test_timeout}
            ENVIRONMENT "${environment}"
            RESOURCE_LOCK "${arg_RESOURCE_LOCK}")
endfunction()

libngui_add_unit_test(libngui/widgets/file_panel.test.cpp)
libngui_add_unit_test(libngui/looper.test.cpp)
libngui_add_unit_test(libngui/cursor.test.cpp)
libngui_add_unit_test(libngui/environment.test.cpp)
libngui_add_unit_test(libngui/drag_data.test.cpp)
libngui_add_unit_test(libngui/window_frame_tracking.test.cpp)
libngui_add_unit_test(libngui/window_snapshot.test.cpp)
libngui_add_unit_test(libngui/widgets/menu.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_bar.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_field.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_scrolling.test.cpp)
libngui_add_unit_test(libngui/widgets/pop_up_menu.test.cpp)
libngui_add_unit_test(libngui/widgets/text_style.test.cpp)
libngui_add_unit_test(libngui/text/truncate_string.test.cpp)
libngui_add_unit_test(libngui/compat/compat_view.test.cpp)
libngui_add_unit_test(libngui/compat/geometry.test.cpp)
libngui_add_unit_test(libngui/look/window_frame_geometry.test.cpp)
libngui_add_unit_test(libngui/look/window_frames.test.cpp)
libngui_add_unit_test(libngui/gfx/color_conversion.test.cpp)
libngui_add_unit_test(libngui/gfx/display_list.test.cpp)
libngui_add_unit_test(libngui/gfx/display_list_deserialize.test.cpp)
libngui_add_unit_test(libngui/gfx/dump.test.cpp)
libngui_add_unit_test(libngui/gfx/svg_export.test.cpp)
libngui_add_unit_test(libngui/layout/layouter.test.cpp)
libngui_add_unit_test(libngui/locale/catalog.test.cpp)
libngui_add_unit_test(libngui/locale/formats.test.cpp)
libngui_add_unit_test(libngui/remote/recording.test.cpp)
libngui_add_unit_test(libngui/remote/recording_files.test.cpp)
libngui_add_unit_test(libngui/remote/recording_masking.test.cpp)
libngui_add_unit_test(libngui/remote/details/hey.test.cpp)
libngui_add_unit_test(libngui/remote/remote_control.test.cpp)
libngui_add_unit_test(libngui/remote/remote_protocol.test.cpp)
libngui_add_unit_test(libngui/test/snapshot.test.cpp)
if(LIBNGUI_WITH_SVG)
    libngui_add_unit_test(libngui/gfx/icon_utils.test.cpp)
    libngui_add_unit_test(libngui/svg/icon_gamma.test.cpp)
endif()
if(LIBNGUI_WITH_SKIA)
    libngui_add_unit_test(libngui/compat/compat_skia.test.cpp)
    if(NOT WIN32)
        libngui_add_unit_test(libngui/print/cups_printers.test.cpp LIBRARIES ngui::skia)
    endif()
endif()
# The SDL3 platform with SDL visible: the tests look at SDL's windows and
# events themselves, with SDL's offscreen video driver, so that they run
# without a display.
if(LIBNGUI_WITH_SDL3)
    set(libngui_sdl3_test_libraries libngui_sdl3_exposed $<COMPILE_ONLY:SDL3::SDL3>)
    set(libngui_sdl3_test_environment "SDL_VIDEODRIVER=offscreen")
    libngui_add_unit_test(libngui/platform/sdl3/sdl_events.test.cpp
        LIBRARIES ${libngui_sdl3_test_libraries}
        ENVIRONMENT ${libngui_sdl3_test_environment})
    # the bridge to AccessKit (vcpkg feature accessibility)
    if(LIBNGUI_WITH_ACCESSKIT)
        libngui_add_unit_test(libngui/platform/sdl3/accesskit_bridge.test.cpp
            LIBRARIES ${libngui_sdl3_test_libraries}
                $<COMPILE_ONLY:unofficial::accesskit-c::accesskit>
            ENVIRONMENT ${libngui_sdl3_test_environment})
        if(TARGET libngui.platform.sdl3.accesskit_bridge.test)
            target_compile_definitions(libngui.platform.sdl3.accesskit_bridge.test
                PRIVATE LIBNGUI_WITH_ACCESSKIT=1)
        endif()
    endif()
    # Drag & drop, notifications and the accent color
    # on Windows.
    if(WIN32)
        foreach(test IN ITEMS ole_drag_drop win_notifications win_accent)
            libngui_add_unit_test(libngui/platform/sdl3/${test}.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} ole32 shell32
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
    # The frames on X11: they need an X server (Xvfb in the CI) and are
    # skipped without one.
    if(UNIX AND NOT APPLE)
        find_package(X11)
        if(X11_FOUND AND X11_Xext_FOUND AND LIBNGUI_XLIB_INCLUDE_DIR)
            libngui_add_unit_test(libngui/platform/sdl3/sdl_x11_frames.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} X11::X11 X11::Xext
                ENVIRONMENT ${libngui_sdl3_test_environment}
                RESOURCE_LOCK display)
        endif()
        # Where transparent windows take the mouse under Wayland: the test is
        # the compositor, in its own process (libwayland-server).
        find_library(LIBNGUI_WAYLAND_SERVER_LIBRARY wayland-server)
        find_library(LIBNGUI_WAYLAND_CLIENT_LIBRARY wayland-client)
        if(LIBNGUI_WAYLAND_INCLUDE_DIR AND LIBNGUI_WAYLAND_SERVER_LIBRARY
                AND LIBNGUI_WAYLAND_CLIENT_LIBRARY)
            libngui_add_unit_test(libngui/platform/sdl3/wayland_input_shape.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries}
                    ${LIBNGUI_WAYLAND_SERVER_LIBRARY} ${LIBNGUI_WAYLAND_CLIENT_LIBRARY}
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(TARGET libngui.platform.sdl3.wayland_input_shape.test)
                target_include_directories(libngui.platform.sdl3.wayland_input_shape.test
                    SYSTEM PRIVATE "${LIBNGUI_WAYLAND_INCLUDE_DIR}")
                target_compile_definitions(libngui.platform.sdl3.wayland_input_shape.test
                    PRIVATE LIBNGUI_WITH_WAYLAND_INPUT_SHAPE=1)
            endif()
        endif()
        # The desktop's accent color through its portal and
        # AccessKit's adapter on the accessibility bus: the tests need a
        # session bus (dbus-run-session in the CI) and are skipped without one.
        if(TARGET dbus-1)
            libngui_add_unit_test(libngui/platform/sdl3/dbus_accent.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(LIBNGUI_WITH_ACCESSKIT)
                libngui_add_unit_test(libngui/platform/sdl3/dbus_accesskit.test.cpp
                    LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                    ENVIRONMENT ${libngui_sdl3_test_environment})
            endif()
        endif()
    endif()
    # Drag & drop, notifications and the accent color on macOS, with SDL's
    # Cocoa windows (Objective-C++, with ARC).
    if(APPLE)
        foreach(test IN ITEMS sdl_cocoa_drag_drop sdl_cocoa_notifications sdl_cocoa_accent)
            libngui_add_unit_test(libngui/platform/sdl3/${test}.test.mm
                LIBRARIES ${libngui_sdl3_test_libraries}
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
endif()

# --- Fuzz targets -------------------------------------------------------------------
# A fuzz target (*.fuzz.cpp next to the code, like a unit test) defines its
# body with LIBNGUI_FUZZ_TARGET (fuzz/fuzz_target.hpp) and checks the invariants
# of the code under test with LIBNGUI_FUZZ_CHECK (CONVENTION.md, section N6).
# fuzz/libfuzzer_main.cpp turns it into libFuzzer's entry point
# LLVMFuzzerTestOneInput. It is built one of two ways:
# - regression, in every test run and with any compiler: linked with
#   fuzz/regression_main.cpp, it replays the empty input and its corpus
#   fuzz/corpus/<target>/ (static configurations only, as unit tests);
# - with LIBNGUI_FUZZING (Clang, preset "fuzz"): a libFuzzer executable,
#   run by the nightly Fuzz workflow.
# The scaffold is the same for every target, so it is compiled once, as the
# object library libngui_fuzz_scaffold, and linked into each of them. An
# object library, not an archive: its objects hold main() and the entry
# point, which the linker must not leave out.
if(LIBNGUI_FUZZING OR libngui_unit_tests)
    add_library(libngui_fuzz_scaffold OBJECT fuzz/libfuzzer_main.cpp)
    if(NOT LIBNGUI_FUZZING)
        target_sources(libngui_fuzz_scaffold PRIVATE fuzz/regression_main.cpp)
    endif()
    target_link_libraries(libngui_fuzz_scaffold PRIVATE ngui::ngui)
    target_include_directories(libngui_fuzz_scaffold PRIVATE "${PROJECT_SOURCE_DIR}/fuzz")
    ngui_configure_target(libngui_fuzz_scaffold)
endif()

# libngui/gfx/canvas.fuzz.cpp -> target libngui.gfx.canvas.fuzz
function(libngui_add_fuzz_target source)
    string(REGEX REPLACE "\\.cpp$" "" name "${source}")
    string(REPLACE "/" "." name "${name}")
    if(LIBNGUI_FUZZING)
        add_executable(${name} ${source})
        target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    elseif(libngui_unit_tests)
        add_executable(${name} ${source})
        add_test(NAME ${name} COMMAND ${name} "${PROJECT_SOURCE_DIR}/fuzz/corpus/${name}")
        set_tests_properties(${name} PROPERTIES
            TIMEOUT ${libngui_test_timeout}
            ENVIRONMENT "${libngui_sanitizer_environment}")
    else()
        return()
    endif()
    target_link_libraries(${name} PRIVATE libngui_fuzz_scaffold ngui::ngui ngui::testkit)
    # fuzz_target.hpp, and the shared helpers of the tests (gfx/region_invariants.hpp)
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/fuzz"
        "${PROJECT_SOURCE_DIR}/tests")
    foreach(library IN ITEMS text svg skia)
        if(TARGET ngui::${library})
            target_link_libraries(${name} PRIVATE ngui::${library})
        endif()
    endforeach()
    ngui_configure_target(${name})
endfunction()

# The targets are found by their file name (CONVENTION.md, section N6); the Fuzz
# workflow finds them the same way. Targets of optional
# libraries are left out when those are not built.
file(GLOB_RECURSE libngui_fuzz_sources RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/libngui/*.fuzz.cpp")
if(NOT LIBNGUI_WITH_TEXT)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(text|text_layout|font_measure|font_load)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SVG)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(vector_icon|media_queries|svg_cursor)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SKIA)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(pdf_export|partial_frame)\\.fuzz\\.cpp$")
endif()
foreach(source IN LISTS libngui_fuzz_sources)
    libngui_add_fuzz_target(${source})
endforeach()

# --- API reference ------------------------------------------------------------------
if(LIBNGUI_BUILD_API_DOCS)
    include(cmake/libngui-api-docs.cmake)
endif()

# --- Installation and package export -------------------------------------------------
# Every library that is built, with its public headers; the configuration
# file finds the dependencies of the static libraries again
# (cmake/libngui-config.cmake.in).
install(TARGETS ${libngui_installed_targets} EXPORT libngui-targets
    FILE_SET HEADERS
    FILE_SET generated)
install(EXPORT libngui-targets
    NAMESPACE ngui::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui)
set(LIBNGUI_INSTALLED_TARGETS ${libngui_installed_targets})
# The system icons that are not built into the library, for
# IconUtils::set_system_icon_directory(): an install component of its own,
# libngui_icons, which an installation takes by default and a packager may
# leave out or install alone (cmake --install <dir> --component
# libngui_icons). The package tells where they are, in LIBNGUI_ICON_DIR.
# Their README goes with them: it holds Haiku's copyright and permission
# notice, which the MIT license wants in every copy.
set(LIBNGUI_INSTALL_ICONDIR "${CMAKE_INSTALL_DATADIR}/libngui/icons/haiku")
install(DIRECTORY data/icons/haiku/svg/
    DESTINATION "${LIBNGUI_INSTALL_ICONDIR}"
    COMPONENT libngui_icons
    FILES_MATCHING PATTERN "*.svg")
install(FILES data/icons/haiku/README.md
    DESTINATION "${LIBNGUI_INSTALL_ICONDIR}"
    COMPONENT libngui_icons)
configure_package_config_file(cmake/libngui-config.cmake.in
    "${PROJECT_BINARY_DIR}/libngui-config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui
    PATH_VARS LIBNGUI_INSTALL_ICONDIR)
write_basic_package_version_file("${PROJECT_BINARY_DIR}/libngui-config-version.cmake"
    COMPATIBILITY ${LIBNGUI_COMPATIBILITY})
install(FILES
        "${PROJECT_BINARY_DIR}/libngui-config.cmake"
        "${PROJECT_BINARY_DIR}/libngui-config-version.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui)

# --- Functional tests ---------------------------------------------------------------
if(libngui_tests)
    if(NOT libngui_unit_tests)
        message(STATUS "libngui: shared build, unit tests skipped (functional tests still run)")
    endif()
    add_subdirectory(tests)
endif()
