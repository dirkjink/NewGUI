# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Small programs that open real windows; built, but not run, in CI.

add_executable(ngui_example_button
    button/main.cpp)
target_link_libraries(ngui_example_button
    PRIVATE
        ngui::sdl3
        ngui::skia
        ngui::svg
        ngui::text)
ngui_configure_target(ngui_example_button)
ngui_strip_in_release(ngui_example_button)
# Blend2D as a second backend to choose with NGUI_BACKEND=blend2d.
if(LIBNGUI_WITH_BLEND2D)
    target_link_libraries(ngui_example_button PRIVATE ngui::blend2d)
    target_compile_definitions(ngui_example_button PRIVATE NGUI_DEMO_WITH_BLEND2D=1)
endif()
# Its translations beside it, where BLocaleRoster::LoadCatalog() looks
# (button/po/*.po, compiled with msgfmt into button/locale).
add_custom_command(TARGET ngui_example_button POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/button/locale"
        "$<TARGET_FILE_DIR:ngui_example_button>/locale"
    VERBATIM)
# Haiku's icons beside it, where it points BIconUtils::SetSystemIconDirectory()
# (icons/haiku, the SVGs of data/icons/haiku/svg): those NewGUI does not build
# in, for its pages of icons and files.
add_custom_command(TARGET ngui_example_button POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${PROJECT_SOURCE_DIR}/data/icons/haiku/svg"
        "$<TARGET_FILE_DIR:ngui_example_button>/icons/haiku"
    VERBATIM)
