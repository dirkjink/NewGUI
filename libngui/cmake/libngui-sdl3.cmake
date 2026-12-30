# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# The SDL3 platform, its own library: SDL headers appear in its
# sources only. libngui_sdl3_exposed is the platform as compiled, beside a
# static SDL whose functions anyone linked with it can call; NewGUI's tests
# of the platform use it. Applications get ngui::sdl3 (below).
# Included by the package's CMakeLists.txt with LIBNGUI_WITH_SDL3. The only
# place that links SDL (ADR-072, .github/scripts/check-sdl-boundary.py).

find_package(SDL3 CONFIG REQUIRED)
add_library(libngui_sdl3_exposed STATIC)
target_sources(libngui_sdl3_exposed
    PRIVATE
        libngui/platform/sdl3/cursor_cache.cpp
        libngui/platform/sdl3/sdl_events.cpp
        libngui/platform/sdl3/sdl_gpu.cpp
        libngui/platform/sdl3/sdl_native_window.cpp
        libngui/platform/sdl3/sdl_platform.cpp
        libngui/platform/sdl3/sdl_platform_services.cpp
        libngui/platform/sdl3/sdl_window.cpp
    PUBLIC FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        libngui/platform/sdl_platform.hpp
        libngui/platform/sdl_sound_player.hpp)
target_link_libraries(libngui_sdl3_exposed
    PUBLIC
        ngui::ngui
    PRIVATE
        SDL3::SDL3)
# Drag & drop with other programs on Windows (OLE) and the
# system's notifications there (Shell_NotifyIcon), its accent
# color (the registry) and the windows' Z order
# (Window::send_behind(); SetWindowPos); where transparent windows take
# the mouse is SDL's shape there.
if(WIN32)
    target_sources(libngui_sdl3_exposed PRIVATE
        libngui/platform/sdl3/windows/ole_drag_drop.cpp
        libngui/platform/sdl3/windows/win_notifications.cpp
        libngui/platform/sdl3/windows/win_accent.cpp
        libngui/platform/sdl3/windows/win_system_fonts.cpp
        libngui/platform/sdl3/windows/win_stacking.cpp
        libngui/platform/sdl3/null/null_input_shape.cpp)
    target_link_libraries(libngui_sdl3_exposed PRIVATE ole32 shell32 uuid)
endif()
# ... and on X11 (XDND, and the windows' order); Xlib's headers only,
# the library comes with dlopen() as SDL loads it. Without the headers
# neither (system_drag_drop.hpp, window_stacking.hpp).
if(UNIX AND NOT APPLE)
    find_path(LIBNGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
    if(LIBNGUI_XLIB_INCLUDE_DIR)
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/linux/x11_drag_drop.cpp
            libngui/platform/sdl3/linux/x11_drag_source.cpp
            libngui/platform/sdl3/linux/x11_windows.cpp
            libngui/platform/sdl3/linux/x11_drop_target.cpp)
        target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE "${LIBNGUI_XLIB_INCLUDE_DIR}")
        # for has_transparent_windows(): whether X11 has a compositing manager
        target_compile_definitions(libngui_sdl3_exposed PRIVATE LIBNGUI_WITH_XLIB=1)
        target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
    else()
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/null/null_drag_drop.cpp
            libngui/platform/sdl3/null/null_stacking.cpp)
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
    target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/linux/linux_input_shape.cpp)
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
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/linux/dbus.cpp
            libngui/platform/sdl3/linux/dbus_notifications.cpp
            libngui/platform/sdl3/linux/dbus_accent.cpp
            libngui/platform/sdl3/linux/dbus_system_fonts.cpp)
        target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
            "$<TARGET_PROPERTY:dbus-1,INTERFACE_INCLUDE_DIRECTORIES>")
        target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
    else()
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/null/null_notifications.cpp
            libngui/platform/sdl3/null/null_accent.cpp
            libngui/platform/sdl3/null/null_system_fonts.cpp)
    endif()
endif()
# The stand-ins above are chosen where a header is missing, which no CI
# job lacks, and that of AccessKit (below) without its option: compiled here where they are not, so that they keep up with
# their interfaces. No program links them.
if(UNIX AND NOT APPLE AND BUILD_TESTING)
    add_library(libngui_sdl3_stand_ins OBJECT
        libngui/platform/sdl3/null/null_accent.cpp
        libngui/platform/sdl3/null/null_accesskit_bridge.cpp
        libngui/platform/sdl3/null/null_drag_drop.cpp
        libngui/platform/sdl3/null/null_input_shape.cpp
        libngui/platform/sdl3/null/null_notifications.cpp
        libngui/platform/sdl3/null/null_sound_player.cpp
        libngui/platform/sdl3/null/null_sound_setting.cpp
        libngui/platform/sdl3/null/null_stacking.cpp
        libngui/platform/sdl3/null/null_system_fonts.cpp)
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
    set(libngui_cocoa_sources
        libngui/platform/sdl3/macos/cocoa_drag_drop.mm
        libngui/platform/sdl3/macos/cocoa_menu_bar.mm
        libngui/platform/sdl3/macos/cocoa_notifications.mm
        libngui/platform/sdl3/macos/cocoa_accent.mm
        libngui/platform/sdl3/null/null_system_fonts.cpp
        libngui/platform/sdl3/macos/cocoa_stacking.mm
        libngui/platform/sdl3/macos/cocoa_input_shape.mm
        libngui/platform/sdl3/macos/cocoa_materials.mm)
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
else()
    target_sources(libngui_sdl3_exposed PRIVATE
        libngui/platform/sdl3/null/null_accesskit_bridge.cpp)
endif()
# The player of the interface sounds (ADR-163): the sounds of data/sounds/
# embedded as generated sources, the audio of the system and its setting for
# such sounds. The list of sounds matches private/embedded_sounds.hpp.
if(LIBNGUI_WITH_SOUND)
    set(libngui_embedded_sounds)
    foreach(sound IN ITEMS notice warning error done removed limit)
        set(input "${PROJECT_SOURCE_DIR}/data/sounds/${sound}.wav")
        set(output "${PROJECT_BINARY_DIR}/generated/data/sounds/${sound}.wav.cpp")
        add_custom_command(
            OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
                -DNAMESPACE=ngui::platform::details "-DSYMBOL=sound_${sound}"
                -DHEADER=libngui/platform/sdl3/private/embedded_sounds.hpp
                -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            COMMENT "Embedding ${sound}.wav"
            DEPENDS_EXPLICIT_ONLY
            VERBATIM)
        list(APPEND libngui_embedded_sounds "${output}")
    endforeach()
    # clang-tidy skips generated sources (the template's rule QA-12).
    set_source_files_properties(${libngui_embedded_sounds} PROPERTIES SKIP_LINTING ON)
    target_sources(libngui_sdl3_exposed PRIVATE
        ${libngui_embedded_sounds}
        libngui/platform/sdl3/sdl_sound_player.cpp
        libngui/platform/sdl3/sound_worker.cpp)
    if(WIN32)
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/sdl_audio_output.cpp
            libngui/platform/sdl3/windows/win_sound_setting.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE advapi32)
    elseif(APPLE)
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/sdl_audio_output.cpp
            libngui/platform/sdl3/macos/mac_sound_setting.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE "-framework CoreFoundation")
    else()
        target_sources(libngui_sdl3_exposed PRIVATE
            libngui/platform/sdl3/linux/pulse_output.cpp
            $<IF:$<TARGET_EXISTS:dbus-1>,libngui/platform/sdl3/linux/dbus_sound_setting.cpp,libngui/platform/sdl3/null/null_sound_setting.cpp>)
        target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
    endif()
else()
    target_sources(libngui_sdl3_exposed PRIVATE
        libngui/platform/sdl3/null/null_sound_player.cpp)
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
        libngui/platform/sdl_platform.hpp
        libngui/platform/sdl_sound_player.hpp)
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
