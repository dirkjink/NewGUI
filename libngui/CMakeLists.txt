# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# The library package libngui (P1204R0): the core library ngui::ngui and the
# optional libraries next to it (Skia, Blend2D, text, SVG, SDL3, test kit),
# their unit tests and fuzz targets next to the code, the functional tests
# in tests/. The core and the test kit are described here, the other parts in
# cmake/libngui-*.cmake, included below: their paths are relative to this
# directory, as here. Builds on its own or as part of the workspace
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
option(LIBNGUI_WITH_SOUND "Interface sounds (ADR-163); OFF leaves them out, the API stays" ON)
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
    message(FATAL_ERROR "LIBNGUI_FUZZING requires Clang (libFuzzer); use the preset fuzz with CC=clang CXX=clang++")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(GenerateExportHeader)
list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(NguiCompilerOptions)

# The libraries that are built, in the order they are defined; installed and
# exported together (cmake/libngui-install.cmake).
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
    set(output "${PROJECT_BINARY_DIR}/generated/data/icons/haiku/svg/${file}.svg.cpp")
    # DEPENDS_EXPLICIT_ONLY, here and for the fonts and sounds: without it
    # Ninja builds the libraries the target links before the command, which
    # needs none of them, and .github/scripts/tidy-changed.py, which builds
    # the generated sources first, would compile all of libngui.
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
            -DNAMESPACE=ngui::gfx::details "-DSYMBOL=${symbol}"
            -DHEADER=libngui/gfx/private/embedded_icons.hpp
            -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        COMMENT "Embedding ${file}.svg"
        DEPENDS_EXPLICIT_ONLY
        VERBATIM)
    list(APPEND libngui_embedded_icons "${output}")
endforeach()
# clang-tidy skips generated sources (the template's rule QA-12).
set_source_files_properties(${libngui_embedded_icons} PROPERTIES SKIP_LINTING ON)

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
        libngui/widgets/private/abstract_spinner_parts.cpp
        libngui/accessibility/accessibility.cpp
        libngui/widgets/alert.cpp
        libngui/application.cpp
        libngui/application_system_fonts.cpp
        libngui/application_ui_scale.cpp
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
        libngui/gfx/private/color_conversion.cpp
        libngui/gfx/private/rgba_pixels.cpp
        libngui/gfx/private/hex_color.cpp
        libngui/widgets/color_well.cpp
        libngui/widgets/column_list_view.cpp
        libngui/widgets/column_list_view/column_list_view_accessibility.cpp
        libngui/widgets/column_list_view/column_list_view_layout.cpp
        libngui/widgets/column_list_view/column_list_view_tree.cpp
        libngui/widgets/column_list_view/column_list_view_views.cpp
        libngui/widgets/column_types.cpp
        libngui/widgets/control.cpp
        libngui/widgets/private/control_icon.cpp
        libngui/look/control_look.cpp
        libngui/cursor.cpp
        libngui/widgets/decimal_spinner.cpp
        libngui/diagnostics.cpp
        libngui/platform/private/drag_data.cpp
        libngui/private/foundation/environment.cpp
        libngui/error.cpp
        libngui/widgets/file_panel.cpp
        libngui/text/font.cpp
        libngui/private/foundation/frame_trace.cpp
        libngui/layout/grid_layout.cpp
        libngui/layout/group_layout.cpp
        libngui/handler.cpp
        libngui/look/hsl.cpp
        libngui/gfx/icon.cpp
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
        libngui/look/appearance_listener.cpp
        libngui/looper.cpp
        libngui/private/looper_port.cpp
        libngui/widgets/menu.cpp
        libngui/widgets/menu_bar.cpp
        libngui/widgets/menu_field.cpp
        libngui/widgets/private/menu_field_bar.cpp
        libngui/widgets/menu_frame.cpp
        libngui/widgets/menu_item.cpp
        libngui/widgets/menu_layout.cpp
        libngui/widgets/private/menu_symbols.cpp
        libngui/widgets/private/menu_tracker.cpp
        libngui/message.cpp
        libngui/message_filter.cpp
        libngui/message_flatten.cpp
        libngui/message_runner.cpp
        libngui/message_text.cpp
        libngui/messenger.cpp
        libngui/private/foundation/mime_table.cpp
        libngui/mime_type.cpp
        libngui/notification.cpp
        libngui/widgets/option_control.cpp
        libngui/widgets/option_pop_up.cpp
        libngui/widgets/outline_list_view.cpp
        libngui/look/palette.cpp
        libngui/private/platform_event.cpp
        libngui/private/remote_services.cpp
        libngui/gfx/picture.cpp
        libngui/widgets/picture_button.cpp
        libngui/gfx/polygon.cpp
        libngui/widgets/pop_up_menu.cpp
        libngui/print/print_job.cpp
        libngui/print/print_panels.cpp
        libngui/private/foundation/process_info.cpp
        libngui/property_info.cpp
        libngui/widgets/radio_button.cpp
        libngui/widgets/scroll_bar.cpp
        libngui/widgets/scroll_view.cpp
        libngui/widgets/separator.cpp
        libngui/gfx/shape.cpp
        libngui/widgets/slider.cpp
        $<IF:$<BOOL:${LIBNGUI_WITH_SOUND}>,libngui/sound/sound.cpp,libngui/sound/null_sound.cpp>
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
        libngui/widgets/private/text_input.cpp
        libngui/text/text_layout.cpp
        libngui/widgets/private/text_style_buffer.cpp
        libngui/text/text_system.cpp
        libngui/text/role_fonts.cpp
        libngui/widgets/text_view.cpp
        libngui/widgets/text_view/text_view_accessibility.cpp
        libngui/widgets/text_view/text_view_editing.cpp
        libngui/widgets/text_view/text_view_keys.cpp
        libngui/widgets/text_view/text_view_mouse.cpp
        libngui/widgets/text_view/text_view_navigation.cpp
        libngui/widgets/text_view/text_view_run_array.cpp
        libngui/widgets/text_view/text_view_settings.cpp
        libngui/widgets/tool_tip.cpp
        libngui/text/truncate_string.cpp
        libngui/thread_activity.cpp
        libngui/layout/two_dimensional_layout.cpp
        libngui/version.cpp
        libngui/view.cpp
        libngui/view/view_drawing.cpp
        libngui/view/view_geometry.cpp
        libngui/view/view_layout.cpp
        libngui/view/view_scripting.cpp
        libngui/layout/view_layout_item.cpp
        libngui/window.cpp
        libngui/window/look_frame.cpp
        libngui/window/window_accessibility.cpp
        libngui/window/window_drag.cpp
        libngui/window/window_frame.cpp
        libngui/window/window_frame_mouse.cpp
        libngui/window/window_geometry.cpp
        libngui/window/window_keyboard.cpp
        libngui/window/window_mouse.cpp
        libngui/window/window_popup.cpp
        libngui/window/window_registry.cpp
        libngui/window/window_scripting.cpp
        libngui/window/window_surface.cpp
        libngui/look/window_decorator.cpp
        libngui/look/decorator.cpp
        libngui/look/shared_parts.cpp
        libngui/gfx/extension/backend.cpp
        libngui/gfx/backend_registry.cpp
        libngui/gfx/canvas.cpp
        libngui/gfx/display_list.cpp
        libngui/gfx/private/display_list_builder.cpp
        libngui/gfx/dump/dump.cpp
        libngui/gfx/dump/dump_backend.cpp
        libngui/gfx/image_registry.cpp
        libngui/gfx/linear_gradient.cpp
        libngui/gfx/path.cpp
        libngui/gfx/private/png_writer.cpp
        libngui/gfx/rrect.cpp
        libngui/gfx/region.cpp
        libngui/gfx/private/region_support.cpp
        libngui/gfx/svg_export/svg_export_backend.cpp
        libngui/layout/collapsing_layouter.cpp
        libngui/layout/complex_layouter.cpp
        libngui/layout/layout_optimizer.cpp
        libngui/layout/layout_pass.cpp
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
        libngui/look/flat/flat_surfaces.cpp
        libngui/look/haiku/haiku_control_look.cpp
        libngui/look/haiku/haiku_control_look_button.cpp
        libngui/look/haiku/haiku_control_look_menu.cpp
        libngui/look/haiku/haiku_control_look_scroll_bar.cpp
        libngui/look/haiku/haiku_control_look_slider.cpp
        libngui/look/haiku/haiku_control_look_tab.cpp
        libngui/look/haiku/haiku_decorator.cpp
        libngui/look/haiku/haiku_look.cpp
        libngui/look/haiku/haiku_parts.cpp
        libngui/look/haiku/haiku_shapes.cpp
        libngui/look/haiku/haiku_surfaces.cpp
        libngui/platform/cpu_presenter.cpp
        libngui/platform/extension/platform.cpp
        libngui/platform/headless_platform.cpp
        libngui/platform/application_link.cpp
        libngui/platform/platform_registry.cpp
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
        libngui/details/platform_config.hpp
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
        libngui/diagnostics.hpp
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
        libngui/gfx/icon.hpp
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
        libngui/sound/sound.hpp
        libngui/property_info.hpp
        libngui/widgets/radio_button.hpp
        libngui/widgets/range.hpp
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
        libngui/thread_activity.hpp
        libngui/view.hpp
        libngui/window.hpp
        libngui/window_defs.hpp
        libngui/look/window_decorator.hpp
        libngui/gfx/extension/backend.hpp
        libngui/gfx/backend_registry.hpp
        libngui/gfx/canvas.hpp
        libngui/gfx/color.hpp
        libngui/gfx/display_list.hpp
        libngui/gfx/dump.hpp
        libngui/gfx/dump_backend.hpp
        libngui/gfx/export_options.hpp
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
        libngui/look/private/appearance_listener.hpp
        libngui/look/private/brightness.hpp
        libngui/private/foundation/byte_view.hpp
        libngui/gfx/private/color_conversion.hpp
        libngui/gfx/private/pixel_memory.hpp
        libngui/gfx/private/rgba_pixels.hpp
        libngui/gfx/private/device_box.hpp
        libngui/widgets/private/column_list_view_private.hpp
        libngui/widgets/private/control_icon.hpp
        libngui/private/current_event.hpp
        libngui/private/cursor_state.hpp
        libngui/platform/private/drag_data.hpp
        libngui/platform/private/mime_type_names.hpp
        libngui/platform/private/notification_parts.hpp
        libngui/text/private/embedded_fonts.hpp
        libngui/gfx/private/embedded_icons.hpp
        libngui/private/foundation/decimal_text.hpp
        libngui/private/foundation/environment.hpp
        libngui/private/foundation/report_diagnostic.hpp
        libngui/widgets/private/field_layout_item.hpp
        libngui/text/private/font_text_system_font.hpp
        libngui/private/foundation/frame_trace.hpp
        libngui/private/foundation/function_symbol.hpp
        libngui/text/private/harfbuzz_holders.hpp
        libngui/look/private/hsl.hpp
        libngui/widgets/private/label_layout_item.hpp
        libngui/private/foundation/library_symbols.hpp
        libngui/private/looper_port.hpp
        libngui/widgets/private/menu_field_bar.hpp
        libngui/widgets/private/menu_private.hpp
        libngui/widgets/private/menu_symbols.hpp
        libngui/widgets/private/menu_tracker.hpp
        libngui/private/message_fields.hpp
        libngui/private/foundation/mime_table.hpp
        libngui/private/platform_event.hpp
        libngui/sound/private/user_input.hpp
        libngui/print/private/print_panels.hpp
        libngui/private/foundation/process_info.hpp
        libngui/private/foundation/read_file.hpp
        libngui/private/remote_services.hpp
        libngui/widgets/private/icon_place.hpp
        libngui/widgets/private/screen_frame.hpp
        libngui/widgets/private/window_focus.hpp
        libngui/private/invocation.hpp
        libngui/private/screen_at.hpp
        libngui/private/scripting_support.hpp
        libngui/layout/private/spacing.hpp
        libngui/layout/private/split_layout.hpp
        libngui/widgets/private/text_input.hpp
        libngui/widgets/private/click_speed.hpp
        libngui/widgets/private/press.hpp
        libngui/widgets/private/scroll_extent.hpp
        libngui/widgets/private/text_selection.hpp
        libngui/widgets/private/text_style_buffer.hpp
        libngui/widgets/private/text_undo_buffer.hpp
        libngui/widgets/private/text_view_internal.hpp
        libngui/widgets/private/tool_tip_popup.hpp
        libngui/text/private/font_weight.hpp
        libngui/text/private/named_instances.hpp
        libngui/text/private/role_fonts.hpp
        libngui/text/private/truncate_string.hpp
        libngui/private/foundation/start_thread.hpp
        libngui/private/foundation/utf8_path.hpp
        libngui/private/foundation/utf8_text.hpp
        libngui/private/foundation/wide_text.hpp
        libngui/layout/private/view_layout_item.hpp
        libngui/private/view_private.hpp
        libngui/widgets/private/field_label.hpp
        libngui/widgets/private/role_font_in_context.hpp
        libngui/widgets/private/view_text.hpp
        libngui/private/widget_window_access.hpp
        libngui/window/private/look_frame.hpp
        libngui/window/private/window_drag.hpp
        libngui/window/private/window_drop.hpp
        libngui/window/private/window_frame_mouse.hpp
        libngui/window/private/window_internal.hpp
        libngui/private/window_list.hpp
        libngui/private/window_pictures.hpp
        libngui/window/private/window_popups.hpp
        libngui/private/window_menus.hpp
        libngui/window/private/window_shortcuts.hpp
        libngui/look/private/decorator.hpp
        libngui/platform/private/application_link.hpp
        libngui/look/private/pixel_drawing.hpp
        libngui/look/private/shared_parts.hpp
        libngui/gfx/private/display_list_builder.hpp
        libngui/gfx/private/dump_number.hpp
        libngui/gfx/private/png_writer.hpp
        libngui/gfx/private/axis_line.hpp
        libngui/gfx/private/hex_color.hpp
        libngui/gfx/private/pixel_line.hpp
        libngui/gfx/private/region_support.hpp
        libngui/layout/private/collapsing_layouter.hpp
        libngui/layout/private/complex_layouter.hpp
        libngui/layout/private/layout_optimizer.hpp
        libngui/layout/private/layout_pass.hpp
        libngui/layout/private/layouter.hpp
        libngui/layout/private/one_element_layouter.hpp
        libngui/layout/private/simple_layouter.hpp
        libngui/locale/private/languages.hpp
        libngui/locale/private/number_grouping.hpp
        libngui/locale/private/plural_forms.hpp
        libngui/look/be/private/be_control_look.hpp
        libngui/look/be/private/be_decorator.hpp
        libngui/look/flat/private/flat_control_look.hpp
        libngui/look/flat/private/flat_decorator.hpp
        libngui/look/flat/private/flat_surfaces.hpp
        libngui/look/haiku/private/haiku_control_look.hpp
        libngui/look/haiku/private/haiku_decorator.hpp
        libngui/look/haiku/private/haiku_parts.hpp
        libngui/look/haiku/private/haiku_shapes.hpp
        libngui/look/haiku/private/haiku_surfaces.hpp
        libngui/platform/sdl3/private/accesskit.hpp
        libngui/platform/sdl3/private/accesskit_bridge.hpp
        libngui/platform/sdl3/private/accesskit_tree.hpp
        libngui/platform/sdl3/private/audio_output.hpp
        libngui/platform/sdl3/private/cursor_cache.hpp
        libngui/platform/sdl3/private/drop_payload.hpp
        libngui/platform/sdl3/private/embedded_sounds.hpp
        libngui/platform/sdl3/private/frame_hit.hpp
        libngui/platform/sdl3/private/gpu_renderer.hpp
        libngui/platform/sdl3/private/main_thread_queue.hpp
        libngui/platform/sdl3/private/sdl_events.hpp
        libngui/platform/sdl3/private/sdl_gpu.hpp
        libngui/platform/sdl3/private/sdl_native_window.hpp
        libngui/platform/sdl3/private/sdl_platform_state.hpp
        libngui/platform/sdl3/private/sdl_window.hpp
        libngui/platform/sdl3/private/sdl_window_state.hpp
        libngui/platform/sdl3/private/sound_worker.hpp
        libngui/platform/sdl3/private/system_accent.hpp
        libngui/platform/sdl3/private/system_fonts.hpp
        libngui/platform/sdl3/private/system_drag_drop.hpp
        libngui/platform/sdl3/private/system_notifications.hpp
        libngui/platform/sdl3/private/system_services.hpp
        libngui/platform/sdl3/private/system_sound_setting.hpp
        libngui/platform/sdl3/private/window_input_shape.hpp
        libngui/platform/sdl3/private/window_stacking.hpp
        libngui/platform/sdl3/private/window_table.hpp
        libngui/platform/sdl3/linux/private/dbus.hpp
        libngui/platform/sdl3/linux/private/font_description.hpp
        libngui/platform/sdl3/linux/private/dbus_notifications.hpp
        libngui/platform/sdl3/linux/private/linux_input_shape.hpp
        libngui/platform/sdl3/linux/private/pulse_output.hpp
        libngui/platform/sdl3/linux/private/x11_drag_drop.hpp
        libngui/platform/sdl3/linux/private/x11_drag_drop_state.hpp
        libngui/platform/sdl3/linux/private/x11_windows.hpp
        libngui/platform/sdl3/linux/private/xlib.hpp
        libngui/platform/sdl3/linux/private/xdnd_data.hpp
        libngui/platform/sdl3/macos/private/cocoa_drag_drop.hpp
        libngui/platform/sdl3/macos/private/cocoa_input_shape.hpp
        libngui/platform/sdl3/macos/private/cocoa_materials.hpp
        libngui/platform/sdl3/macos/private/cocoa_menu_bar.hpp
        libngui/platform/sdl3/macos/private/cocoa_notifications.hpp
        libngui/platform/sdl3/macos/private/mac_sound_setting.hpp
        libngui/platform/sdl3/windows/private/ole_drag_drop.hpp
        libngui/platform/sdl3/windows/private/win_accent.hpp
        libngui/platform/sdl3/windows/private/win_notifications.hpp
        libngui/platform/sdl3/windows/private/win_sound_setting.hpp
        libngui/print/private/system_printers.hpp
        libngui/svg/private/icon_gamma.hpp
        libngui/test/private/report.hpp)
ngui_configure_target(libngui)
if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(libngui PUBLIC LIBNGUI_STATIC_DEFINE)
endif()
target_link_libraries(libngui PRIVATE ${CMAKE_DL_LIBS})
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

# --- Remote control and recording ---------------------------------------------------
# Scripting messages from another process, and input recorded for tests
# (specification 20.7 and 20.8; ADR-154). No third-party code: always built,
# and in a program that links it.
libngui_add_library(remote remote EXPORT_HEADER export_remote.hpp
    SOURCES
        libngui/remote/install.cpp
        libngui/remote/recorder.cpp
        libngui/remote/recording.cpp
        libngui/remote/details/hey.cpp
        libngui/remote/local_socket.cpp
        libngui/remote/remote_control.cpp
    HEADERS
        libngui/remote/install.hpp
        libngui/remote/recording.hpp
        libngui/remote/remote_control.hpp
        libngui/remote/details/hey.hpp)
# AF_UNIX sockets (Winsock); the token from the system's random source
# (bcrypt), its file for the user only (advapi32)
if(WIN32)
    target_link_libraries(libngui_remote PRIVATE ws2_32 bcrypt advapi32)
endif()
list(APPEND libngui_installed_targets libngui_remote)

# --- Optional libraries -------------------------------------------------------------
# Skia, Blend2D, text and vector icons.
include(cmake/libngui-optional-libraries.cmake)

# --- SDL3 platform ------------------------------------------------------------------
if(LIBNGUI_WITH_SDL3)
    include(cmake/libngui-sdl3.cmake)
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
            libngui/test/sound_recorder.cpp
        HEADERS
            libngui/test/driver.hpp
            libngui/test/image.hpp
            libngui/test/image_compare.hpp
            libngui/test/lint.hpp
            libngui/test/look_calls.hpp
            libngui/test/render.hpp
            libngui/test/snapshot.hpp
            libngui/test/sound_recorder.hpp)
    target_link_libraries(libngui_testkit PUBLIC ngui::remote PRIVATE PNG::PNG)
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

# --- Unit tests and fuzz targets ----------------------------------------------------
include(cmake/libngui-unit-tests.cmake)
include(cmake/libngui-fuzz-targets.cmake)

# --- API reference ------------------------------------------------------------------
if(LIBNGUI_BUILD_API_DOCS)
    include(cmake/libngui-api-docs.cmake)
endif()

# --- Installation and package export ------------------------------------------------
include(cmake/libngui-install.cmake)

# --- Functional tests ---------------------------------------------------------------
if(libngui_tests)
    if(NOT libngui_unit_tests)
        message(STATUS "libngui: shared build, unit tests skipped (functional tests still run)")
    endif()
    add_subdirectory(tests)
endif()
