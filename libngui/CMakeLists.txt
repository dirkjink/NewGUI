# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# The library package libngui (P1204R0): the core library ngui::ngui and the
# optional libraries next to it (Skia, Blend2D, text, SVG, SDL3, test kit),
# their unit tests and fuzz targets next to the code, the functional tests
# in tests/, the examples and benchmarks. Builds on its own or as part of
# the workspace (../CMakeLists.txt).
cmake_minimum_required(VERSION 3.28...4.4)

# In-source builds would drop generated headers (Version.hpp, export.hpp)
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

project(libngui VERSION 0.1.0
    DESCRIPTION "Cross-platform C++ UI toolkit inspired by the Haiku Interface Kit"
    HOMEPAGE_URL "https://github.com/dirkjink/NewGUI"
    LANGUAGES CXX)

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
# the benchmarks) nothing needs GoogleTest.
option(LIBNGUI_BUILD_TESTKIT "Build the test kit (ngui::testkit, ngui::testkit_main)" OFF)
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
option(LIBNGUI_BUILD_EXAMPLES "Build the examples (needs Skia, SDL3, the text subsystem and SVG)" OFF)
option(LIBNGUI_BUILD_BENCHMARKS "Build the benchmarks of the CPU path (needs Skia and the text subsystem)" OFF)

# Minimum compilers (CONVENTIONS.md, section 1). Clang 17 and 18 do get
# C++23, but not std::expected from libstdc++, so they fail later with less
# helpful errors.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
    message(FATAL_ERROR "NewGUI requires GCC 13 or newer")
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19)
    message(FATAL_ERROR "NewGUI requires Clang 19 or newer")
endif()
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
configure_file(libngui/Version.hpp.in "${PROJECT_BINARY_DIR}/libngui/Version.hpp" @ONLY)

# The system icons NewGUI shows itself, Haiku's (data/icons/haiku/svg/),
# embedded as generated sources; drawn by the vector icon renderer
# (ngui::svg). The list matches kSystemIcons in IconUtils.cpp.
set(libngui_embedded_icons)
foreach(icon IN ITEMS
        "Alert_Info|kAlertInfo"
        "Alert_Idea|kAlertIdea"
        "Alert_Warning|kAlertWarning"
        "Alert_Stop|kAlertStop"
        "Notify_Notice|kNotifyNotice"
        "Notify_Achtung|kNotifyAchtung"
        "Notify_Danger|kNotifyDanger")
    string(REPLACE "|" ";" parts "${icon}")
    list(GET parts 0 file)
    list(GET parts 1 symbol)
    set(input "${PROJECT_SOURCE_DIR}/data/icons/haiku/svg/${file}.svg")
    set(output "${PROJECT_BINARY_DIR}/icons/${file}.cpp")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
            "-DSYMBOL=${symbol}" -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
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
    SOVERSION ${PROJECT_VERSION_MAJOR}
    # Look plugins link libngui statically (specification 18.6), so it is
    # position independent; they are loaded with dlopen() (CMAKE_DL_LIBS).
    POSITION_INDEPENDENT_CODE ON
    # Only what is marked NGUI_EXPORT leaves a shared library, on Linux and
    # macOS as with a Windows DLL: a missing mark shows on every platform,
    # not only in the Windows build (ADR-131).
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
# NGUI_EXPORT in <libngui/Export.hpp>; static builds define
# NGUI_STATIC_DEFINE for everyone who links them, the macro is then empty.
generate_export_header(libngui
    BASE_NAME ngui
    EXPORT_FILE_NAME "${PROJECT_BINARY_DIR}/libngui/Export.hpp")

# All file sets are created here, in the package root, with explicit base
# dirs, so that the headers install with their <libngui/...> prefix.
target_sources(libngui
    PRIVATE
        ${libngui_embedded_icons}
        libngui/AbstractLayout.cpp
        libngui/AbstractLayoutItem.cpp
        libngui/AbstractSpinner.cpp
        libngui/Accessibility.cpp
        libngui/Alert.cpp
        libngui/Application.cpp
        libngui/Bitmap.cpp
        libngui/Box.cpp
        libngui/Button.cpp
        libngui/CardLayout.cpp
        libngui/ChannelControl.cpp
        libngui/ChannelSlider.cpp
        libngui/CheckBox.cpp
        libngui/Clipboard.cpp
        libngui/Clock.cpp
        libngui/ColorControl.cpp
        libngui/ColorConversion.cpp
        libngui/ColorWell.cpp
        libngui/ColumnListView.cpp
        libngui/ColumnListViewViews.cpp
        libngui/ColumnTypes.cpp
        libngui/Control.cpp
        libngui/ControlIcon.cpp
        libngui/ControlLook.cpp
        libngui/Cursor.cpp
        libngui/DecimalSpinner.cpp
        libngui/DragData.cpp
        libngui/Environment.cpp
        libngui/Error.cpp
        libngui/FilePanel.cpp
        libngui/Font.cpp
        libngui/FrameTrace.cpp
        libngui/GridLayout.cpp
        libngui/GroupLayout.cpp
        libngui/Handler.cpp
        libngui/Hsl.cpp
        libngui/IconUtils.cpp
        libngui/Invoker.cpp
        libngui/Layout.cpp
        libngui/LayoutContext.cpp
        libngui/LayoutItem.cpp
        libngui/LayoutUtils.cpp
        libngui/LayoutViews.cpp
        libngui/ListItem.cpp
        libngui/ListView.cpp
        libngui/Locker.cpp
        libngui/LookPlugins.cpp
        libngui/LookRegistry.cpp
        libngui/Looper.cpp
        libngui/LooperPort.cpp
        libngui/Menu.cpp
        libngui/MenuBar.cpp
        libngui/MenuField.cpp
        libngui/MenuFieldBar.cpp
        libngui/MenuItem.cpp
        libngui/MenuSymbols.cpp
        libngui/MenuTracker.cpp
        libngui/Message.cpp
        libngui/MessageFilter.cpp
        libngui/MessageRunner.cpp
        libngui/Messenger.cpp
        libngui/MimeTable.cpp
        libngui/MimeType.cpp
        libngui/Notification.cpp
        libngui/OptionControl.cpp
        libngui/OptionPopUp.cpp
        libngui/OutlineListView.cpp
        libngui/Palette.cpp
        libngui/Picture.cpp
        libngui/PictureButton.cpp
        libngui/Polygon.cpp
        libngui/PopUpMenu.cpp
        libngui/PrintJob.cpp
        libngui/PrintPanels.cpp
        libngui/ProcessInfo.cpp
        libngui/PropertyInfo.cpp
        libngui/RadioButton.cpp
        libngui/ScrollBar.cpp
        libngui/ScrollView.cpp
        libngui/SeparatorView.cpp
        libngui/Shape.cpp
        libngui/Slider.cpp
        libngui/SpaceLayoutItem.cpp
        libngui/Spinner.cpp
        libngui/SplitLayout.cpp
        libngui/SplitView.cpp
        libngui/StatusBar.cpp
        libngui/StringItem.cpp
        libngui/StringView.cpp
        libngui/Switch.cpp
        libngui/TabView.cpp
        libngui/TextControl.cpp
        libngui/TextInput.cpp
        libngui/TextLayout.cpp
        libngui/TextStyleBuffer.cpp
        libngui/TextSystem.cpp
        libngui/TextView.cpp
        libngui/ToolTip.cpp
        libngui/TruncateString.cpp
        libngui/TwoDimensionalLayout.cpp
        libngui/Version.cpp
        libngui/View.cpp
        libngui/ViewLayoutItem.cpp
        libngui/Window.cpp
        libngui/WindowDecorator.cpp
        libngui/compat/CompatView.cpp
        libngui/compat/Point.cpp
        libngui/compat/Rect.cpp
        libngui/decor/Decorator.cpp
        libngui/gfx/Backend.cpp
        libngui/gfx/BackendRegistry.cpp
        libngui/gfx/Canvas.cpp
        libngui/gfx/DisplayList.cpp
        libngui/gfx/DisplayListBuilder.cpp
        libngui/gfx/Dump.cpp
        libngui/gfx/DumpBackend.cpp
        libngui/gfx/ImageRegistry.cpp
        libngui/gfx/LinearGradient.cpp
        libngui/gfx/Path.cpp
        libngui/gfx/PngWriter.cpp
        libngui/gfx/RRect.cpp
        libngui/gfx/Region.cpp
        libngui/gfx/RegionSupport.cpp
        libngui/gfx/SvgExportBackend.cpp
        libngui/layout/CollapsingLayouter.cpp
        libngui/layout/ComplexLayouter.cpp
        libngui/layout/LayoutOptimizer.cpp
        libngui/layout/Layouter.cpp
        libngui/layout/OneElementLayouter.cpp
        libngui/layout/SimpleLayouter.cpp
        libngui/locale/Catalog.cpp
        libngui/locale/Formats.cpp
        libngui/locale/Languages.cpp
        libngui/locale/LocaleRoster.cpp
        libngui/locale/NumberGrouping.cpp
        libngui/locale/PluralForms.cpp
        libngui/looks/be/BeControlLook.cpp
        libngui/looks/be/BeDecorator.cpp
        libngui/looks/be/BeLook.cpp
        libngui/looks/flat/FlatControlLook.cpp
        libngui/looks/flat/FlatDecorator.cpp
        libngui/looks/flat/FlatLook.cpp
        libngui/looks/haiku/HaikuControlLook.cpp
        libngui/looks/haiku/HaikuDecorator.cpp
        libngui/looks/haiku/HaikuLook.cpp
        libngui/platform/CpuPresenter.cpp
        libngui/platform/HeadlessPlatform.cpp
        libngui/platform/PlatformRegistry.cpp
        libngui/record/Recording.cpp
        libngui/remote/Hey.cpp
        libngui/remote/LocalSocket.cpp
        libngui/remote/RemoteControl.cpp
    # The public API and its public-facing details (details/). Base dir is
    # the package root, so the include path is <libngui/...> in the build
    # tree and after installation.
    PUBLIC FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        libngui/AbstractLayout.hpp
        libngui/AbstractLayoutItem.hpp
        libngui/AbstractSpinner.hpp
        libngui/Accessibility.hpp
        libngui/Alert.hpp
        libngui/AppDefs.hpp
        libngui/Application.hpp
        libngui/Autolock.hpp
        libngui/BeLook.hpp
        libngui/Bitmap.hpp
        libngui/Box.hpp
        libngui/Button.hpp
        libngui/CardLayout.hpp
        libngui/CardView.hpp
        libngui/Catalog.hpp
        libngui/ChannelControl.hpp
        libngui/ChannelSlider.hpp
        libngui/CheckBox.hpp
        libngui/Clipboard.hpp
        libngui/Clock.hpp
        libngui/ColorControl.hpp
        libngui/ColorWell.hpp
        libngui/ColumnListView.hpp
        libngui/ColumnTypes.hpp
        libngui/Control.hpp
        libngui/ControlLook.hpp
        libngui/Cursor.hpp
        libngui/DateFormat.hpp
        libngui/DecimalSpinner.hpp
        libngui/Error.hpp
        libngui/FilePanel.hpp
        libngui/Flags.hpp
        libngui/FlatLook.hpp
        libngui/Font.hpp
        libngui/GridLayout.hpp
        libngui/GridView.hpp
        libngui/GroupLayout.hpp
        libngui/GroupView.hpp
        libngui/HaikuLook.hpp
        libngui/Handler.hpp
        libngui/IconUtils.hpp
        libngui/InterfaceDefs.hpp
        libngui/Invoker.hpp
        libngui/Layout.hpp
        libngui/LayoutBuilder.hpp
        libngui/LayoutContext.hpp
        libngui/LayoutItem.hpp
        libngui/LayoutUtils.hpp
        libngui/ListItem.hpp
        libngui/ListView.hpp
        libngui/LocaleRoster.hpp
        libngui/Locker.hpp
        libngui/LookPlugin.hpp
        libngui/LookRegistry.hpp
        libngui/Looper.hpp
        libngui/Material.hpp
        libngui/Menu.hpp
        libngui/MenuBar.hpp
        libngui/MenuField.hpp
        libngui/MenuItem.hpp
        libngui/Message.hpp
        libngui/MessageFilter.hpp
        libngui/MessageRunner.hpp
        libngui/Messenger.hpp
        libngui/MimeType.hpp
        libngui/Notification.hpp
        libngui/NumberFormat.hpp
        libngui/OptionControl.hpp
        libngui/OptionPopUp.hpp
        libngui/OutlineListView.hpp
        libngui/Palette.hpp
        libngui/Picture.hpp
        libngui/PictureButton.hpp
        libngui/Polygon.hpp
        libngui/PopUpMenu.hpp
        libngui/PrintJob.hpp
        libngui/PropertyInfo.hpp
        libngui/RadioButton.hpp
        libngui/Recording.hpp
        libngui/RemoteControl.hpp
        libngui/ScrollBar.hpp
        libngui/ScrollView.hpp
        libngui/SeparatorItem.hpp
        libngui/SeparatorView.hpp
        libngui/Shape.hpp
        libngui/Slider.hpp
        libngui/SpaceLayoutItem.hpp
        libngui/Spinner.hpp
        libngui/SplitView.hpp
        libngui/StatusBar.hpp
        libngui/StringItem.hpp
        libngui/StringView.hpp
        libngui/SupportDefs.hpp
        libngui/Switch.hpp
        libngui/TabView.hpp
        libngui/TextControl.hpp
        libngui/TextLayout.hpp
        libngui/TextSystem.hpp
        libngui/TextView.hpp
        libngui/ToolTip.hpp
        libngui/TwoDimensionalLayout.hpp
        libngui/UnicodeBlock.hpp
        libngui/View.hpp
        libngui/Window.hpp
        libngui/WindowDecorator.hpp
        libngui/details/Hey.hpp
        libngui/gfx/Backend.hpp
        libngui/gfx/BackendRegistry.hpp
        libngui/gfx/Canvas.hpp
        libngui/gfx/Color.hpp
        libngui/gfx/DisplayList.hpp
        libngui/gfx/Dump.hpp
        libngui/gfx/DumpBackend.hpp
        libngui/gfx/ExportBackend.hpp
        libngui/gfx/GlyphRun.hpp
        libngui/gfx/ImageRegistry.hpp
        libngui/gfx/IntRect.hpp
        libngui/gfx/Line.hpp
        libngui/gfx/LinearGradient.hpp
        libngui/gfx/NativeWindow.hpp
        libngui/gfx/Paint.hpp
        libngui/gfx/Path.hpp
        libngui/gfx/Point.hpp
        libngui/gfx/RRect.hpp
        libngui/gfx/Rect.hpp
        libngui/gfx/Region.hpp
        libngui/gfx/Size.hpp
        libngui/gfx/SvgExportBackend.hpp
        libngui/platform/CpuPresenter.hpp
        libngui/platform/HeadlessPlatform.hpp
        libngui/platform/Platform.hpp
        libngui/platform/PlatformRegistry.hpp
    # Generated headers need their own file set: base dirs of one file set
    # must not nest, and the binary dir usually sits below the source dir.
    PUBLIC FILE_SET generated TYPE HEADERS
    BASE_DIRS "${PROJECT_BINARY_DIR}"
    FILES
        "${PROJECT_BINARY_DIR}/libngui/Export.hpp"
        "${PROJECT_BINARY_DIR}/libngui/Version.hpp"
    # Internal headers (private/): usable while building, never installed.
    # The other libraries of this package and the unit tests include them
    # through the base dir of the public file set.
    PRIVATE FILE_SET private TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        libngui/private/ApplicationPrivate.hpp
        libngui/private/ColorConversion.hpp
        libngui/private/ColumnListViewPrivate.hpp
        libngui/private/ControlIcon.hpp
        libngui/private/CursorState.hpp
        libngui/private/DragData.hpp
        libngui/private/Environment.hpp
        libngui/private/FrameTrace.hpp
        libngui/private/Hsl.hpp
        libngui/private/LooperPort.hpp
        libngui/private/MenuFieldBar.hpp
        libngui/private/MenuPrivate.hpp
        libngui/private/MenuSymbols.hpp
        libngui/private/MenuTracker.hpp
        libngui/private/MimeTable.hpp
        libngui/private/PlatformEvent.hpp
        libngui/private/PrintPanels.hpp
        libngui/private/ProcessInfo.hpp
        libngui/private/RemoteSource.hpp
        libngui/private/ScreenFrame.hpp
        libngui/private/ScriptingSupport.hpp
        libngui/private/SplitLayout.hpp
        libngui/private/TextInput.hpp
        libngui/private/TextStyleBuffer.hpp
        libngui/private/ToolTipPopup.hpp
        libngui/private/TruncateString.hpp
        libngui/private/Utf8Path.hpp
        libngui/private/ViewLayoutItem.hpp
        libngui/private/ViewPrivate.hpp
        libngui/private/ViewText.hpp
        libngui/private/WindowList.hpp
        libngui/private/compat/Bitmap.hpp
        libngui/private/compat/CompatView.hpp
        libngui/private/compat/ControlLook.hpp
        libngui/private/compat/Font.hpp
        libngui/private/compat/Gradient.hpp
        libngui/private/compat/InterfaceDefs.hpp
        libngui/private/compat/LayoutUtils.hpp
        libngui/private/compat/Point.hpp
        libngui/private/compat/Rect.hpp
        libngui/private/compat/Region.hpp
        libngui/private/compat/Shape.hpp
        libngui/private/compat/Size.hpp
        libngui/private/compat/String.hpp
        libngui/private/compat/TabView.hpp
        libngui/private/decor/Decorator.hpp
        libngui/private/decor/DrawingEngine.hpp
        libngui/private/gfx/DisplayListBuilder.hpp
        libngui/private/gfx/DumpNumber.hpp
        libngui/private/gfx/PngWriter.hpp
        libngui/private/gfx/RegionSupport.hpp
        libngui/private/layout/CollapsingLayouter.hpp
        libngui/private/layout/ComplexLayouter.hpp
        libngui/private/layout/LayoutOptimizer.hpp
        libngui/private/layout/Layouter.hpp
        libngui/private/layout/OneElementLayouter.hpp
        libngui/private/layout/SimpleLayouter.hpp
        libngui/private/locale/Languages.hpp
        libngui/private/locale/NumberGrouping.hpp
        libngui/private/locale/PluralForms.hpp
        libngui/private/looks/PortedLook.hpp
        libngui/private/looks/be/BeControlLook.hpp
        libngui/private/looks/be/BeDecorator.hpp
        libngui/private/looks/flat/FlatControlLook.hpp
        libngui/private/looks/flat/FlatDecorator.hpp
        libngui/private/looks/haiku/HaikuControlLook.hpp
        libngui/private/looks/haiku/HaikuDecorator.hpp
        libngui/private/platform/sdl3/AccessKit.hpp
        libngui/private/platform/sdl3/AccessKitBridge.hpp
        libngui/private/platform/sdl3/AccessKitTree.hpp
        libngui/private/platform/sdl3/CocoaDragDrop.hpp
        libngui/private/platform/sdl3/CocoaInputShape.hpp
        libngui/private/platform/sdl3/CocoaMaterials.hpp
        libngui/private/platform/sdl3/CocoaMenuBar.hpp
        libngui/private/platform/sdl3/CocoaNotifications.hpp
        libngui/private/platform/sdl3/Dbus.hpp
        libngui/private/platform/sdl3/DbusNotifications.hpp
        libngui/private/platform/sdl3/DropPayload.hpp
        libngui/private/platform/sdl3/FrameHit.hpp
        libngui/private/platform/sdl3/LinuxInputShape.hpp
        libngui/private/platform/sdl3/OleDragDrop.hpp
        libngui/private/platform/sdl3/SdlEvents.hpp
        libngui/private/platform/sdl3/SystemAccent.hpp
        libngui/private/platform/sdl3/WinAccent.hpp
        libngui/private/platform/sdl3/WinNotifications.hpp
        libngui/private/platform/sdl3/WindowStacking.hpp
        libngui/private/platform/sdl3/X11DragDrop.hpp
        libngui/private/print/SystemPrinters.hpp
        libngui/private/record/Recorder.hpp
        libngui/private/remote/LocalSocket.hpp
        libngui/private/remote/RemoteServer.hpp
        libngui/private/svg/IconGamma.hpp
        libngui/private/test/Report.hpp)
ngui_configure_target(libngui)
if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(libngui PUBLIC NGUI_STATIC_DEFINE)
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
# macro NGUI_<NAME>_EXPORT is in <libngui/<file name>>, as NGUI_EXPORT for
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
        SOVERSION ${PROJECT_VERSION_MAJOR}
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
            BASE_NAME ngui_${name}
            EXPORT_FILE_NAME "${exportHeader}")
        target_sources(libngui_${name}
            PUBLIC FILE_SET generated TYPE HEADERS
            BASE_DIRS "${PROJECT_BINARY_DIR}"
            FILES "${exportHeader}")
        get_target_property(type libngui_${name} TYPE)
        if(type STREQUAL "STATIC_LIBRARY")
            target_compile_definitions(libngui_${name} PUBLIC NGUI_${upperName}_STATIC_DEFINE)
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
    libngui_add_library(skia skia EXPORT_HEADER ExportSkia.hpp
        SOURCES
            libngui/gfx/skia/PdfDocument.cpp
            libngui/gfx/skia/SkiaBackend.cpp
            libngui/print/SkiaPrintService.cpp
        HEADERS
            libngui/gfx/SkiaBackend.hpp
            libngui/gfx/PdfDocument.hpp
            libngui/SkiaPrintService.hpp)
    # The print systems: GDI on Windows, CUPS (loaded with dlopen) elsewhere.
    if(WIN32)
        target_sources(libngui_skia PRIVATE libngui/print/GdiPrinters.cpp)
        target_link_libraries(libngui_skia PRIVATE winspool gdi32)
    else()
        target_sources(libngui_skia PRIVATE libngui/print/CupsPrinters.cpp)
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
    libngui_add_library(blend2d blend2d EXPORT_HEADER ExportBlend2D.hpp
        SOURCES
            libngui/gfx/blend2d/Blend2DBackend.cpp
        HEADERS
            libngui/gfx/Blend2DBackend.hpp)
    target_link_libraries(libngui_blend2d PRIVATE blend2d::blend2d)
    list(APPEND libngui_installed_targets libngui_blend2d)
endif()

# --- Text subsystem -----------------------------------------------------------------
# The text subsystem (modules X1 to X5), its own library: HarfBuzz, SheenBidi,
# libunibreak, and the bundled fonts embedded as generated sources
# (data/fonts/).
if(LIBNGUI_WITH_TEXT)
    find_package(harfbuzz CONFIG REQUIRED)
    find_package(libunibreak CONFIG REQUIRED)
    find_package(SheenBidi CONFIG REQUIRED)
    set(libngui_embedded_fonts)
    foreach(font IN ITEMS
            "NotoSans-Regular|kNotoSansRegular"
            "NotoSans-Bold|kNotoSansBold"
            "NotoSansMono-Regular|kNotoSansMonoRegular"
            "LiberationSans-Regular|kLiberationSansRegular"
            "LiberationSans-Bold|kLiberationSansBold"
            "LiberationMono-Regular|kLiberationMonoRegular")
        string(REPLACE "|" ";" parts "${font}")
        list(GET parts 0 file)
        list(GET parts 1 symbol)
        set(input "${PROJECT_SOURCE_DIR}/data/fonts/${file}.ttf")
        set(output "${PROJECT_BINARY_DIR}/fonts/${file}.cpp")
        add_custom_command(
            OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
                "-DSYMBOL=${symbol}" -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            COMMENT "Embedding ${file}.ttf"
            VERBATIM)
        list(APPEND libngui_embedded_fonts "${output}")
    endforeach()
    libngui_add_library(text text EXPORT_HEADER ExportText.hpp
        SOURCES
            libngui/text/CoreTextSource.cpp
            libngui/text/DirectWriteSource.cpp
            libngui/text/FontSource.cpp
            libngui/text/FontTextSystem.cpp
            libngui/text/FontconfigSource.cpp
            ${libngui_embedded_fonts}
        HEADERS
            libngui/text/FontSource.hpp
            libngui/text/FontTextSystem.hpp)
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
# Vector icons (module W7): lunasvg draws SVG into bitmaps, its own library:
# lunasvg headers appear in its sources only.
if(LIBNGUI_WITH_SVG)
    find_package(lunasvg CONFIG REQUIRED)
    libngui_add_library(svg svg EXPORT_HEADER ExportSvg.hpp
        SOURCES
            libngui/svg/IconGamma.cpp
            libngui/svg/LunaSvgRenderer.cpp
            libngui/svg/MediaQueries.cpp
        HEADERS
            libngui/svg/LunaSvgRenderer.hpp
            libngui/svg/MediaQueries.hpp)
    target_link_libraries(libngui_svg PRIVATE lunasvg::lunasvg)
    list(APPEND libngui_installed_targets libngui_svg)
endif()

# --- SDL3 platform ------------------------------------------------------------------
# The SDL3 platform (module P2), its own library: SDL headers appear in its
# sources only. libngui_sdl3_exposed is the platform as compiled, beside a
# static SDL whose functions anyone linked with it can call; NewGUI's tests
# of the platform use it. Applications get ngui::sdl3 (below).
if(LIBNGUI_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(libngui_sdl3_exposed STATIC)
    target_sources(libngui_sdl3_exposed
        PRIVATE
            libngui/platform/sdl3/SdlEvents.cpp
            libngui/platform/sdl3/SdlPlatform.cpp
        PUBLIC FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}"
        FILES
            libngui/platform/SdlPlatform.hpp)
    target_link_libraries(libngui_sdl3_exposed
        PUBLIC
            ngui::ngui
        PRIVATE
            SDL3::SDL3)
    # Drag & drop with other programs on Windows (module P4; OLE) and the
    # system's notifications there (module P5; Shell_NotifyIcon), its accent
    # color (module G6; the registry) and the windows' Z order
    # (BWindow::SendBehind(); SetWindowPos).
    if(WIN32)
        target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/OleDragDrop.cpp
            libngui/platform/sdl3/WinNotifications.cpp libngui/platform/sdl3/WinAccent.cpp
            libngui/platform/sdl3/WinStacking.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE ole32 shell32 uuid)
    endif()
    # ... and on X11 (XDND); Xlib's headers only, the library comes with
    # dlopen() as SDL loads it.
    if(UNIX AND NOT APPLE)
        find_path(NGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
        if(NGUI_XLIB_INCLUDE_DIR)
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/X11DragDrop.cpp)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE "${NGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE NGUI_WITH_X11_DND=1)
            target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
    endif()
    # ... and where transparent windows take the mouse (18.16) under Wayland
    # and X11: the headers of libwayland-client and of the X Shape extension
    # only, the libraries come with dlopen() as SDL loads them.
    if(UNIX AND NOT APPLE)
        find_path(NGUI_WAYLAND_INCLUDE_DIR wayland-client-core.h)
        find_path(NGUI_XSHAPE_INCLUDE_DIR X11/extensions/shape.h)
        if(NGUI_WAYLAND_INCLUDE_DIR OR (NGUI_XSHAPE_INCLUDE_DIR AND NGUI_XLIB_INCLUDE_DIR))
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/LinuxInputShape.cpp)
            target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
        if(NGUI_WAYLAND_INCLUDE_DIR)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "${NGUI_WAYLAND_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE
                NGUI_WITH_WAYLAND_INPUT_SHAPE=1)
        endif()
        if(NGUI_XSHAPE_INCLUDE_DIR AND NGUI_XLIB_INCLUDE_DIR)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "${NGUI_XSHAPE_INCLUDE_DIR}" "${NGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE NGUI_WITH_X11_INPUT_SHAPE=1)
        endif()
    endif()
    # The desktop's notifications on Linux (module P5) and its accent color
    # (module G6, through the portal): D-Bus's headers only, the system's
    # libdbus comes with dlopen() as SDL loads it.
    if(UNIX AND NOT APPLE)
        find_package(DBus1 CONFIG QUIET)
        if(TARGET dbus-1)
            target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/Dbus.cpp
                libngui/platform/sdl3/DbusNotifications.cpp libngui/platform/sdl3/DbusAccent.cpp)
            target_include_directories(libngui_sdl3_exposed SYSTEM PRIVATE
                "$<TARGET_PROPERTY:dbus-1,INTERFACE_INCLUDE_DIRECTORIES>")
            target_compile_definitions(libngui_sdl3_exposed PRIVATE NGUI_WITH_DBUS_NOTIFICATIONS=1)
            target_link_libraries(libngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
    endif()
    # The application's menu bar (module P3), drag & drop with other
    # programs (module P4), the notifications (module P5), the accent color
    # (module G6), the windows' order (BWindow::SendBehind()) and where
    # transparent windows take the mouse (18.16) and the materials behind
    # them (18.20) on macOS; Objective-C++.
    if(APPLE)
        set(libngui_cocoa_sources libngui/platform/sdl3/CocoaDragDrop.mm
            libngui/platform/sdl3/CocoaMenuBar.mm libngui/platform/sdl3/CocoaNotifications.mm
            libngui/platform/sdl3/CocoaAccent.mm libngui/platform/sdl3/CocoaStacking.mm
            libngui/platform/sdl3/CocoaInputShape.mm libngui/platform/sdl3/CocoaMaterials.mm)
        target_sources(libngui_sdl3_exposed PRIVATE ${libngui_cocoa_sources})
        set_source_files_properties(${libngui_cocoa_sources} PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(libngui_sdl3_exposed PRIVATE "-framework AppKit"
            "-framework UniformTypeIdentifiers" "-framework UserNotifications")
    endif()
    # Screen readers through AccessKit (toolkit scope 11.3; vcpkg feature
    # accessibility, overlay port vcpkg-ports/accesskit-c).
    if(LIBNGUI_WITH_ACCESSKIT)
        find_package(unofficial-accesskit-c CONFIG REQUIRED)
        target_sources(libngui_sdl3_exposed PRIVATE libngui/platform/sdl3/AccessKitBridge.cpp)
        target_link_libraries(libngui_sdl3_exposed PRIVATE unofficial::accesskit-c::accesskit)
        target_compile_definitions(libngui_sdl3_exposed PRIVATE NGUI_WITH_ACCESSKIT=1)
    endif()
    ngui_configure_target(libngui_sdl3_exposed)

    # ngui::sdl3 hides SDL from the application (ADR-072): the platform and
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
            libngui/platform/SdlPlatform.hpp)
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
# libpng and GoogleTest, with the fuzz targets and benchmarks, which drive
# windows with it, and for applications with LIBNGUI_BUILD_TESTKIT.
if(BUILD_TESTING AND LIBNGUI_BUILD_TESTS)
    set(libngui_tests ON)
else()
    set(libngui_tests OFF)
endif()
if(libngui_tests OR LIBNGUI_BUILD_TESTKIT OR LIBNGUI_FUZZING OR LIBNGUI_BUILD_BENCHMARKS)
    find_package(PNG REQUIRED)
    libngui_add_library(testkit testkit EXPORT_HEADER ExportTestkit.hpp
        SOURCES
            libngui/test/Driver.cpp
            libngui/test/Image.cpp
            libngui/test/ImageCompare.cpp
            libngui/test/Lint.cpp
            libngui/test/Render.cpp
            libngui/test/Report.cpp
            libngui/test/Snapshot.cpp
        HEADERS
            libngui/test/Driver.hpp
            libngui/test/Image.hpp
            libngui/test/ImageCompare.hpp
            libngui/test/Lint.hpp
            libngui/test/LookCalls.hpp
            libngui/test/Render.hpp
            libngui/test/Snapshot.hpp)
    target_link_libraries(libngui_testkit PRIVATE PNG::PNG)
    list(APPEND libngui_installed_targets libngui_testkit)
endif()
if(libngui_tests OR LIBNGUI_BUILD_TESTKIT)
    # GoogleTest's main plus --update-snapshots.
    find_package(GTest CONFIG REQUIRED)
    libngui_add_library(testkit_main testkit_main
        SOURCES
            libngui/test/GTestMain.cpp
        HEADERS
            libngui/test/GTest.hpp)
    target_link_libraries(libngui_testkit_main PUBLIC ngui::testkit GTest::gtest)
    list(APPEND libngui_installed_targets libngui_testkit_main)
endif()

# --- Unit tests ---------------------------------------------------------------------
# Unit tests (*.test.cpp, *.test.mm next to the code) exercise internals:
# they include private headers. One GoogleTest executable each
# (CONVENTIONS.md 8.1), with the test kit's main; the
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
# <build>/snapshot-report (a CI artifact). As arguments to the tests rather
# than in the environment: gtest_discover_tests keeps only the first variable
# of a list. NGUI_UPDATE_SNAPSHOTS=1 passes through.
set(libngui_snapshot_arguments
    "--snapshot-dir=${PROJECT_SOURCE_DIR}/tests/snapshots"
    "--snapshot-report-dir=${CMAKE_BINARY_DIR}/snapshot-report")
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
            NGUI_TEST_FONTS_DIR="${PROJECT_SOURCE_DIR}/tests/data/fonts"
            NGUI_BUNDLED_FONTS_DIR="${PROJECT_SOURCE_DIR}/data/fonts"
            NGUI_HAIKU_ICONS_DIR="${PROJECT_SOURCE_DIR}/data/icons/haiku/svg"
            NGUI_DEMO_CATALOG="${PROJECT_SOURCE_DIR}/examples/button/locale/de/LC_MESSAGES/newgui-demo.mo"
            "$<$<TARGET_EXISTS:ngui_hey>:NGUI_TEST_HEY=\"$<TARGET_FILE:ngui_hey>\">"
            "$<$<TARGET_EXISTS:ngui_replay>:NGUI_TEST_REPLAY=\"$<TARGET_FILE:ngui_replay>\">")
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
# libngui/remote/Hey.test.cpp -> target libngui.remote.Hey.test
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

libngui_add_unit_test(libngui/FilePanel.test.cpp)
libngui_add_unit_test(libngui/Looper.test.cpp)
libngui_add_unit_test(libngui/Menu.test.cpp)
libngui_add_unit_test(libngui/MenuScrolling.test.cpp)
libngui_add_unit_test(libngui/TextStyle.test.cpp)
libngui_add_unit_test(libngui/TruncateString.test.cpp)
libngui_add_unit_test(libngui/compat/CompatView.test.cpp)
libngui_add_unit_test(libngui/decor/WindowFrames.test.cpp)
libngui_add_unit_test(libngui/gfx/DisplayList.test.cpp)
libngui_add_unit_test(libngui/gfx/SvgExport.test.cpp)
libngui_add_unit_test(libngui/layout/Layouter.test.cpp)
libngui_add_unit_test(libngui/locale/Catalog.test.cpp)
libngui_add_unit_test(libngui/locale/Formats.test.cpp)
libngui_add_unit_test(libngui/record/Recording.test.cpp)
libngui_add_unit_test(libngui/remote/Hey.test.cpp)
libngui_add_unit_test(libngui/remote/RemoteControl.test.cpp)
libngui_add_unit_test(libngui/test/Snapshot.test.cpp)
if(LIBNGUI_WITH_SVG)
    libngui_add_unit_test(libngui/IconUtils.test.cpp)
    libngui_add_unit_test(libngui/svg/IconGamma.test.cpp)
endif()
if(LIBNGUI_WITH_SKIA)
    libngui_add_unit_test(libngui/compat/CompatSkia.test.cpp)
endif()
# The SDL3 platform with SDL visible: the tests look at SDL's windows and
# events themselves, with SDL's offscreen video driver, so that they run
# without a display.
if(LIBNGUI_WITH_SDL3)
    set(libngui_sdl3_test_libraries libngui_sdl3_exposed $<COMPILE_ONLY:SDL3::SDL3>)
    set(libngui_sdl3_test_environment "SDL_VIDEODRIVER=offscreen")
    libngui_add_unit_test(libngui/platform/sdl3/SdlEvents.test.cpp
        LIBRARIES ${libngui_sdl3_test_libraries}
        ENVIRONMENT ${libngui_sdl3_test_environment})
    # the bridge to AccessKit (vcpkg feature accessibility)
    if(LIBNGUI_WITH_ACCESSKIT)
        libngui_add_unit_test(libngui/platform/sdl3/AccessKitBridge.test.cpp
            LIBRARIES ${libngui_sdl3_test_libraries}
                $<COMPILE_ONLY:unofficial::accesskit-c::accesskit>
            ENVIRONMENT ${libngui_sdl3_test_environment})
        if(TARGET libngui.platform.sdl3.AccessKitBridge.test)
            target_compile_definitions(libngui.platform.sdl3.AccessKitBridge.test
                PRIVATE NGUI_WITH_ACCESSKIT=1)
        endif()
    endif()
    # Drag & drop (module P4), notifications (module P5) and the accent color
    # (module G6) on Windows.
    if(WIN32)
        foreach(test IN ITEMS OleDragDrop WinNotifications WinAccent)
            libngui_add_unit_test(libngui/platform/sdl3/${test}.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} ole32 shell32
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
    # The frames on X11: they need an X server (Xvfb in the CI) and are
    # skipped without one.
    if(UNIX AND NOT APPLE)
        find_package(X11)
        if(X11_FOUND AND X11_Xext_FOUND AND NGUI_XLIB_INCLUDE_DIR)
            libngui_add_unit_test(libngui/platform/sdl3/SdlX11Frames.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} X11::X11 X11::Xext
                ENVIRONMENT ${libngui_sdl3_test_environment}
                RESOURCE_LOCK display)
        endif()
        # The desktop's accent color through its portal (module G6) and
        # AccessKit's adapter on the accessibility bus: the tests need a
        # session bus (dbus-run-session in the CI) and are skipped without one.
        if(TARGET dbus-1)
            libngui_add_unit_test(libngui/platform/sdl3/DbusAccent.test.cpp
                LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                ENVIRONMENT ${libngui_sdl3_test_environment})
            if(LIBNGUI_WITH_ACCESSKIT)
                libngui_add_unit_test(libngui/platform/sdl3/DbusAccessKit.test.cpp
                    LIBRARIES ${libngui_sdl3_test_libraries} dbus-1
                    ENVIRONMENT ${libngui_sdl3_test_environment})
            endif()
        endif()
    endif()
    # Drag & drop, notifications and the accent color on macOS, with SDL's
    # Cocoa windows (Objective-C++, with ARC).
    if(APPLE)
        foreach(test IN ITEMS SdlCocoaDragDrop SdlCocoaNotifications SdlCocoaAccent)
            libngui_add_unit_test(libngui/platform/sdl3/${test}.test.mm
                LIBRARIES ${libngui_sdl3_test_libraries}
                ENVIRONMENT ${libngui_sdl3_test_environment})
        endforeach()
    endif()
endif()

# --- Fuzz targets -------------------------------------------------------------------
# A fuzz target (*.fuzz.cpp next to the code, like a unit test) defines its
# body with NGUI_FUZZ_TARGET (fuzz/FuzzTarget.hpp) and checks the invariants
# of the code under test with NGUI_FUZZ_CHECK (CONVENTIONS.md 8.3).
# fuzz/LibFuzzerMain.cpp turns it into libFuzzer's entry point
# LLVMFuzzerTestOneInput. It is built one of two ways:
# - regression, in every test run and with any compiler: linked with
#   fuzz/regression_main.cpp, it replays the empty input and its corpus
#   fuzz/corpus/<target>/ (static configurations only, as unit tests);
# - with LIBNGUI_FUZZING (Clang, preset "fuzz"): a libFuzzer executable,
#   run by the nightly Fuzz workflow.
# libngui/gfx/Canvas.fuzz.cpp -> target libngui.gfx.Canvas.fuzz
function(libngui_add_fuzz_target source)
    string(REGEX REPLACE "\\.cpp$" "" name "${source}")
    string(REPLACE "/" "." name "${name}")
    if(LIBNGUI_FUZZING)
        add_executable(${name} ${source} fuzz/LibFuzzerMain.cpp)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    elseif(libngui_unit_tests)
        add_executable(${name} ${source} fuzz/LibFuzzerMain.cpp fuzz/regression_main.cpp)
        add_test(NAME ${name} COMMAND ${name} "${PROJECT_SOURCE_DIR}/fuzz/corpus/${name}")
        set_tests_properties(${name} PROPERTIES
            TIMEOUT ${libngui_test_timeout}
            ENVIRONMENT "${libngui_sanitizer_environment}")
    else()
        return()
    endif()
    target_link_libraries(${name} PRIVATE ngui::ngui ngui::testkit)
    # FuzzTarget.hpp, and the shared helpers of the tests (gfx/RegionInvariants.hpp)
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/fuzz"
        "${PROJECT_SOURCE_DIR}/tests")
    foreach(library IN ITEMS text svg skia)
        if(TARGET ngui::${library})
            target_link_libraries(${name} PRIVATE ngui::${library})
        endif()
    endforeach()
    ngui_configure_target(${name})
endfunction()

# The targets are found by their file name (CONVENTIONS.md 8.3); the Fuzz
# workflow finds them the same way. Targets of optional
# libraries are left out when those are not built.
file(GLOB_RECURSE libngui_fuzz_sources RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/libngui/*.fuzz.cpp")
if(NOT LIBNGUI_WITH_TEXT)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(Text|TextLayout|FontMeasure|FontLoad)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SVG)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(VectorIcon|MediaQueries|SvgCursor)\\.fuzz\\.cpp$")
endif()
if(NOT LIBNGUI_WITH_SKIA)
    list(FILTER libngui_fuzz_sources EXCLUDE REGEX "/(PdfExport|PartialFrame)\\.fuzz\\.cpp$")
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
configure_package_config_file(cmake/libngui-config.cmake.in
    "${PROJECT_BINARY_DIR}/libngui-config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui)
write_basic_package_version_file("${PROJECT_BINARY_DIR}/libngui-config-version.cmake"
    COMPATIBILITY SameMajorVersion)
install(FILES
        "${PROJECT_BINARY_DIR}/libngui-config.cmake"
        "${PROJECT_BINARY_DIR}/libngui-config-version.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libngui)

# --- Functional tests, examples, benchmarks ------------------------------------------
if(libngui_tests)
    if(NOT libngui_unit_tests)
        message(STATUS "libngui: shared build, unit tests skipped (functional tests still run)")
    endif()
    add_subdirectory(tests)
endif()

if(LIBNGUI_BUILD_BENCHMARKS)
    if(NOT LIBNGUI_WITH_SKIA OR NOT LIBNGUI_WITH_TEXT)
        message(FATAL_ERROR "LIBNGUI_BUILD_BENCHMARKS needs LIBNGUI_WITH_SKIA and LIBNGUI_WITH_TEXT")
    endif()
    add_subdirectory(bench)
endif()

if(LIBNGUI_BUILD_EXAMPLES)
    if(NOT LIBNGUI_WITH_SKIA OR NOT LIBNGUI_WITH_SDL3 OR NOT LIBNGUI_WITH_TEXT
            OR NOT LIBNGUI_WITH_SVG)
        message(FATAL_ERROR "LIBNGUI_BUILD_EXAMPLES needs LIBNGUI_WITH_SKIA, LIBNGUI_WITH_SDL3, "
            "LIBNGUI_WITH_TEXT and LIBNGUI_WITH_SVG")
    endif()
    add_subdirectory(examples)
endif()
