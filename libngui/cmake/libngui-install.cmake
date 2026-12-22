# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Installation and package export. Included by the package's CMakeLists.txt
# after every library, when libngui_installed_targets is complete.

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
