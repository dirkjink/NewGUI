# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

configure_file(
    "${PROJECT_SOURCE_DIR}/cmake/templates/Version.h.in"
    "${PROJECT_BINARY_DIR}/include/ngui/Version.h"
    @ONLY)

# The system icons NewGUI shows itself, Haiku's (data/icons/haiku/svg/),
# embedded as generated sources; drawn by the vector icon renderer
# (ngui_svg). The list matches kSystemIcons in IconUtils.cpp.
set(embeddedIcons)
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
    set(output "${CMAKE_CURRENT_BINARY_DIR}/icons/${file}.cpp")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
            "-DSYMBOL=${symbol}" -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
        COMMENT "Embedding ${file}.svg"
        VERBATIM)
    list(APPEND embeddedIcons "${output}")
endforeach()

add_library(ngui
    ${embeddedIcons}
    AbstractLayout.cpp
    AbstractLayoutItem.cpp
    AbstractSpinner.cpp
    Accessibility.cpp
    Alert.cpp
    Bitmap.cpp
    Application.cpp
    Box.cpp
    Button.cpp
    CardLayout.cpp
    CheckBox.cpp
    ColorConversion.cpp
    ColumnListView.cpp
    ColumnListViewViews.cpp
    ColumnTypes.cpp
    Clipboard.cpp
    Clock.cpp
    ChannelControl.cpp
    ChannelSlider.cpp
    ColorControl.cpp
    Control.cpp
    ControlIcon.cpp
    DragData.cpp
    Cursor.cpp
    DecimalSpinner.cpp
    Notification.cpp
    ControlLook.cpp
    Locker.cpp
    LookPlugins.cpp
    LookRegistry.cpp
    Looper.cpp
    LooperPort.cpp
    Menu.cpp
    MenuBar.cpp
    MenuField.cpp
    MenuFieldBar.cpp
    MenuItem.cpp
    MenuSymbols.cpp
    MenuTracker.cpp
    Message.cpp
    MessageFilter.cpp
    MessageRunner.cpp
    Messenger.cpp
    MimeTable.cpp
    MimeType.cpp
    PropertyInfo.cpp
    remote/Hey.cpp
    record/Recording.cpp
    remote/LocalSocket.cpp
    remote/RemoteControl.cpp
    OptionControl.cpp
    OptionPopUp.cpp
    OutlineListView.cpp
    compat/CompatView.cpp
    compat/Point.cpp
    compat/Rect.cpp
    Environment.cpp
    Error.cpp
    FilePanel.cpp
    Font.cpp
    FrameTrace.cpp
    GridLayout.cpp
    GroupLayout.cpp
    IconUtils.cpp
    LayoutViews.cpp
    Handler.cpp
    Hsl.cpp
    Invoker.cpp
    Layout.cpp
    LayoutContext.cpp
    LayoutItem.cpp
    LayoutUtils.cpp
    ListItem.cpp
    ListView.cpp
    locale/Catalog.cpp
    locale/Formats.cpp
    locale/Languages.cpp
    locale/LocaleRoster.cpp
    locale/NumberGrouping.cpp
    locale/PluralForms.cpp
    Palette.cpp
    Picture.cpp
    PictureButton.cpp
    Polygon.cpp
    PopUpMenu.cpp
    PrintJob.cpp
    PrintPanels.cpp
    ProcessInfo.cpp
    RadioButton.cpp
    ScrollBar.cpp
    SeparatorView.cpp
    Shape.cpp
    ScrollView.cpp
    Slider.cpp
    StatusBar.cpp
    SpaceLayoutItem.cpp
    Spinner.cpp
    SplitLayout.cpp
    SplitView.cpp
    StringItem.cpp
    StringView.cpp
    Switch.cpp
    ColorWell.cpp
    TabView.cpp
    TextControl.cpp
    TextInput.cpp
    TextLayout.cpp
    TextStyleBuffer.cpp
    TextSystem.cpp
    TextView.cpp
    ToolTip.cpp
    TruncateString.cpp
    TwoDimensionalLayout.cpp
    View.cpp
    ViewLayoutItem.cpp
    Window.cpp
    WindowDecorator.cpp
    Version.cpp
    layout/CollapsingLayouter.cpp
    layout/ComplexLayouter.cpp
    layout/LayoutOptimizer.cpp
    layout/Layouter.cpp
    layout/OneElementLayouter.cpp
    layout/SimpleLayouter.cpp
    gfx/Backend.cpp
    gfx/BackendRegistry.cpp
    gfx/Canvas.cpp
    gfx/DisplayList.cpp
    gfx/DisplayListBuilder.cpp
    gfx/Dump.cpp
    gfx/DumpBackend.cpp
    gfx/ImageRegistry.cpp
    gfx/LinearGradient.cpp
    gfx/Path.cpp
    gfx/PngWriter.cpp
    gfx/RRect.cpp
    gfx/Region.cpp
    gfx/RegionSupport.cpp
    gfx/SvgExportBackend.cpp
    decor/Decorator.cpp
    looks/be/BeControlLook.cpp
    looks/be/BeDecorator.cpp
    looks/haiku/HaikuControlLook.cpp
    looks/haiku/HaikuDecorator.cpp
    looks/haiku/HaikuLook.cpp
    looks/flat/FlatControlLook.cpp
    looks/flat/FlatDecorator.cpp
    looks/flat/FlatLook.cpp
    platform/CpuPresenter.cpp
    platform/HeadlessPlatform.cpp
    platform/PlatformRegistry.cpp
    looks/be/BeLook.cpp)
add_library(ngui::ngui ALIAS ngui)

target_include_directories(ngui
    PUBLIC
        "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
        "$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/include>"
    PRIVATE
        # Internal headers: the compatibility layer and the ported looks.
        "${CMAKE_CURRENT_SOURCE_DIR}")

ngui_configure_target(ngui)
# Look plugins link libngui statically (specification 18.6), so it is
# position independent; they are loaded with dlopen() (CMAKE_DL_LIBS).
set_target_properties(ngui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(ngui PRIVATE ${CMAKE_DL_LIBS})
# remote control over AF_UNIX sockets (Winsock); its token from the
# system's random source (bcrypt), its file for the user only (advapi32)
if(WIN32)
    target_link_libraries(ngui PRIVATE ws2_32 bcrypt advapi32)
endif()

# The Skia backend (specification 13), its own library: Skia headers appear
# in its sources only (13.5).
if(NGUI_WITH_SKIA)
    find_package(unofficial-skia CONFIG REQUIRED)
    add_library(ngui_skia
        gfx/skia/PdfDocument.cpp
        gfx/skia/SkiaBackend.cpp
        print/SkiaPrintService.cpp)
    # The print systems: GDI on Windows, CUPS (loaded with dlopen) elsewhere.
    if(WIN32)
        target_sources(ngui_skia PRIVATE print/GdiPrinters.cpp)
        target_link_libraries(ngui_skia PRIVATE winspool gdi32)
    else()
        target_sources(ngui_skia PRIVATE print/CupsPrinters.cpp)
        target_link_libraries(ngui_skia PRIVATE ${CMAKE_DL_LIBS})
    endif()
    add_library(ngui::skia ALIAS ngui_skia)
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
    target_link_libraries(ngui_skia
        PUBLIC
            ngui::ngui
        PRIVATE
            unofficial::skia::skia)
    ngui_configure_target(ngui_skia)
    # Skia is built without RTTI: UBSan's vptr check would need the type
    # information of its polymorphic classes (SkCanvas, SkDocument) in the
    # fuzz build.
    if(NGUI_FUZZING)
        target_compile_options(ngui_skia PRIVATE -fno-sanitize=vptr)
    endif()
endif()

# The Blend2D backend (specification 14), its own library like Skia's:
# Blend2D headers appear in its sources only.
if(NGUI_WITH_BLEND2D)
    find_package(blend2d CONFIG REQUIRED)
    add_library(ngui_blend2d
        gfx/blend2d/Blend2DBackend.cpp)
    add_library(ngui::blend2d ALIAS ngui_blend2d)
    target_link_libraries(ngui_blend2d
        PUBLIC
            ngui::ngui
        PRIVATE
            blend2d::blend2d)
    ngui_configure_target(ngui_blend2d)
endif()

# The text subsystem (modules X1 to X5), its own library: HarfBuzz, SheenBidi,
# libunibreak, and the bundled fonts embedded as generated sources
# (data/fonts/).
if(NGUI_WITH_TEXT)
    find_package(harfbuzz CONFIG REQUIRED)
    find_package(libunibreak CONFIG REQUIRED)
    find_package(SheenBidi CONFIG REQUIRED)
    set(embeddedFonts)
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
        set(output "${CMAKE_CURRENT_BINARY_DIR}/fonts/${file}.cpp")
        add_custom_command(
            OUTPUT "${output}"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${input}" "-DOUTPUT=${output}"
                "-DSYMBOL=${symbol}" -P "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            DEPENDS "${input}" "${PROJECT_SOURCE_DIR}/cmake/NguiEmbedFile.cmake"
            COMMENT "Embedding ${file}.ttf"
            VERBATIM)
        list(APPEND embeddedFonts "${output}")
    endforeach()
    add_library(ngui_text
        text/CoreTextSource.cpp
        text/DirectWriteSource.cpp
        text/FontSource.cpp
        text/FontTextSystem.cpp
        text/FontconfigSource.cpp
        ${embeddedFonts})
    add_library(ngui::text ALIAS ngui_text)
    target_link_libraries(ngui_text
        PUBLIC
            ngui::ngui
        PRIVATE
            harfbuzz::harfbuzz
            libunibreak::libunibreak
            SheenBidi::SheenBidi
            # dlopen() of the system's fontconfig (none where libc has it)
            ${CMAKE_DL_LIBS})
    if(WIN32)
        # the system's fonts (DirectWriteSource.cpp)
        target_link_libraries(ngui_text PRIVATE dwrite)
    elseif(APPLE)
        # the system's fonts (CoreTextSource.cpp)
        target_link_libraries(ngui_text PRIVATE "-framework CoreText"
            "-framework CoreFoundation")
    endif()
    target_include_directories(ngui_text PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    ngui_configure_target(ngui_text)
endif()

# Vector icons (module W7): lunasvg draws SVG into bitmaps, its own library:
# lunasvg headers appear in its sources only.
if(NGUI_WITH_SVG)
    find_package(lunasvg CONFIG REQUIRED)
    add_library(ngui_svg
        svg/IconGamma.cpp
        svg/LunaSvgRenderer.cpp
        svg/MediaQueries.cpp)
    add_library(ngui::svg ALIAS ngui_svg)
    target_link_libraries(ngui_svg
        PUBLIC
            ngui::ngui
        PRIVATE
            lunasvg::lunasvg)
    # internal headers (svg/IconGamma.h)
    target_include_directories(ngui_svg PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    ngui_configure_target(ngui_svg)
endif()

# The SDL3 platform (module P2), its own library: SDL headers appear in its
# sources only. ngui_sdl3_exposed is the platform as compiled, beside a
# static SDL whose functions anyone linked with it can call; NewGUI's tests
# of the platform use it. Applications get ngui::sdl3 (below).
if(NGUI_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(ngui_sdl3_exposed STATIC
        platform/sdl3/SdlEvents.cpp
        platform/sdl3/SdlPlatform.cpp)
    target_link_libraries(ngui_sdl3_exposed
        PUBLIC
            ngui::ngui
        PRIVATE
            SDL3::SDL3)
    # internal headers (PlatformEvent.h)
    target_include_directories(ngui_sdl3_exposed PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    # Drag & drop with other programs on Windows (module P4; OLE) and the
    # system's notifications there (module P5; Shell_NotifyIcon), its accent
    # color (module G6; the registry) and the windows' Z order
    # (BWindow::SendBehind(); SetWindowPos).
    if(WIN32)
        target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/OleDragDrop.cpp
            platform/sdl3/WinNotifications.cpp platform/sdl3/WinAccent.cpp
            platform/sdl3/WinStacking.cpp)
        target_link_libraries(ngui_sdl3_exposed PRIVATE ole32 shell32 uuid)
    endif()
    # ... and on X11 (XDND); Xlib's headers only, the library comes with
    # dlopen() as SDL loads it.
    if(UNIX AND NOT APPLE)
        find_path(NGUI_XLIB_INCLUDE_DIR X11/Xlib.h)
        if(NGUI_XLIB_INCLUDE_DIR)
            target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/X11DragDrop.cpp)
            target_include_directories(ngui_sdl3_exposed SYSTEM PRIVATE "${NGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(ngui_sdl3_exposed PRIVATE NGUI_WITH_X11_DND=1)
            target_link_libraries(ngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
    endif()
    # ... and where transparent windows take the mouse (18.16) under Wayland
    # and X11: the headers of libwayland-client and of the X Shape extension
    # only, the libraries come with dlopen() as SDL loads them.
    if(UNIX AND NOT APPLE)
        find_path(NGUI_WAYLAND_INCLUDE_DIR wayland-client-core.h)
        find_path(NGUI_XSHAPE_INCLUDE_DIR X11/extensions/shape.h)
        if(NGUI_WAYLAND_INCLUDE_DIR OR (NGUI_XSHAPE_INCLUDE_DIR AND NGUI_XLIB_INCLUDE_DIR))
            target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/LinuxInputShape.cpp)
            target_link_libraries(ngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
        if(NGUI_WAYLAND_INCLUDE_DIR)
            target_include_directories(ngui_sdl3_exposed SYSTEM PRIVATE
                "${NGUI_WAYLAND_INCLUDE_DIR}")
            target_compile_definitions(ngui_sdl3_exposed PRIVATE
                NGUI_WITH_WAYLAND_INPUT_SHAPE=1)
        endif()
        if(NGUI_XSHAPE_INCLUDE_DIR AND NGUI_XLIB_INCLUDE_DIR)
            target_include_directories(ngui_sdl3_exposed SYSTEM PRIVATE
                "${NGUI_XSHAPE_INCLUDE_DIR}" "${NGUI_XLIB_INCLUDE_DIR}")
            target_compile_definitions(ngui_sdl3_exposed PRIVATE NGUI_WITH_X11_INPUT_SHAPE=1)
        endif()
    endif()
    # The desktop's notifications on Linux (module P5) and its accent color
    # (module G6, through the portal): D-Bus's headers only, the system's
    # libdbus comes with dlopen() as SDL loads it.
    if(UNIX AND NOT APPLE)
        find_package(DBus1 CONFIG QUIET)
        if(TARGET dbus-1)
            target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/Dbus.cpp
                platform/sdl3/DbusNotifications.cpp platform/sdl3/DbusAccent.cpp)
            target_include_directories(ngui_sdl3_exposed SYSTEM PRIVATE
                "$<TARGET_PROPERTY:dbus-1,INTERFACE_INCLUDE_DIRECTORIES>")
            target_compile_definitions(ngui_sdl3_exposed PRIVATE NGUI_WITH_DBUS_NOTIFICATIONS=1)
            target_link_libraries(ngui_sdl3_exposed PRIVATE ${CMAKE_DL_LIBS})
        endif()
    endif()
    # The application's menu bar (module P3), drag & drop with other
    # programs (module P4), the notifications (module P5), the accent color
    # (module G6), the windows' order (BWindow::SendBehind()) and where
    # transparent windows take the mouse (18.16) and the materials behind
    # them (18.20) on macOS; Objective-C++.
    if(APPLE)
        target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/CocoaDragDrop.mm
            platform/sdl3/CocoaMenuBar.mm platform/sdl3/CocoaNotifications.mm
            platform/sdl3/CocoaAccent.mm platform/sdl3/CocoaStacking.mm
            platform/sdl3/CocoaInputShape.mm platform/sdl3/CocoaMaterials.mm)
        set_source_files_properties(platform/sdl3/CocoaDragDrop.mm platform/sdl3/CocoaMenuBar.mm
            platform/sdl3/CocoaNotifications.mm platform/sdl3/CocoaAccent.mm
            platform/sdl3/CocoaStacking.mm platform/sdl3/CocoaInputShape.mm
            platform/sdl3/CocoaMaterials.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(ngui_sdl3_exposed PRIVATE "-framework AppKit"
            "-framework UniformTypeIdentifiers" "-framework UserNotifications")
    endif()
    # Screen readers through AccessKit (toolkit scope 11.3; vcpkg feature
    # accessibility, overlay port ports/accesskit-c).
    if(NGUI_WITH_ACCESSKIT)
        find_package(unofficial-accesskit-c CONFIG REQUIRED)
        target_sources(ngui_sdl3_exposed PRIVATE platform/sdl3/AccessKitBridge.cpp)
        target_link_libraries(ngui_sdl3_exposed PRIVATE unofficial::accesskit-c::accesskit)
        target_compile_definitions(ngui_sdl3_exposed PRIVATE NGUI_WITH_ACCESSKIT=1)
    endif()
    ngui_configure_target(ngui_sdl3_exposed)

    # ngui::sdl3 hides SDL from the application (ADR-072): the platform and
    # the parts of the static SDL it needs become one object in which SDL's
    # symbols are local (cmake/NguiHideSdl.cmake). Calling SDL from the
    # application then does not link. Needs a static SDL and ld -r with
    # objcopy (ELF) or Apple's ld; elsewhere, e.g. with MSVC, ngui::sdl3 is
    # ngui_sdl3_exposed.
    set(hideSdl OFF)
    if(NGUI_HIDE_SDL AND TARGET SDL3::SDL3-static AND NOT TARGET SDL3::SDL3-shared
            AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
            AND (APPLE OR CMAKE_OBJCOPY))
        set(hideSdl ON)
    elseif(NGUI_HIDE_SDL)
        message(STATUS "NewGUI: SDL stays visible to applications (needs a static SDL, "
            "GCC or Clang, and objcopy or Apple's ld)")
    endif()
    if(hideSdl)
        set(hidden "${CMAKE_CURRENT_BINARY_DIR}/ngui_sdl3_hidden${CMAKE_CXX_OUTPUT_EXTENSION}")
        add_custom_command(
            OUTPUT "${hidden}"
            COMMAND "${CMAKE_COMMAND}" "-DCXX=${CMAKE_CXX_COMPILER}" "-DNM=${CMAKE_NM}"
                "-DOBJCOPY=${CMAKE_OBJCOPY}" "-DAPPLE=${APPLE}"
                "-DARCHS=${CMAKE_OSX_ARCHITECTURES}"
                "-DPLATFORM=$<TARGET_FILE:ngui_sdl3_exposed>"
                "-DSDL=$<TARGET_FILE:SDL3::SDL3-static>" "-DOUTPUT=${hidden}"
                -P "${PROJECT_SOURCE_DIR}/cmake/NguiHideSdl.cmake"
            DEPENDS ngui_sdl3_exposed "$<TARGET_FILE:SDL3::SDL3-static>"
                "${PROJECT_SOURCE_DIR}/cmake/NguiHideSdl.cmake"
            COMMENT "Hiding SDL in ngui_sdl3"
            VERBATIM)
        add_library(ngui_sdl3 STATIC "${hidden}")
        set_target_properties(ngui_sdl3 PROPERTIES LINKER_LANGUAGE CXX)
        # What the platform links besides SDL, and what SDL itself needs
        # (libm, threads, frameworks), but not SDL's headers.
        get_target_property(platformLibraries ngui_sdl3_exposed LINK_LIBRARIES)
        list(FILTER platformLibraries EXCLUDE REGEX "^(SDL3::|ngui::ngui$)")
        get_target_property(sdlLibraries SDL3::SDL3-static INTERFACE_LINK_LIBRARIES)
        get_target_property(sdlOptions SDL3::SDL3-static INTERFACE_LINK_OPTIONS)
        list(FILTER sdlLibraries EXCLUDE REGEX "^SDL3::")
        target_link_libraries(ngui_sdl3
            PUBLIC
                ngui::ngui
            PRIVATE
                ${platformLibraries}
                ${sdlLibraries})
        if(sdlOptions)
            target_link_options(ngui_sdl3 INTERFACE ${sdlOptions})
        endif()
        add_library(ngui::sdl3 ALIAS ngui_sdl3)
    else()
        add_library(ngui::sdl3 ALIAS ngui_sdl3_exposed)
    endif()
endif()

# The test kit (specification 20.5, 21; module M14): offscreen rendering,
# image comparison, snapshots and their reports, for the tests of NewGUI and
# later of applications. Built with the tests, whose vcpkg feature brings
# libpng and GoogleTest, with the benchmarks, which drive windows with it, and
# for applications with NGUI_BUILD_TESTKIT.
if(NGUI_BUILD_TESTS OR NGUI_BUILD_BENCHMARKS OR NGUI_BUILD_TESTKIT)
    find_package(PNG REQUIRED)
    add_library(ngui_testkit
        test/Driver.cpp
        test/Image.cpp
        test/ImageCompare.cpp
        test/Lint.cpp
        test/Render.cpp
        test/Report.cpp
        test/Snapshot.cpp)
    add_library(ngui::testkit ALIAS ngui_testkit)
    target_link_libraries(ngui_testkit
        PUBLIC
            ngui::ngui
        PRIVATE
            PNG::PNG)
    # the driver reads the loopers' ports (LooperPort.h)
    target_include_directories(ngui_testkit PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    ngui_configure_target(ngui_testkit)
endif()

if(NGUI_BUILD_TESTS OR NGUI_BUILD_TESTKIT)
    # GoogleTest's main plus --update-snapshots.
    find_package(GTest CONFIG REQUIRED)
    add_library(ngui_testkit_main
        test/GTestMain.cpp)
    add_library(ngui::testkit_main ALIAS ngui_testkit_main)
    target_link_libraries(ngui_testkit_main
        PUBLIC
            ngui::testkit
            GTest::gtest)
    ngui_configure_target(ngui_testkit_main)
endif()
