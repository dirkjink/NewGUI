# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# Installation and package export. Included by the package's CMakeLists.txt
# after every library, when libngui_installed_targets is complete.

# Every library that is built, with its public headers; the configuration
# file finds again the dependencies that whoever links them needs, below
# (cmake/libngui-config.cmake.in).
install(TARGETS ${libngui_installed_targets} EXPORT libngui-targets
    FILE_SET HEADERS
    FILE_SET generated)
install(EXPORT libngui-targets
    NAMESPACE ngui::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui)

# libngui_links_shared(<variable> <target>): whether <target>, a dependency, is
# a shared library or brings one along.
function(libngui_links_shared variable target)
    set(pending ${target})
    set(seen)
    set(${variable} FALSE PARENT_SCOPE)
    while(pending)
        list(POP_FRONT pending item)
        # $<LINK_ONLY:...> around a private dependency of a static library
        string(REGEX REPLACE "^\\$<LINK_ONLY:(.*)>$" "\\1" item "${item}")
        if(NOT TARGET "${item}" OR item IN_LIST seen)
            continue()
        endif()
        list(APPEND seen "${item}")
        get_target_property(type "${item}" TYPE)
        if(type STREQUAL "SHARED_LIBRARY")
            set(${variable} TRUE PARENT_SCOPE)
            return()
        endif()
        get_target_property(links "${item}" INTERFACE_LINK_LIBRARIES)
        if(links)
            list(APPEND pending ${links})
        endif()
    endwhile()
endfunction()

# libngui_needs_package(<library> <package> <target>...): the configuration
# file finds <package>, whose <target>s the installed <library> links
# privately, if a program that links <library> needs it: a static library
# leaves its dependencies to the program; a shared one has the static ones in
# it, and the linker still looks for the shared ones.
set(LIBNGUI_NEEDED_PACKAGES)
function(libngui_needs_package library package)
    if(NOT library IN_LIST libngui_installed_targets)
        return()
    endif()
    get_target_property(type ${library} TYPE)
    set(needed FALSE)
    if(type STREQUAL "STATIC_LIBRARY")
        set(needed TRUE)
    else()
        foreach(target IN LISTS ARGN)
            libngui_links_shared(shared ${target})
            if(shared)
                set(needed TRUE)
            endif()
        endforeach()
    endif()
    if(needed)
        list(APPEND LIBNGUI_NEEDED_PACKAGES ${package})
        set(LIBNGUI_NEEDED_PACKAGES ${LIBNGUI_NEEDED_PACKAGES} PARENT_SCOPE)
    endif()
endfunction()
libngui_needs_package(libngui_skia unofficial-skia unofficial::skia::skia)
libngui_needs_package(libngui_blend2d blend2d blend2d::blend2d)
libngui_needs_package(libngui_text harfbuzz harfbuzz::harfbuzz)
libngui_needs_package(libngui_text libunibreak libunibreak::libunibreak)
libngui_needs_package(libngui_text SheenBidi SheenBidi::SheenBidi)
libngui_needs_package(libngui_svg lunasvg lunasvg::lunasvg)
libngui_needs_package(libngui_testkit PNG PNG::PNG)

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
# The licenses: NewGUI's, the notices for the code and icons of others in the
# libraries, and those of the fonts embedded in ngui::text. Their licenses
# want them in every copy (ADR-158).
install(FILES LICENSE LICENSE-THIRD-PARTY.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libngui)
if(LIBNGUI_WITH_TEXT)
    install(FILES data/fonts/OFL.txt data/fonts/LICENSE-Liberation.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libngui)
endif()
