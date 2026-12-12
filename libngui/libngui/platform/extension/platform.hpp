/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/material.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/support_defs.hpp>

namespace ngui::platform::extension {

/*! A screen (module P1). */
struct DisplayInfo {
  gfx::Rect frame;      /*!< Its area on the desktop, logical pixels. */
  float scale = 1;      /*!< Device pixels per logical pixel. */
  bool primary = false; /*!< The main screen. */
  gfx::Rect usable = {0, 0, 0, 0};
  /*!< The part free of the system's
       panels (task bar, top bar), on
       the desktop; empty for all of
       #frame. */
};

class PlatformWindow;

/*! The pixels a window shows (PlatformWindow::read_shown_frame()):
    premultiplied RGBA, 8 bits each, the top row first, without padding. */
struct ShownFrame {
  std::int32_t width = 0;      /*!< Width in device pixels. */
  std::int32_t height = 0;     /*!< Height in device pixels. */
  std::vector<std::byte> rgba; /*!< `width * height * 4` bytes. */
};

/*! An entry of a system menu bar (macOS, module P3): an item of the
    window's key menu bar as the platform shows it. */
struct SystemMenuItem {
  std::uint64_t id = 0;       /*!< What system_menu_invoked names. */
  std::string label{};        /*!< Its label; empty for a separator. */
  bool separator = false;     /*!< A separator line. */
  bool enabled = true;        /*!< It can be chosen. */
  bool marked = false;        /*!< It has a check mark. */
  std::uint32_t shortcut = 0; /*!< The character of its shortcut, 0
                                   if none. */
  ModifierFlags modifiers{};  /*!< Its modifiers as MenuItem::shortcut()
                                    gives them: with Command unless
                                    Modifier::no_command is among them. */
  std::vector<SystemMenuItem> items{}; /*!< The items of its submenu. */

  bool operator==(const SystemMenuItem& other) const = default;
  /*!< Everything the same. */
};

/*! The user changed the system's colors (light or dark): to the
    application, which takes its colors anew (Application::color_scheme()). */
inline constexpr std::uint32_t system_colors_changed = four_char_code("_SCC");

/*! A system menu item was chosen: to the window, with its id in "id"
    (int64). */
inline constexpr std::uint32_t system_menu_invoked = four_char_code("_SMI");

/*! A menu of the system menu bar is about to open: to the window, which
    calls menus_beginning() and passes its menus on again. */
inline constexpr std::uint32_t system_menus_beginning = four_char_code("_SMB");

/*! The menus of the system menu bar have closed: to the window, which calls
    menus_ended(). */
inline constexpr std::uint32_t system_menus_ended = four_char_code("_SME");

/*! Data that goes to or comes from another application by drag & drop
    (module P4): a MIME type and its bytes, such as "text/plain" (UTF-8) or
    "text/uri-list" (file:// URLs, one per line). */
struct DragItem {
  std::string type;              /*!< The MIME type. */
  std::vector<std::byte> data{}; /*!< The bytes. */

  bool operator==(const DragItem& other) const = default;
  /*!< Same type and bytes. */
};

/*! Data dropped from another application, all of it at once: to the
    window, between msg_drop_begin/msg_drop_position and msg_drop_complete, with
   "where" and each item as a field of its MIME type (TypeCode::mime). */
inline constexpr std::uint32_t drop_data = four_char_code("_DRD");

/*! What a new window looks like (module P1). Look and feel of Window
    map onto it (G9). */
struct WindowSpec {
  std::string title;                /*!< The title. */
  gfx::Rect frame = {0, 0, 0, 0};   /*!< The content area, logical
                                         pixels on the desktop. */
  bool decorated = true;            /*!< With the frame of the window
                                         system. */
  bool resizable = true;            /*!< The user may resize it. */
  bool utility = false;             /*!< With #decorated: a utility
                                         window (a palette): a smaller
                                         frame where the system has
                                         one, not in the task bar. */
  Messenger target;                 /*!< Where its events go. */
  PlatformWindow* parent = nullptr; /*!< For a popup: the window it
                                         belongs to, which must
                                         outlive it. */
  bool popup = false;               /*!< A popup (a menu, a tooltip)
                                         of \a parent: without frame,
                                         above it, without the
                                         keyboard focus; #frame is
                                         still on the desktop. */
  bool tooltip = false;             /*!< With #popup: a tooltip, which
                                         takes no input (the mouse
                                         reaches what is below). */
  bool transparent = false;         /*!< Without #decorated: where it
                                         draws no color (alpha 0), what
                                         is behind it shows; for the
                                         frames NewGUI draws
                                         (Platform::
                                         has_transparent_windows()). */
};

/*! What the window system does with a press on an area of the frame NewGUI
    draws (SDL's hit test): the window moves or resizes, or the window gets
    the press. */
enum class WindowFrameHit : std::uint8_t {
  normal,      /*!< The window gets the mouse (a button). */
  move,        /*!< The window system moves the window. */
  resize_left, /*!< The window system resizes it at this side ... */
  resize_right,
  resize_top,
  resize_bottom,
  resize_top_left, /*!< ... or corner. */
  resize_top_right,
  resize_bottom_left,
  resize_bottom_right
};

/*! An area of the frame and what a press on it does. */
struct WindowFrameArea {
  gfx::Rect rect;                            /*!< In window coordinates. */
  WindowFrameHit hit = WindowFrameHit::move; /*!< What a press does. */

  bool operator==(const WindowFrameArea& other) const = default;
  /*!< Same area, same action. */
};

/*! Where the window system draws a material behind a window's pixels
    (NewGUI, 18.20): a rectangle in window coordinates, rounded by
    #radius. */
struct MaterialArea {
  gfx::Rect rect;                                 /*!< In window coordinates. */
  float radius = 0;                               /*!< Its corners' radius. */
  look::Material material = look::Material::menu; /*!< What is drawn there. */
  bool dark = false;                              /*!< In the dark variant: the
                                                       window draws in dark colors,
                                                       whatever the system's are. */

  bool operator==(const MaterialArea& other) const = default;
  /*!< Same area, same material. */
};

/*! The frame NewGUI draws around a window's content (WindowFrames::look),
    for the platform: where the content lies in the window and which areas
    the frame covers (the rest is transparent). */
struct WindowFrameLayout {
  gfx::Point content_offset = {0, 0};
  /*!< The content's left top corner in
       the window. */
  gfx::Size content_size = {0, 0};
  /*!< The content's size; 0 × 0 without
       such a frame. */
  std::vector<gfx::Rect> shape;       /*!< The frame's areas in window
                                           coordinates (borders, tab). */
  std::vector<gfx::Rect> input;       /*!< NewGUI (18.16): where the window
                                           takes the mouse, the frame's areas
                                           and the content; the rest (a
                                           shadow, the side of a tab) lets
                                           clicks through to what lies
                                           below, where the window system
                                           can. */
  std::vector<WindowFrameArea> areas; /*!< What a press does where: the
                                           first area containing the point
                                           counts; the content and the rest
                                           are Normal. */
};

/*! A window of the window system (module P1). Its events go to its target
    as messages (app_defs.hpp: msg_mouse_down, msg_window_resized ...). All
   methods may be called from any thread; an implementation forwards them to the
   main thread where the window system needs that.
*/
class NGUI_EXPORT PlatformWindow {
 public:
  virtual ~PlatformWindow() = default;
  /*!< Closes the window. */

  virtual void set_title(std::string_view title) = 0;
  /*!< Changes the title. */
  virtual void show() = 0;
  /*!< Makes it visible. */
  virtual void hide() = 0;
  /*!< Hides it. */
  virtual void move_to(gfx::Point where) = 0;
  /*!< Moves the content area's left top corner. */
  virtual void resize_to(gfx::Size size) = 0;
  /*!< Changes the size of the content area. */
  virtual void set_size_limits(gfx::Size min, gfx::Size max) = 0;
  /*!< The smallest and largest size the user may give the
       content area (Window::set_size_limits()); sizes of
       layout::size_unlimited or more mean no limit. */
  virtual gfx::Rect frame() const = 0;
  /*!< The content area, logical pixels on the desktop. */
  virtual std::optional<gfx::Rect> outer_frame() const;
  /*!< The window with the window system's frame around
       the content area, if the window system tells it;
       nullopt by default. */
  virtual float scale() const = 0;
  /*!< Device pixels per logical pixel. */
  virtual gfx::extension::NativeWindow native() const = 0;
  /*!< For Backend::create_window_surface(). */
  virtual void set_target(Messenger target) = 0;
  /*!< Where its events go from now on. */
  virtual void activate();
  /*!< Raises it and gives it the focus, as far as the
       window system lets a program do that. Nothing by
       default. */
  virtual void set_always_on_top(bool on_top);
  /*!< Above all other windows, also of other programs
       (a floating window), or not. Nothing by default. */
  virtual void set_decorated(bool decorated);
  /*!< With or without the window system's frame
       (WindowSpec::decorated), after it was made. Nothing
       by default. */
  virtual void minimize(bool minimize);
  /*!< Minimizes it, or with false brings it back. The
       window system answers with msg_minimize. Nothing by
       default. */
  virtual std::expected<void, Error> send_behind(PlatformWindow* other);
  /*!< Puts it right behind \a other, a window of the same
       platform, or with nullptr behind all windows, as far
       as the window system lets a program; \a other is
       valid only during the call. not_supported by default
       and where the window system does not let a program
       restack its windows (Wayland). */
  virtual void set_text_input_area(gfx::Rect rect, std::int32_t cursor);
  /*!< Where text is typed, in window coordinates, and the
       cursor's offset in it: input methods show their
       candidates there. Nothing by default. */
  virtual void clear_composition();
  /*!< Ends an input method's composition, dropping its
       text. Nothing by default. */
  virtual bool is_accessibility_active() const;
  /*!< Whether assistive technology (a screen reader)
       listens to the window: then the window passes its
       accessibility tree on when it changes. False by
       default. A platform that begins to listen sends
       accessibility_requested to the target; actions come
       as accessible_action. */
  virtual void update_accessibility(const accessibility::AccessibleTree& tree);
  /*!< The window's accessibility tree, from the window's
       thread, while is_accessibility_active(). Nothing by
       default. */
  virtual std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) = 0;
  /*!< Shows the \a dirty device-pixel areas of \a pixels,
       a CPU surface of the window's size (the CPU
       presenter, specification 12). The pixels are copied
       before it returns. */

  // The platform renders the frames (phase G): the window hands over its
  // DisplayList instead of pixels.

  virtual bool draws_lists() const;
  /*!< Whether the platform renders this window's frames
       itself (e.g. on the GPU), so that the window calls
       present_list() instead of present(); false by
       default. */
  virtual std::expected<void, Error> present_list(gfx::DisplayListRef frame,
                                                  const gfx::Color& clear);
  /*!< Shows \a frame, the whole content area in logical
       pixels, on \a clear, rendered by the platform at
       the window's scale; from the window's thread, the
       list is kept. not_supported by default. */
  virtual std::expected<ShownFrame, Error> read_shown_frame();
  /*!< What the window shows of the last present_list()
       (Window::capture_frame()). not_supported by
       default. */

  virtual bool can_drag_to_system() const;
  /*!< Whether a drag can go on to other applications
       (start_system_drag()); false by default. */
  virtual std::expected<void, Error> start_system_drag(
      std::vector<DragItem> items);
  /*!< Hands a drag that left the application's windows
       to the system: \a items go to the program it is
       dropped on, from the main thread, while the mouse
       button is down (module P4). The window then gets a
       msg_mouse_up when it ends. not_supported by default. */

  virtual bool has_system_menu_bar() const;
  /*!< Whether the window's menus belong in a menu bar of
       the system (macOS, module P3): its key menu bar then
       hides and passes its menus on. False by default. */
  virtual void set_system_menu_bar(std::vector<SystemMenuItem> menus);
  /*!< The window's menus for the system menu bar, empty
       for none; shown while the window is the one in
       front. Ignored by default. */
  virtual void set_frame_layout(const WindowFrameLayout& layout);
  /*!< The frame its Window draws around the content
       (WindowFrames::look): mouse positions come in
       window coordinates, the content at
       layout.contentOffset. Ignored by default. */
  virtual void set_materials(const std::vector<MaterialArea>& areas);
  /*!< NewGUI (18.20): the window system draws these
       materials behind the window's pixels, which show
       them where they are translucent; none for an
       empty \a areas. Only for a transparent window
       (WindowSpec::transparent), where
       Platform::has_materials(). Ignored by default. */
};

/*! What the system clipboard holds: data per MIME type, e.g. "text/plain"
    with UTF-8 text. */
using ClipboardData =
    std::vector<std::pair<std::string, std::vector<std::byte>>>;

/*! A cursor image: RGBA bytes, not premultiplied, rows without padding. */
struct CursorImage {
  std::int32_t width = 0;         /*!< Width in pixels. */
  std::int32_t height = 0;        /*!< Height in pixels. */
  gfx::Point hotspot = {0, 0};    /*!< The pixel that points. */
  std::vector<std::uint8_t> rgba; /*!< `width * height * 4` bytes. */

  bool operator==(const CursorImage& other) const = default;
  /*!< Same size, hot spot and pixels. */
};

/*! The mouse cursor to show: a system cursor by Haiku's BCursorID value, or
    an image. */
struct NGUI_EXPORT CursorSpec {
  std::uint8_t system = 1; /*!< A StandardCursor value; ignored with an
                                image. */
  std::shared_ptr<const CursorImage> image;
  /*!< The image, or nullptr. */

  bool operator==(const CursorSpec& other) const;
  /*!< The same system cursor, or images with the same
       pixels. */
};

/*! The colors the user chose for the system (module G6). */
enum class SystemColorScheme : std::uint8_t {
  unknown, /*!< The system does not say. */
  light,   /*!< Dark text on light backgrounds. */
  dark     /*!< Light text on dark backgrounds. */
};

/*! A file dialog of the system (module P2): what to ask for. */
struct NGUI_EXPORT FileDialogSpec {
  /*! What the dialog picks. */
  enum class Kind : std::uint8_t {
    open,  /*!< Existing files. */
    save,  /*!< A file to save to, existing or not. */
    folder /*!< Existing folders. */
  };

  Kind kind = Kind::open;   /*!< What it picks. */
  std::string title;        /*!< The title, empty for the
                                 system's. */
  std::string accept_label; /*!< The accepting button, empty for
                                the system's. */
  std::string cancel_label; /*!< The canceling button, empty
                                for the system's. */
  std::string location;     /*!< The folder (or for Save, the
                                 file) to start at; may be
                                 empty. */
  std::vector<std::pair<std::string, std::string>> filters;
  /*!< Names and patterns
       ("Images", "png;jpg"); empty
       for all files. */
  bool many = false;                /*!< Open, Folder: more than one may
                                         be picked. */
  PlatformWindow* parent = nullptr; /*!< The window it is modal to, or
                                         nullptr. */
};

/*! What a file dialog gives back: the chosen paths (UTF-8), empty if it was
    canceled. */
using FileDialogResult = std::expected<std::vector<std::string>, Error>;

/*! A notification of the system (module P5): what Notification::send()
    hands on. */
struct NGUI_EXPORT NotificationSpec {
  /*! How it matters (Haiku's notification_type). */
  enum class Kind : std::uint8_t {
    information, /*!< Something to know. */
    important,   /*!< Something to see soon. */
    error,       /*!< Something that went wrong. */
    progress     /*!< How far a task has come (progress). */
  };

  Kind kind = Kind::information;
  /*!< How it matters. */
  std::string application;        /*!< The name of the sending
                                       application. */
  std::string group;              /*!< The group it shows in, empty for
                                       the application's. */
  std::string title;              /*!< The headline. */
  std::string content;            /*!< The text. */
  std::string id;                 /*!< Replaces the one shown before with
                                       the same id; empty for a new one. */
  float progress = 0;             /*!< Progress: 0 to 1. */
  std::int32_t icon_width = 0;    /*!< The icon's width in pixels. */
  std::int32_t icon_height = 0;   /*!< The icon's height in pixels. */
  std::vector<std::uint8_t> icon; /*!< The icon: RGBA bytes, not
                                       premultiplied, rows without
                                       padding; empty for none. */
  std::chrono::milliseconds timeout{-1};
  /*!< How long it shows, negative for
       as long as the system likes. */
  Messenger target;                /*!< Where a click goes. */
  std::optional<Message> on_click; /*!< Sent to target when the user
                                        clicks it; nullopt for no click. */
};

/*! What the desktop knows an application by (module P1): its name, version
    and ID, as Application::set_app_metadata() sets them. */
struct AppMetadata {
  std::string name;    /*!< Its name for people ("Beezer"); empty
                            for none. */
  std::string version; /*!< Its version ("0.9.9"); empty for none. */
  std::string id;      /*!< Its ID in reverse DNS
                            ("io.github.example.App"), the name of
                            its desktop file without ".desktop";
                            empty for none. */
};

/*! The window system (module P1): windows, screens and the events of the
    main thread. Application::use_platform() hands it to the application,
    whose loop then waits for the platform's events and its own messages
    together, on the main thread.

    create_platform_window() and displays() may be called from any thread;
    process_events(), wait_for_events() and run_queued_work() only on the main
    thread; wake() from any thread. A platform that runs such calls from
    other threads on the main thread and waits for their result there (as
    SdlPlatform does) runs them in process_events() and run_queued_work().
    While the application's thread waits for a window, it calls
    run_queued_work(), so such calls from the window go on meanwhile: in
    Application::quit_requested(), at the end of Application::run(), in a
    synchronous Messenger::send_message() and in Clipboard::lock().
*/
class NGUI_EXPORT Platform {
 public:
  virtual ~Platform() = default;
  /*!< Default. */

  virtual std::string_view name() const = 0;
  /*!< Its id, e.g. "sdl3", "headless". */
  virtual std::expected<std::unique_ptr<PlatformWindow>, Error>
  create_platform_window(const WindowSpec& spec) = 0;
  /*!< A new, hidden window. */
  virtual std::vector<DisplayInfo> displays() const = 0;
  /*!< The screens, the primary one first. */

  virtual void process_events() = 0;
  /*!< Delivers the pending events as messages and runs
       the work queued for the main thread; does not wait. */
  virtual void wait_for_events() = 0;
  /*!< Blocks until there is an event or wake() is called. */
  virtual void wake() = 0;
  /*!< Ends wait_for_events() early; from any thread. */
  virtual void run_queued_work();
  /*!< Runs the work that other threads queued for the
       main thread and wait for (create_platform_window(),
       displays(), clipboard() ... from a window's
       thread), without taking events; only on the main
       thread. Nothing by default, for platforms that
       queue no such work. */

  virtual std::expected<void, Error> set_clipboard(const ClipboardData& data);
  /*!< Puts \a data on the system clipboard; from any
       thread. not_supported by default. */
  virtual std::expected<ClipboardData, Error> clipboard() const;
  /*!< What the system clipboard holds; from any thread.
       not_supported by default. */

  virtual void set_cursor(const CursorSpec& cursor);
  /*!< Shows \a cursor for the mouse; from any thread.
       Nothing by default. */
  virtual void set_cursor_visible(bool visible);
  /*!< Shows or hides the mouse cursor; from any thread.
       Nothing by default. */

  virtual std::expected<void, Error> show_file_dialog(
      const FileDialogSpec& spec, std::function<void(FileDialogResult)> done);
  /*!< Shows the system's file dialog and returns at once;
       \a done gets the result later, on any thread. From
       any thread. not_supported by default. */

  virtual SystemColorScheme color_scheme() const;
  /*!< Light or dark as the user chose for the system;
       system_colors_changed to the application when it
       changes. Unknown by default. */
  virtual std::optional<gfx::Color> accent_color() const;
  /*!< The accent color the user chose for the system;
       system_colors_changed to the application when it
       changes. std::nullopt (none) by default. */
  virtual bool has_transparent_windows() const;
  /*!< Whether windows may be transparent (WindowSpec::
       transparent), for the frames NewGUI draws. False
       by default. */
  virtual bool has_materials() const;
  /*!< NewGUI (18.20): whether the window system draws
       materials behind transparent windows
       (PlatformWindow::set_materials()). False by
       default. */
  virtual std::expected<void, Error> show_notification(
      const NotificationSpec& spec);
  /*!< Hands \a spec to the system's notifications and
       returns at once; a click later sends its on_click to
       its target. From any thread. not_supported by
       default. */
  virtual void set_app_metadata(const AppMetadata& metadata);
  /*!< What the desktop knows the application by, for
       the windows that open after it and the
       notifications. Nothing by default. */
};

/*! The platform of the running application, nullptr without one. Valid
    while Application::run() runs; windows must be closed before it
    returns. The thread that runs the application may use it until run()
    returns. Another thread cannot know when run() ends: the pointer may
    be gone right after this returns. The functions of NewGUI that may be
    called from any thread (Application::set_color_scheme(),
    Notification::send(), the system Clipboard, the cursor functions,
    FilePanel::show(), the windows) therefore hold the platform for the
    length of their call: the end of run() waits for them, and once it has
    begun they do nothing, or return not_supported. */
NGUI_EXPORT
Platform* current();

}  // namespace ngui::platform::extension
