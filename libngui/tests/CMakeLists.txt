# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Functional tests of libngui: they use the public API and the test kit
# only. One GoogleTest executable per group (libngui-tests.<group>). Built
# in-tree (via add_subdirectory) or standalone against an installed libngui
# with its test kit:
#   cmake -S libngui/tests -B build/tests -DCMAKE_PREFIX_PATH=<install-prefix>
cmake_minimum_required(VERSION 3.28...4.4)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not supported. Remove CMakeCache.txt "
        "and CMakeFiles/, then configure with -B <dir> or a preset.")
endif()
project(libngui-tests LANGUAGES CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()

# C++23 comes with ngui::ngui, the other compiler settings from the presets
# (ADR-097).
if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
# In-tree the aliases already exist; standalone they come from the package.
if(NOT TARGET ngui::ngui)
    find_package(libngui 0.1 CONFIG REQUIRED)
endif()
find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

# libngui's data (its bundled fonts, Haiku's icons): in-tree in the package
# whose project() is libngui; the tests built on their own against an
# installation are told where it is, -DLIBNGUI_DATA_DIR=<libngui>/data.
if(DEFINED libngui_SOURCE_DIR)
    set(LIBNGUI_DATA_DIR "${libngui_SOURCE_DIR}/data")
endif()
set(LIBNGUI_DATA_DIR "${LIBNGUI_DATA_DIR}" CACHE PATH "libngui's data directory (libngui/data)")
if(NOT IS_DIRECTORY "${LIBNGUI_DATA_DIR}/fonts")
    message(FATAL_ERROR "LIBNGUI_DATA_DIR (\"${LIBNGUI_DATA_DIR}\") is not libngui's data directory: configure with -DLIBNGUI_DATA_DIR=<libngui>/data")
endif()

# Snapshots (specification 20.5): the references are checked in under
# snapshots/, failed comparisons leave their HTML reports in
# LIBNGUI_SNAPSHOT_REPORT_DIR (a CI artifact), as for the unit tests.
set(LIBNGUI_SNAPSHOT_REPORT_DIR "${PROJECT_BINARY_DIR}/snapshot-report" CACHE PATH
    "Where failed snapshot comparisons leave their HTML reports")
set(snapshotArguments
    "--snapshot-dir=${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    "--snapshot-report-dir=${LIBNGUI_SNAPSHOT_REPORT_DIR}")
# A test that hangs fails after five minutes instead of holding the CI job
# until its time limit.
set(testTimeout 300)
# Under AddressSanitizer: the global state of the system's fontconfig is no
# leak (lsan.supp); without a sanitizer the variable does nothing.
set(sanitizerEnvironment "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp")

# The look plugins of LookPluginTest (plugin/test_look_plugin.cpp, one per
# variant), in a directory of their own with a file that is no plugin; the
# generator expression keeps multi-config generators from adding a
# subdirectory per configuration.
set(lookPluginDir "${CMAKE_CURRENT_BINARY_DIR}/lookplugins")
file(MAKE_DIRECTORY "${lookPluginDir}")
file(WRITE "${lookPluginDir}/readme.txt" "Not a look plugin.\n")
set(lookPlugins)
foreach(variant IN ITEMS "0;test_look_plugin" "1;test_look_plugin_old"
        "2;test_look_plugin_other_build" "3;test_look_plugin_none" "4;test_look_plugin_twin")
    list(GET variant 0 number)
    list(GET variant 1 name)
    add_library(${name} MODULE plugin/test_look_plugin.cpp)
    target_compile_definitions(${name} PRIVATE LIBNGUI_TEST_PLUGIN_VARIANT=${number})
    target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${name} PRIVATE ngui::ngui)
    set_target_properties(${name} PROPERTIES
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
        LIBRARY_OUTPUT_DIRECTORY "${lookPluginDir}$<0:>")
    list(APPEND lookPlugins ${name})
endforeach()

# The module of ThreadModuleTest, apart from the look plugins, whose directory
# LookPluginTest loads as a whole.
add_library(test_thread_module MODULE plugin/test_thread_module.cpp)
target_link_libraries(test_thread_module PRIVATE ngui::ngui)
set_target_properties(test_thread_module PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)

# libngui_tests_add(<group> SOURCES <source>... [LIBRARIES <lib>...]
#                   [ENVIRONMENT <var=value>...] [RESOURCE_LOCK <name>]): the executable
# libngui-tests.<group> with the test kit's main, the shared helpers of
# support/, look/ and sdl3/, and the optional libraries that are built.
function(libngui_tests_add group)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "RESOURCE_LOCK" "SOURCES;LIBRARIES;ENVIRONMENT")
    set(target libngui-tests.${group})
    add_executable(${target} ${arg_SOURCES})
    target_link_libraries(${target} PRIVATE ngui::ngui ngui::testkit ngui::testkit_main
        ${arg_LIBRARIES})
    foreach(library IN ITEMS text svg skia)
        if(TARGET ngui::${library})
            target_link_libraries(${target} PRIVATE ngui::${library})
        endif()
    endforeach()
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${target}
        PRIVATE
            LIBNGUI_TEST_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts"
            LIBNGUI_BUNDLED_FONTS_DIR="${LIBNGUI_DATA_DIR}/fonts"
            LIBNGUI_HAIKU_ICONS_DIR="${LIBNGUI_DATA_DIR}/icons/haiku/svg"
            LIBNGUI_TEST_LOOK_PLUGIN_DIR="${lookPluginDir}"
            LIBNGUI_TEST_THREAD_MODULE="$<TARGET_FILE:test_thread_module>"
            LIBNGUI_TEST_LOOK_PLUGIN_SUFFIX="${CMAKE_SHARED_MODULE_SUFFIX}")
    add_dependencies(${target} ${lookPlugins} test_thread_module)
    foreach(source IN LISTS arg_SOURCES)
        if(source MATCHES "\\.mm$")
            set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        endif()
    endforeach()
    # One variable only: before CMake 4, gtest_discover_tests keeps only the
    # first variable of a list (the runners have 3.31). The group's own, or
    # else the sanitizer's; the groups with their own (SDL) are not part of
    # the sanitizer builds.
    if(arg_ENVIRONMENT)
        list(LENGTH arg_ENVIRONMENT count)
        if(count GREATER 1)
            message(FATAL_ERROR "libngui_tests_add(${group}): one ENVIRONMENT variable at most")
        endif()
        set(environment "${arg_ENVIRONMENT}")
    else()
        set(environment "${sanitizerEnvironment}")
    endif()
    gtest_discover_tests(${target}
        DISCOVERY_MODE PRE_TEST
        EXTRA_ARGS ${snapshotArguments}
        PROPERTIES TIMEOUT ${testTimeout}
            ENVIRONMENT "${environment}"
            RESOURCE_LOCK "${arg_RESOURCE_LOCK}")
endfunction()

# The public headers against the window system's macros (ADR-129).
add_subdirectory(platform_macros)

# Messaging without the toolkit (ADR-152): a static libngui gives a program that
# uses only messages and loopers nothing of the toolkit. A shared one contains
# all of it in any case, and the names are those of the Itanium ABI.
add_executable(ngui_messaging_only messaging_only/messaging_only.cpp)
target_link_libraries(ngui_messaging_only PRIVATE ngui::ngui)
# What is tested: a program that uses messages and a looper only, linked with
# the library as any program is.
# Success criteria: it ends with exit code 0, which it gives only if its looper
# answers the message sent to it.
# Why it matters: the test MessagingOnly.LinksNoToolkit looks at what this
# program links; a program that does not work would prove nothing.
add_test(NAME MessagingOnly.Runs COMMAND ngui_messaging_only)
get_target_property(libraryType ngui::ngui TYPE)
if(libraryType STREQUAL "STATIC_LIBRARY" AND NOT MSVC AND CMAKE_NM)
    # What is tested: the symbols of the same program, linked with the static
    # library, as nm lists them.
    # Success criteria: ngui::Looper is among them, and nothing of the toolkit
    # (check_symbols.cmake names what counts as toolkit).
    # Why it matters: one include or call from messaging into the toolkit would
    # bring all of it into every program that only exchanges messages, such as
    # ngui-hey (ADR-152).
    add_test(NAME MessagingOnly.LinksNoToolkit
        COMMAND "${CMAKE_COMMAND}" "-DNM=${CMAKE_NM}"
            "-DPROGRAM=$<TARGET_FILE:ngui_messaging_only>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/messaging_only/check_symbols.cmake")
    set_tests_properties(MessagingOnly.LinksNoToolkit PROPERTIES TIMEOUT 60)
endif()
set_tests_properties(MessagingOnly.Runs PROPERTIES TIMEOUT 60)

# --- The core library ---------------------------------------------------------
# The tests of the vector icon renderer (vcpkg feature svg) need it.
file(GLOB apiSources RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS api/*.cpp)
if(NOT TARGET ngui::svg)
    list(FILTER apiSources EXCLUDE REGEX
        "/(alert_icon|media_queries|notification_icon|svg_cursor)_test\\.cpp$")
endif()
libngui_tests_add(api SOURCES ${apiSources})
foreach(group IN ITEMS gfx layout look platform test)
    file(GLOB_RECURSE sources RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
        ${group}/*_test.cpp)
    libngui_tests_add(${group} SOURCES ${sources})
endforeach()

# --- The text subsystem with its bundled fonts (vcpkg feature text) ------------
if(TARGET ngui::text)
    file(GLOB sources RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS text/*_test.cpp)
    set(libraries)
    if(APPLE)
        # core_text_source_test.cpp registers a font itself
        list(APPEND libraries "-framework CoreText" "-framework CoreFoundation")
    endif()
    libngui_tests_add(text SOURCES ${sources} LIBRARIES ${libraries})
endif()

# --- Skia (vcpkg feature skia): the backend and a smoke test of the port --------
if(TARGET ngui::skia)
    # Imported targets are visible in the directory of their find_package
    # only; the smoke test uses Skia directly.
    if(NOT TARGET unofficial::skia::skia)
        find_package(unofficial-skia CONFIG REQUIRED)
    endif()
    set(sources skia/be_look_skia_test.cpp skia/flat_look_skia_test.cpp skia/haiku_look_skia_test.cpp
        skia/look_skia_test.cpp
        skia/skia_backend_test.cpp skia/skia_blending_test.cpp skia/skia_smoke_test.cpp)
    # Skia for the smoke test. A static ngui::skia brings the library, which
    # comes once (Apple's ld warns about an archive twice), so the test takes
    # only its headers; a shared one keeps Skia's symbols to itself.
    get_target_property(skiaType ngui::skia TYPE)
    if(skiaType STREQUAL "SHARED_LIBRARY")
        set(libraries unofficial::skia::skia)
    else()
        set(libraries $<COMPILE_ONLY:unofficial::skia::skia>)
    endif()
    # The GPU surface (phase G) over an OpenGL context of EGL, where there is
    # EGL (Mesa's llvmpipe in the CI; the test skips without a context).
    # FindOpenGL makes OpenGL::EGL only with glvnd's libOpenGL, which the
    # test does not need: EGL alone loads the functions of OpenGL.
    find_path(LIBNGUI_EGL_INCLUDE_DIR EGL/egl.h)
    find_library(LIBNGUI_EGL_LIBRARY EGL)
    set(useEgl OFF)
    if(LIBNGUI_EGL_INCLUDE_DIR AND LIBNGUI_EGL_LIBRARY AND TARGET ngui::text)
        list(APPEND sources skia/skia_gpu_test.cpp)
        list(APPEND libraries "${LIBNGUI_EGL_LIBRARY}")
        set(useEgl ON)
    endif()
    # Text drawn with the bundled fonts (vcpkg feature text).
    if(TARGET ngui::text)
        list(APPEND sources skia/pdf_document_test.cpp skia/skia_print_test.cpp skia/text_skia_test.cpp
            skia/text_skia_containers_test.cpp skia/text_skia_controls_test.cpp skia/text_skia_views_test.cpp
            skia/snapshot_skia_test.cpp skia/window_frame_skia_test.cpp)
    endif()
    libngui_tests_add(skia SOURCES ${sources} LIBRARIES ${libraries})
    if(useEgl)
        target_include_directories(libngui-tests.skia SYSTEM PRIVATE "${LIBNGUI_EGL_INCLUDE_DIR}")
    endif()
    # What a PDF shows and says, read by poppler where it is installed.
    find_program(LIBNGUI_PDFTOPPM pdftoppm)
    find_program(LIBNGUI_PDFTOTEXT pdftotext)
    if(LIBNGUI_PDFTOPPM)
        target_compile_definitions(libngui-tests.skia PRIVATE LIBNGUI_TEST_PDFTOPPM="${LIBNGUI_PDFTOPPM}")
    endif()
    if(LIBNGUI_PDFTOTEXT)
        target_compile_definitions(libngui-tests.skia
            PRIVATE LIBNGUI_TEST_PDFTOTEXT="${LIBNGUI_PDFTOTEXT}")
    endif()
    # A stand-in for libcups, loaded by the print service in its place.
    if(TARGET ngui::text AND NOT WIN32)
        add_library(ngui_fake_cups MODULE print/fake_cups.cpp)
        # links no part of NewGUI, so C++23 is its own
        target_compile_features(ngui_fake_cups PRIVATE cxx_std_23)
        add_dependencies(libngui-tests.skia ngui_fake_cups)
        target_compile_definitions(libngui-tests.skia
            PRIVATE LIBNGUI_TEST_FAKE_CUPS="$<TARGET_FILE:ngui_fake_cups>")
    endif()
    # The alert's type icon (vcpkg feature svg).
    if(TARGET ngui::svg)
        target_compile_definitions(libngui-tests.skia PRIVATE LIBNGUI_TEST_WITH_SVG=1)
    endif()
endif()

# --- Blend2D (vcpkg feature blend2d) ----------------------------------------------
# The backend's own tests, and with Skia the comparison of both (conformance
# level C1x).
if(TARGET ngui::blend2d)
    set(sources blend2d/blend2d_backend_test.cpp)
    if(TARGET ngui::skia AND TARGET ngui::text)
        list(APPEND sources blend2d/cross_backend_test.cpp)
    endif()
    libngui_tests_add(blend2d SOURCES ${sources} LIBRARIES ngui::blend2d)
endif()

# --- SDL3 (vcpkg feature sdl3) ------------------------------------------------------
# The platform with SDL visible (libngui_sdl3_exposed, in-tree only): the
# tests look at SDL's windows and events themselves, with SDL's offscreen
# video driver, so that they run without a display.
if(TARGET libngui_sdl3_exposed)
    if(NOT TARGET SDL3::SDL3)
        find_package(SDL3 CONFIG REQUIRED)
    endif()
    set(sources sdl3/sdl_platform_test.cpp sdl3/sdl_window_test.cpp)
    set(libraries libngui_sdl3_exposed
        # SDL's headers; the library comes once, through libngui_sdl3_exposed.
        $<COMPILE_ONLY:SDL3::SDL3>)
    # GPU windows (phase G) render with Skia
    if(TARGET ngui::skia)
        list(APPEND sources sdl3/sdl_gpu_test.cpp)
    endif()
    # NSAccessibility through SDL's Cocoa windows, asked as VoiceOver asks
    # (vcpkg feature accessibility).
    if(LIBNGUI_WITH_ACCESSKIT AND APPLE)
        list(APPEND sources sdl3/sdl_cocoa_accessibility_test.mm)
    endif()
    # The windows' Z order (BWindow::SendBehind()) on Windows.
    if(WIN32)
        list(APPEND sources sdl3/win_stacking_test.cpp)
        list(APPEND libraries ole32 shell32)
    endif()
    # ... on X11 (XDND): the test is the other program, with Xlib of its own,
    # XTest for the mouse and XFixes for the cursor shown. They need an X
    # server (Xvfb in the CI) and are skipped without one.
    if(UNIX AND NOT APPLE)
        find_package(X11)
        if(X11_FOUND AND X11_Xtst_FOUND AND X11_Xfixes_FOUND AND LIBNGUI_XLIB_INCLUDE_DIR)
            list(APPEND sources sdl3/sdl_x11_drag_drop_test.cpp sdl3/sdl_x11_drag_source_test.cpp
                sdl3/sdl_x11_window_test.cpp sdl3/sdl_x11_platform_test.cpp)
            list(APPEND libraries X11::X11 X11::Xtst X11::Xfixes)
        endif()
        # The desktop's notifications on Linux: the test is the
        # notification server, with libdbus of its own; and the desktop's
        # colors with SDL's X11 driver. They need a session bus
        # (dbus-run-session in the CI) and are skipped without one.
        # In-tree the package's directory has already found it.
        if(NOT TARGET dbus-1)
            find_package(DBus1 CONFIG QUIET)
        endif()
        if(TARGET dbus-1)
            list(APPEND sources sdl3/dbus_notifications_test.cpp sdl3/sdl_x11_theme_test.cpp)
            list(APPEND libraries dbus-1)
        endif()
    endif()
    # The application's menu bar and the windows' order on
    # macOS, with SDL's Cocoa windows (Objective-C++, with ARC).
    if(APPLE)
        list(APPEND sources sdl3/sdl_cocoa_menu_bar_test.mm sdl3/sdl_cocoa_stacking_test.mm)
    endif()
    # The X11 tests take the real display, and one of them its compositor
    # selection (libngui.platform.sdl3.linux.sdl_x11_frames.test): they run one at
    # a time.
    libngui_tests_add(sdl3 SOURCES ${sources} LIBRARIES ${libraries}
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen" RESOURCE_LOCK display)
    if(LIBNGUI_WITH_ACCESSKIT)
        target_compile_definitions(libngui-tests.sdl3 PRIVATE LIBNGUI_WITH_ACCESSKIT=1)
    endif()
endif()

# ngui::sdl3 as applications get it, where SDL is hidden in it
# (../cmake/libngui-sdl3.cmake): it works, and a program that calls SDL itself
# (ngui_sdl3_probe, built by the test) does not link.
if(TARGET libngui_sdl3)
    add_executable(ngui_sdl3_probe EXCLUDE_FROM_ALL sdl3_hidden/calls_sdl.cpp)
    target_link_libraries(ngui_sdl3_probe PRIVATE ngui::sdl3)
    libngui_tests_add(sdl3_hidden SOURCES sdl3_hidden/sdl_hidden_test.cpp
        LIBRARIES ngui::sdl3
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen")
    target_compile_definitions(libngui-tests.sdl3_hidden
        PRIVATE
            "LIBNGUI_TEST_CMAKE=\"${CMAKE_COMMAND}\""
            # cmake --build starts at the root of the build tree, also
            # when the tests are a subdirectory of a workspace's build
            "LIBNGUI_TEST_BUILD_DIR=\"${CMAKE_BINARY_DIR}\"")  # LAY-6: build tree root
endif()
