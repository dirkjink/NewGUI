# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# Unit tests (*.test.cpp, *.test.mm next to the code) exercise internals:
# they include private headers. One GoogleTest executable each
# (CONVENTION.md, section N5.1), with the test kit's main; the
# shared helpers come from tests/ (support/, look/, sdl3/). Static
# configurations only, as in the template.
# Included by the package's CMakeLists.txt in every build: the functional
# tests (tests/CMakeLists.txt) and the fuzz targets use what is set here.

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

include(cmake/libngui-platform-config-tests.cmake)
libngui_add_unit_test(libngui/widgets/file_panel.test.cpp)
libngui_add_unit_test(libngui/looper.test.cpp)
libngui_add_unit_test(libngui/sound/sound_environment.test.cpp)
libngui_add_unit_test(libngui/cursor.test.cpp)
libngui_add_unit_test(libngui/private/foundation/decimal_text.test.cpp)
libngui_add_unit_test(libngui/private/foundation/environment.test.cpp)
libngui_add_unit_test(libngui/private/foundation/utf8_text.test.cpp)
libngui_add_unit_test(libngui/platform/private/drag_data.test.cpp)
libngui_add_unit_test(libngui/platform/private/mime_type_names.test.cpp)
libngui_add_unit_test(libngui/platform/private/notification_parts.test.cpp)
libngui_add_unit_test(libngui/window/window_frame_tracking.test.cpp)
libngui_add_unit_test(libngui/window/window_snapshot.test.cpp)
libngui_add_unit_test(libngui/widgets/menu.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_bar.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_field.test.cpp)
libngui_add_unit_test(libngui/widgets/menu_scrolling.test.cpp)
libngui_add_unit_test(libngui/widgets/pop_up_menu.test.cpp)
libngui_add_unit_test(libngui/widgets/private/text_selection.test.cpp)
libngui_add_unit_test(libngui/widgets/private/text_style.test.cpp)
if(TARGET ngui::text)
    libngui_add_unit_test(libngui/text/named_instances.test.cpp)
endif()
libngui_add_unit_test(libngui/text/role_fonts.test.cpp)
libngui_add_unit_test(libngui/text/truncate_string.test.cpp)
libngui_add_unit_test(libngui/look/brightness.test.cpp)
libngui_add_unit_test(libngui/look/pixel_drawing.test.cpp)
libngui_add_unit_test(libngui/look/shared_parts.test.cpp)
libngui_add_unit_test(libngui/look/window_frame_geometry.test.cpp)
libngui_add_unit_test(libngui/look/window_frames.test.cpp)
libngui_add_unit_test(libngui/gfx/private/color_conversion.test.cpp)
libngui_add_unit_test(libngui/gfx/display_list.test.cpp)
libngui_add_unit_test(libngui/gfx/display_list_deserialize.test.cpp)
libngui_add_unit_test(libngui/gfx/dump/dump.test.cpp)
libngui_add_unit_test(libngui/gfx/private/pixel_line.test.cpp)
libngui_add_unit_test(libngui/gfx/svg_export/svg_export.test.cpp)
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
    libngui_add_unit_test(libngui/look/pixel_drawing_skia.test.cpp)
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
    libngui_add_unit_test(libngui/platform/sdl3/main_thread_queue.test.cpp)
    # The player of the interface sounds (ADR-163), with devices of the tests'
    # own; under Linux also with a stand-in for libpulse-simple.
    if(LIBNGUI_WITH_SOUND)
        libngui_add_unit_test(libngui/platform/sdl3/sound_worker.test.cpp
            LIBRARIES ${libngui_sdl3_test_libraries}
            ENVIRONMENT ${libngui_sdl3_test_environment})
        if(WIN32)
            libngui_add_unit_test(libngui/platform/sdl3/windows/win_sound_setting.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} advapi32
                ENVIRONMENT ${libngui_sdl3_test_environment})
        elseif(APPLE)
            libngui_add_unit_test(libngui/platform/sdl3/macos/mac_sound_setting.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries}
                ENVIRONMENT ${libngui_sdl3_test_environment})
        else()
            libngui_add_unit_test(libngui/platform/sdl3/linux/pulse_output.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries}
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(TARGET libngui.platform.sdl3.linux.pulse_output.test)
                foreach(stand_in IN ITEMS ngui_fake_pulse ngui_fake_pulse_incomplete)
                    add_library(${stand_in} MODULE tests/sdl3/fake_pulse.cpp)
                    # links no part of NewGUI, so C++23 is its own
                    target_compile_features(${stand_in} PRIVATE cxx_std_23)
                    add_dependencies(libngui.platform.sdl3.linux.pulse_output.test ${stand_in})
                endforeach()
                target_compile_definitions(ngui_fake_pulse_incomplete PRIVATE FAKE_PULSE_INCOMPLETE=1)
                target_compile_definitions(libngui.platform.sdl3.linux.pulse_output.test PRIVATE
                    LIBNGUI_TEST_FAKE_PULSE="$<TARGET_FILE:ngui_fake_pulse>"
                    LIBNGUI_TEST_FAKE_PULSE_INCOMPLETE="$<TARGET_FILE:ngui_fake_pulse_incomplete>")
            endif()
        endif()
    endif()
    libngui_add_unit_test(libngui/platform/sdl3/sdl_events.test.cpp
        LIBRARIES ${libngui_sdl3_test_libraries}
        ENVIRONMENT ${libngui_sdl3_test_environment})
    libngui_add_unit_test(libngui/platform/sdl3/interface_scale.test.cpp
        LIBRARIES ${libngui_sdl3_test_libraries}
        ENVIRONMENT ${libngui_sdl3_test_environment})
    # the bridge to AccessKit (vcpkg feature accessibility)
    if(LIBNGUI_WITH_ACCESSKIT)
        libngui_add_unit_test(libngui/platform/sdl3/accesskit_bridge.test.cpp
            LIBRARIES ${libngui_sdl3_test_libraries}
                $<COMPILE_ONLY:unofficial::accesskit-c::accesskit>
            ENVIRONMENT ${libngui_sdl3_test_environment})
    endif()
    # Drag & drop, notifications and the accent color
    # on Windows.
    if(WIN32)
        foreach(test IN ITEMS ole_drag_drop win_notifications win_accent)
            libngui_add_unit_test(libngui/platform/sdl3/windows/${test}.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} ole32 shell32
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
    # The frames and the drags on X11: they need an X server (Xvfb in the CI) and are
    # skipped without one.
    if(UNIX AND NOT APPLE)
        find_package(X11)
        if(X11_FOUND AND X11_Xext_FOUND AND LIBNGUI_XLIB_INCLUDE_DIR)
            foreach(test IN ITEMS sdl_x11_frames sdl_x11_silent_peers)
                libngui_add_unit_test(libngui/platform/sdl3/linux/${test}.test.cpp
                    LIBRARIES ${libngui_sdl3_test_libraries} X11::X11 X11::Xext
                    ENVIRONMENT ${libngui_sdl3_test_environment}
                    RESOURCE_LOCK display)
            endforeach()
        endif()
        # Where transparent windows take the mouse under Wayland: the test is
        # the compositor, in its own process (libwayland-server).
        find_library(LIBNGUI_WAYLAND_SERVER_LIBRARY wayland-server)
        find_library(LIBNGUI_WAYLAND_CLIENT_LIBRARY wayland-client)
        if(LIBNGUI_WAYLAND_INCLUDE_DIR AND LIBNGUI_WAYLAND_SERVER_LIBRARY
                AND LIBNGUI_WAYLAND_CLIENT_LIBRARY)
            libngui_add_unit_test(libngui/platform/sdl3/linux/wayland_input_shape.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries}
                    ${LIBNGUI_WAYLAND_SERVER_LIBRARY} ${LIBNGUI_WAYLAND_CLIENT_LIBRARY}
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(TARGET libngui.platform.sdl3.linux.wayland_input_shape.test)
                target_include_directories(libngui.platform.sdl3.linux.wayland_input_shape.test
                    SYSTEM PRIVATE "${LIBNGUI_WAYLAND_INCLUDE_DIR}")
                target_compile_definitions(libngui.platform.sdl3.linux.wayland_input_shape.test
                    PRIVATE LIBNGUI_WITH_WAYLAND_INPUT_SHAPE=1)
            endif()
        endif()
        # The desktop's accent color through its portal and
        # AccessKit's adapter on the accessibility bus: the tests need a
        # session bus (dbus-run-session in the CI) and are skipped without one.
        if(TARGET dbus-1)
            libngui_add_unit_test(libngui/platform/sdl3/linux/dbus_accent.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                ENVIRONMENT ${libngui_sdl3_test_environment})
            libngui_add_unit_test(libngui/platform/sdl3/linux/dbus_system_fonts.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(LIBNGUI_WITH_SOUND)
                libngui_add_unit_test(libngui/platform/sdl3/linux/dbus_sound_setting.test.cpp
                    LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                    ENVIRONMENT ${libngui_sdl3_test_environment})
            endif()
            if(LIBNGUI_WITH_ACCESSKIT)
                libngui_add_unit_test(libngui/platform/sdl3/linux/dbus_accesskit.test.cpp
                    LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                    ENVIRONMENT ${libngui_sdl3_test_environment})
            endif()
        endif()
    endif()
    # Drag & drop, notifications and the accent color on macOS, with SDL's
    # Cocoa windows (Objective-C++, with ARC).
    if(APPLE)
        foreach(test IN ITEMS sdl_cocoa_drag_drop sdl_cocoa_notifications sdl_cocoa_accent)
            libngui_add_unit_test(libngui/platform/sdl3/macos/${test}.test.mm
                LIBRARIES ${libngui_sdl3_test_libraries}
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
endif()
