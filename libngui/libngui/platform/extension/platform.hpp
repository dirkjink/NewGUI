// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief The interface a window system implements: Platform and
/// PlatformWindow.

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
#include <libngui/standard_cursor.hpp>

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

namespace ngui::platform::extension {

/// A screen. Between screens there may be gaps: with a scaling of the display
/// its size in logical pixels is smaller, while its origin stays (ADR-165).
struct DisplayInfo {
  gfx::Rect frame{};     ///< Its area on the desktop, logical pixels.
  float scale = 1;       ///< Device pixels per logical pixel.
  bool primary = false;  ///< The main screen.
  /// The part free of the system's
  /// panels (task bar, top bar), on
  /// the desktop; empty for all of
  /// #frame.
  gfx::Rect usable = {0, 0, 0, 0};
};

class PlatformWindow;

/// The pixels a window shows (PlatformWindow::read_shown_frame()):
/// premultiplied RGBA, 8 bits each, the top row first, without padding.
struct ShownFrame {
  std::int32_t width = 0;       ///< Width in device pixels.
  std::int32_t height = 0;      ///< Height in device pixels.
  std::vector<std::byte> rgba;  ///< `width * height * 4` bytes.
};

/// An entry of a system menu bar (macOS): an item of the window's
/// key menu bar as the platform shows it.
struct SystemMenuItem {
  std::uint64_t id = 0;    ///< What system_menu_invoked names.
  std::string label{};     ///< Its label; empty for a separator.
  bool separator = false;  ///< A separator line.
  bool enabled = true;     ///< It can be chosen.
  bool marked = false;     ///< It has a check mark.
  /// The character of its shortcut, 0 if none.
  std::uint32_t shortcut = 0;
  /// Its modifiers as MenuItem::shortcut() gives them: with Command unless
  /// Modifier::no_command is among them.
  ModifierFlags modifiers{};
  std::vector<SystemMenuItem> items{};  ///< The items of its submenu.

  /// Everything the same.
  /// \param other The item to compare with.
  /// \return Whether all fields, the submenu's items included, are equal.
  bool operator==(const SystemMenuItem& other) const = default;
};

/// The user changed the system's colors (light or dark): to the application,
/// which takes its colors anew (Application::color_scheme()).
inline constexpr std::uint32_t system_colors_changed = four_char_code("_SCC");

/// A system menu item was chosen: to the window, with its id in "id" (int64).
inline constexpr std::uint32_t system_menu_invoked = four_char_code("_SMI");

/// A menu of the system menu bar is about to open: to the window, which calls
/// menus_beginning() and passes its menus on again.
inline constexpr std::uint32_t system_menus_beginning = four_char_code("_SMB");

/// The menus of the system menu bar have closed: to the window, which calls
/// menus_ended().
inline constexpr std::uint32_t system_menus_ended = four_char_code("_SME");

/// Data that goes to or comes from another application by drag & drop: a
/// MIME type and its bytes, such as "text/plain" (UTF-8) or
/// "text/uri-list" (file:// URLs, one per line).
struct DragItem {
  std::string type;               ///< The MIME type.
  std::vector<std::byte> data{};  ///< The bytes.

  /// Same type and bytes.
  /// \param other The item to compare with.
  /// \return Whether the MIME types and the bytes are equal.
  bool operator==(const DragItem& other) const = default;
};

/// Data dropped from another application, all of it at once: to the window,
/// between msg_drop_begin/msg_drop_position and msg_drop_complete, with "where"
/// and each item as a field of its MIME type (TypeCode::mime).
inline constexpr std::uint32_t drop_data = four_char_code("_DRD");

/// What a new window looks like. Look and feel of Window map onto
/// it.
struct WindowSpec {
  std::string title;  ///< The title.
  /// The content area, logical pixels on the desktop.
  gfx::Rect frame = {0, 0, 0, 0};
  /// With the frame of the window system.
  bool decorated = true;
  bool resizable = true;  ///< The user may resize it.
  /// With #decorated: a utility window (a palette): a smaller frame where the
  /// system has one, not in the task bar.
  bool utility = false;
  Messenger target;  ///< Where its events go.
  /// For a popup: the window it belongs to, which must outlive it.
  PlatformWindow* parent = nullptr;
  /// A popup (a menu, a tooltip) of #parent: without frame, above it, without
  /// the keyboard focus; #frame is still on the desktop.
  bool popup = false;
  /// With #popup: a tooltip, which takes no input (the mouse reaches what is
  /// below).
  bool tooltip = false;
  /// Without #decorated: where it draws no color (alpha 0), what is behind it
  /// shows; for the frames NewGUI draws
  /// (Platform::has_transparent_windows()).
  bool transparent = false;
};

/// What the window system does with a press on an area of the frame NewGUI
/// draws (SDL's hit test): the window moves or resizes, or the window gets the
/// press.
enum class WindowFrameHit : std::uint8_t {
  normal,       ///< The window gets the mouse (a button).
  move,         ///< The window system moves the window.
  resize_left,  ///< The window system resizes it at this side ...
  resize_right,
  resize_top,
  resize_bottom,
  resize_top_left,  ///< ... or corner.
  resize_top_right,
  resize_bottom_left,
  resize_bottom_right
};

/// An area of the frame and what a press on it does.
struct WindowFrameArea {
  gfx::Rect rect{};                           ///< In window coordinates.
  WindowFrameHit hit = WindowFrameHit::move;  ///< What a press does.

  /// Same area, same action.
  /// \param other The area to compare with.
  /// \return Whether the rectangles and the actions are equal.
  bool operator==(const WindowFrameArea& other) const = default;
};

/// Where the window system draws a material behind a window's pixels
/// (NewGUI, 18.20): a rectangle in window coordinates, rounded by
/// #radius.
struct MaterialArea {
  gfx::Rect rect{};                                ///< In window coordinates.
  float radius = 0;                                ///< Its corners' radius.
  look::Material material = look::Material::menu;  ///< What is drawn there.
  /// In the dark variant: the window draws in dark colors, whatever the
  /// system's are.
  bool dark = false;

  /// Same area, same material.
  /// \param other The area to compare with.
  /// \return Whether rectangle, radius, material and variant are equal.
  bool operator==(const MaterialArea& other) const = default;
};

/// The frame NewGUI draws around a window's content (WindowFrames::look), for
/// the platform: where the content lies in the window and which areas the frame
/// covers (the rest is transparent).
struct WindowFrameLayout {
  /// The content's left top corner in the window.
  gfx::Point content_offset = {0, 0};
  /// The content's size; 0 × 0 without such a frame.
  gfx::Size content_size = {0, 0};
  /// The frame's areas in window coordinates (borders, tab).
  std::vector<gfx::Rect> shape;
  /// NewGUI (18.16): where the window takes the mouse, the frame's areas and
  /// the content; the rest (a shadow, the side of a tab) lets clicks through to
  /// what lies below, where the window system can.
  std::vector<gfx::Rect> input;
  /// What a press does where: the first area containing the point counts; the
  /// content and the rest are WindowFrameHit::normal.
  std::vector<WindowFrameArea> areas;
};

/// A window of the window system. Its events go to its target as
/// messages (msg_mouse_down, msg_window_resized ...). The close
/// event of the window system is msg_quit_requested with the bool
/// user_close_field set to true: without the field a window that is not
/// closable would take the request for the program's own and close.
///
/// Threads (\ref threads): every member has to be thread-safe. NewGUI calls
/// them from any thread: most of them on the thread of the Window that owns
/// the platform window, and send_behind() hands in the platform window of
/// another Window, whose thread uses it meanwhile. The caller never forwards
/// a call: an implementation hands it on to the main thread itself where the
/// window system needs that. An implementation that waits for the main thread
/// in a member keeps what Platform asks of such waits
/// (Platform::run_queued_work()); send_behind() must not wait at all. Where a
/// member says "its Window calls it on the window's thread", that tells what
/// NewGUI does and takes nothing from this rule.
///
/// A member that changes the window may return before the window system has
/// done it. The interface does not promise that frame(), outer_frame(),
/// scale() and native() show at once what move_to() or resize_to() asked for:
/// they give what the window system told last, and the window hears the
/// outcome as an event (msg_window_moved, msg_window_resized).
class LIBNGUI_EXPORT PlatformWindow {
 public:
  /// A window of the platform; Platform::create_platform_window() makes them.
  PlatformWindow() = default;
  /// Closes the window. The Platform that made it still lives then
  /// (Platform::create_platform_window()).
  virtual ~PlatformWindow() = default;
  PlatformWindow(const PlatformWindow&) = delete;
  PlatformWindow& operator=(const PlatformWindow&) = delete;
  PlatformWindow(PlatformWindow&&) = delete;
  PlatformWindow& operator=(PlatformWindow&&) = delete;

  /// Changes the title.
  /// \param title The new title, UTF-8.
  virtual void set_title(std::string_view title) = 0;
  /// Makes it visible.
  virtual void show() = 0;
  /// Hides it.
  virtual void hide() = 0;
  /// Moves the content area's left top corner.
  /// \param where The new left top corner, in logical pixels on the desktop.
  virtual void move_to(gfx::Point where) = 0;
  /// Changes the size of the content area.
  /// \param size The new size of the content area, in logical pixels.
  virtual void resize_to(gfx::Size size) = 0;
  /// The smallest and largest size the user may give the content area
  /// (Window::set_size_limits()); sizes of layout::size_unlimited or more mean
  /// no limit.
  /// \param min The smallest size, in logical pixels.
  /// \param max The largest size, in logical pixels.
  virtual void set_size_limits(gfx::Size min, gfx::Size max) = 0;
  /// The content area, logical pixels on the desktop.
  /// \return The content area, in logical pixels on the desktop.
  [[nodiscard]] virtual gfx::Rect frame() const = 0;
  /// The window with the window system's frame around the content area, if the
  /// window system tells it; nullopt by default.
  /// \return The window with its frame, in logical pixels on the desktop;
  /// std::nullopt if the window system does not tell it.
  [[nodiscard]] virtual std::optional<gfx::Rect> outer_frame() const;
  /// Device pixels per logical pixel. Its Window asks once, when the window
  /// is made; from then on it follows the float "be:scale" of
  /// msg_window_resized. An implementation whose scale changes later sends
  /// msg_window_resized with the new scale, also when the logical size stays;
  /// otherwise the Window goes on drawing at the old one.
  /// \return The scale, device pixels per logical pixel.
  [[nodiscard]] virtual float scale() const = 0;
  /// For Backend::create_window_surface().
  /// \return The native window that a backend makes its surface for.
  [[nodiscard]] virtual gfx::extension::NativeWindow native() const = 0;
  /// Raises it and gives it the focus, as far as the window system lets a
  /// program do that. Nothing by default.
  virtual void activate();
  /// Above all other windows, also of other programs (a floating window), or
  /// not. Nothing by default.
  /// \param on_top true to keep it above all other windows, false for a
  /// normal window.
  virtual void set_always_on_top(bool on_top);
  /// With or without the window system's frame (WindowSpec::decorated), after
  /// it was made. Nothing by default.
  /// \param decorated true for the window system's frame, false for none.
  virtual void set_decorated(bool decorated);
  /// Minimizes it, or with false brings it back. The window system answers with
  /// msg_minimize, with reported_field set to true. Nothing by default.
  /// \param minimize true to minimize it, false to bring it back.
  virtual void minimize(bool minimize);
  /// Puts it right behind \a other, a window of the same platform, or with
  /// nullptr behind all windows, as far as the window system lets a program;
  /// \a other is valid only during the call. The caller holds the lock of the
  /// application's window list during the call, which keeps \a other alive
  /// (ADR-073): an implementation must not wait for another thread in it, the
  /// main thread included, which may be waiting for that lock. One that needs
  /// the main thread copies what it needs of \a other and lets the main
  /// thread do the work afterwards. not_supported by default and where the
  /// window system does not let a program restack its windows (Wayland).
  /// \param other The window to go behind, not owned; nullptr for behind all
  /// windows.
  /// \return Nothing on success; ErrorCode::not_supported as above.
  [[nodiscard]] virtual std::expected<void, Error> send_behind(
      PlatformWindow* other);
  /// Where text is typed, in window coordinates, and the cursor's offset in it:
  /// input methods show their candidates there. Nothing by default.
  /// \param rect The area where text is typed, in window coordinates.
  /// \param cursor The cursor's offset in \a rect, in logical pixels from its
  /// left.
  virtual void set_text_input_area(gfx::Rect rect, std::int32_t cursor);
  /// Ends an input method's composition, dropping its text. Nothing by default.
  virtual void clear_composition();
  /// Whether assistive technology (a screen reader) listens to the window: then
  /// the window passes its accessibility tree on when it changes. False by
  /// default. A platform that begins to listen sends accessibility_requested to
  /// the target; actions come as accessible_action.
  /// \return true while assistive technology listens, false otherwise.
  [[nodiscard]] virtual bool is_accessibility_active() const;
  /// The window's accessibility tree, while is_accessibility_active(); its
  /// Window calls it on the window's thread. Nothing by default.
  /// \param tree The whole accessibility tree of the window.
  virtual void update_accessibility(const accessibility::AccessibleTree& tree);
  /// Shows the \a dirty device-pixel areas of \a pixels, a CPU surface of the
  /// window's size (the CPU presenter, specification 12). The pixels are copied
  /// before it returns.
  /// \param pixels The CPU surface to show, which has to live only during the
  /// call.
  /// \param dirty The areas to show anew, in device pixels.
  /// \return Nothing on success, or the error of the window system.
  [[nodiscard]] virtual std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) = 0;

  // The platform renders the frames (phase G): the window hands over its
  // DisplayList instead of pixels.

  /// Whether the platform renders this window's frames itself (e.g. on the
  /// GPU), so that the window calls present_list() instead of present(); false
  /// by default.
  /// \return true if the platform renders the DisplayLists, false if the
  /// window presents pixels.
  [[nodiscard]] virtual bool draws_lists() const;
  /// Shows \a frame, the whole content area in logical pixels, on \a clear,
  /// rendered by the platform at the window's scale; the list is kept. Its
  /// Window calls it on the window's thread. not_supported by default.
  /// \param frame The frame's DisplayList, shared; the platform keeps it.
  /// \param clear The color behind the list.
  /// \return Nothing on success; ErrorCode::not_supported by default.
  [[nodiscard]] virtual std::expected<void, Error> present_list(
      gfx::DisplayListRef frame, const gfx::Color& clear);
  /// What the window shows of the last present_list()
  /// (Window::capture_frame()). not_supported by default.
  /// \return The pixels shown; ErrorCode::not_supported by default.
  [[nodiscard]] virtual std::expected<ShownFrame, Error> read_shown_frame();

  /// Whether a drag can go on to other applications (start_system_drag());
  /// false by default.
  /// \return true if start_system_drag() works here, false otherwise.
  [[nodiscard]] virtual bool can_drag_to_system() const;
  /// Hands a drag that left the application's windows to the system: \a items
  /// go to the program it is dropped on. Called while the mouse
  /// button is down; its Window calls it on the window's thread, and the
  /// platform starts the drag on the thread the window system needs
  /// (SdlPlatform: later, on the main thread). The window then gets a
  /// msg_mouse_up when the drag ends. not_supported by default.
  /// \param items The data to drag, one item per MIME type.
  /// \return Nothing if the platform took the drag on; the caller then ends
  /// its own drag. A platform may return before the window system was asked
  /// (SdlPlatform does), so success does not tell that the window system
  /// started the drag. ErrorCode::not_supported by default and where
  /// can_drag_to_system() is false.
  [[nodiscard]] virtual std::expected<void, Error> start_system_drag(
      std::vector<DragItem> items);

  /// Whether the window's menus belong in a menu bar of the system (macOS):
  /// its key menu bar then hides and passes its menus on. False by default.
  /// \return true if the menus go to the system menu bar, false otherwise.
  [[nodiscard]] virtual bool has_system_menu_bar() const;
  /// The window's menus for the system menu bar, empty for none; shown while
  /// the window is the one in front. Ignored by default.
  /// \param menus The menus of the bar, each with its items; empty for none.
  virtual void set_system_menu_bar(std::vector<SystemMenuItem> menus);
  /// The frame its Window draws around the content (WindowFrames::look): mouse
  /// positions come in window coordinates, the content at
  /// layout.content_offset. A platform does not shift positions by it: whoever
  /// makes an event (the window system, a test with HeadlessWindow::send())
  /// gives its position in window coordinates, that offset added for a point
  /// of the content. Ignored by default.
  /// \param layout Where the content lies and which areas the frame covers.
  virtual void set_frame_layout(const WindowFrameLayout& layout);
  /// NewGUI (18.20): the window system draws these materials behind the
  /// window's pixels, which show them where they are translucent; none for an
  /// empty \a areas. Only for a transparent window (WindowSpec::transparent),
  /// where Platform::has_materials(). Ignored by default.
  /// \param areas The areas and their materials; empty for none.
  virtual void set_materials(const std::vector<MaterialArea>& areas);
};

/// What the system clipboard holds: data per MIME type, e.g. "text/plain" with
/// UTF-8 text.
using ClipboardData =
    std::vector<std::pair<std::string, std::vector<std::byte>>>;

/// A cursor image: RGBA bytes, not premultiplied, rows without padding.
struct CursorImage {
  std::int32_t width = 0;   ///< Width in pixels.
  std::int32_t height = 0;  ///< Height in pixels.
  /// The pixel that points; a platform keeps it within the image (a value that
  /// is not finite is 0).
  gfx::Point hotspot = {0, 0};
  std::vector<std::uint8_t> rgba;  ///< `width * height * 4` bytes.

  /// Same size, hot spot and pixels.
  /// \param other The image to compare with.
  /// \return Whether size, hot spot and pixels are equal.
  bool operator==(const CursorImage& other) const = default;
};

/// The mouse cursor to show: a system cursor, or an image.
struct LIBNGUI_EXPORT CursorSpec {
  /// The system cursor; ignored with an image.
  StandardCursor system = StandardCursor::system_default;
  /// The image, or nullptr.
  std::shared_ptr<const CursorImage> image;

  /// The same system cursor, or images with the same pixels.
  /// \param other The cursor to compare with.
  /// \return Whether both show the same system cursor or images with the same
  /// pixels.
  bool operator==(const CursorSpec& other) const;
};

/// The colors the user chose for the system.
enum class SystemColorScheme : std::uint8_t {
  unknown,  ///< The system does not say.
  light,    ///< Dark text on light backgrounds.
  dark      ///< Light text on dark backgrounds.
};

/// The fonts the desktop shows its own interface in, as the user chose them,
/// without their size. A name is a family with or without a style after it,
/// e.g. "Ubuntu Sans" or "Noto Sans Medium"; empty where the system names none.
struct SystemFontNames {
  std::string plain;  ///< Labels and controls; bold is this family's bold.
  std::string fixed;  ///< Monospaced text.

  /// The same names.
  /// \param other The names to compare with.
  /// \return true if both names are equal.
  bool operator==(const SystemFontNames& other) const = default;
};

/// A file dialog of the system: what to ask for.
struct FileDialogSpec {
  /// What the dialog picks.
  enum class Kind : std::uint8_t {
    open,   ///< Existing files.
    save,   ///< A file to save to, existing or not.
    folder  ///< Existing folders.
  };

  Kind kind = Kind::open;  ///< What it picks.
  /// The title, empty for the system's.
  std::string title;
  /// The accepting button, empty for the system's.
  std::string accept_label;
  /// The canceling button, empty for the system's.
  std::string cancel_label;
  /// The folder (or for Kind::save, the file) to start at; may be empty.
  std::string location;
  /// Names and patterns ("Images", "png;jpg"); empty for all files.
  std::vector<std::pair<std::string, std::string>> filters;
  /// With Kind::open and Kind::folder: more than one may be picked.
  bool many = false;
  /// The window it is modal to, or nullptr.
  PlatformWindow* parent = nullptr;
};

/// What a file dialog gives back: the chosen paths (UTF-8), empty if it was
/// canceled.
using FileDialogResult = std::expected<std::vector<std::string>, Error>;

/// A notification of the system: what Notification::send() hands
/// on.
struct NotificationSpec {
  /// How it matters (Haiku's notification_type).
  enum class Kind : std::uint8_t {
    information,  ///< Something to know.
    important,    ///< Something to see soon.
    error,        ///< Something that went wrong.
    progress      ///< How far a task has come (progress).
  };

  /// How it matters.
  Kind kind = Kind::information;
  /// The name of the sending application.
  std::string application;
  /// The group it shows in, empty for the application's.
  std::string group;
  std::string title;    ///< The headline.
  std::string content;  ///< The text.
  /// Replaces the one shown before with the same id; empty for a new one.
  std::string id;
  float progress = 0;            ///< Progress: 0 to 1.
  std::int32_t icon_width = 0;   ///< The icon's width in pixels.
  std::int32_t icon_height = 0;  ///< The icon's height in pixels.
  /// The icon: RGBA bytes, not premultiplied, rows without padding; empty for
  /// none.
  std::vector<std::uint8_t> icon;
  /// How long it shows, negative for as long as the system likes.
  std::chrono::milliseconds timeout{-1};
  Messenger target;  ///< Where a click goes.
  /// Sent to target when the user clicks it; nullopt for no click.
  std::optional<Message> on_click;
};

/// What the desktop knows an application by: its name, version and
/// ID, as Application::set_app_metadata() sets them.
struct AppMetadata {
  /// Its name for people ("Beezer"); empty for none.
  std::string name;
  std::string version;  ///< Its version ("0.9.9"); empty for none.
  /// Its ID in reverse DNS ("io.github.example.App"), the name of its desktop
  /// file without ".desktop"; empty for none.
  std::string id;
};

/// The window system: windows, screens and the events of the main
/// thread. Application::use_platform() hands it to the application, whose loop
/// then waits for the platform's events and its own messages together, on the
/// main thread.
///
/// Threads (\ref threads): NewGUI calls process_events(), wait_for_events()
/// and run_queued_work() on the main thread only. It calls every other member
/// from any thread, so an implementation has to make all of them thread-safe;
/// the list of the three is complete. A platform that runs calls from other
/// threads on the main thread and waits for their result there (as SdlPlatform
/// does) runs them in process_events() and run_queued_work().
///
/// The main thread serves that work also while it waits for another thread,
/// which may itself be waiting for work it queued for the main thread: every
/// wait of the application's thread for a Locker, for the reply to a
/// synchronous Messenger::send_message(), for a looper's end and for the
/// platform calls still running at the end of Application::run() calls
/// run_queued_work() every few milliseconds (ADR-002). run_queued_work() can
/// therefore be called while a task that it or process_events() started is
/// still running, namely waiting; it then runs the tasks queued after that
/// one.
class LIBNGUI_EXPORT Platform {
 public:
  /// Default.
  Platform() = default;
  virtual ~Platform() = default;
  Platform(const Platform&) = delete;
  Platform& operator=(const Platform&) = delete;
  Platform(Platform&&) = delete;
  Platform& operator=(Platform&&) = delete;

  /// Its id, e.g. "sdl3", "headless". Called from any thread.
  /// \return The platform's id; lives as long as the platform.
  [[nodiscard]] virtual std::string_view name() const = 0;
  /// A new, hidden window. Called from any thread.
  ///
  /// The caller destroys the window before the platform; that order is the
  /// caller's to keep, the types do not enforce it. Application keeps it for
  /// the windows it runs (they must be closed before Application::run()
  /// returns, see current()); code that uses a platform without an
  /// application keeps it itself. What a window that outlives its platform
  /// does is up to the implementation, and nothing a caller may rely on.
  /// \param spec What the window looks like and where its events go.
  /// \return The window, owned by the caller, or the error of the window
  /// system.
  [[nodiscard]] virtual std::expected<std::unique_ptr<PlatformWindow>, Error>
  create_platform_window(const WindowSpec& spec) = 0;
  /// The screens, the primary one first. Called from any thread.
  /// \return The screens; the primary one first.
  [[nodiscard]] virtual std::vector<DisplayInfo> displays() const = 0;

  /// Delivers the pending events as messages and runs the work queued for the
  /// main thread; does not wait. Called on the main thread only.
  virtual void process_events() = 0;
  /// Blocks until there is an event or wake() is called; returns at once if
  /// wake() was called since process_events() last returned (see wake()). It
  /// may also return without either. Called on the main thread only.
  virtual void wait_for_events() = 0;
  /// Ends wait_for_events() early. Called from any thread.
  ///
  /// The wake is latched: a wake() that comes after process_events() returned
  /// and before wait_for_events() is entered makes that wait_for_events()
  /// return at once; it is not lost because nobody waited yet. The
  /// application's loop relies on it: it calls process_events(), looks for
  /// its messages and then waits, and a message that arrives between that
  /// look and the wait calls wake(); without the latch it would lie there
  /// until the next event of the window system.
  virtual void wake() = 0;
  /// Runs the work that other threads queued for the main thread and wait for
  /// (create_platform_window(), displays(), clipboard() ... from a window's
  /// thread), without taking events. Called on the main thread only, also
  /// while a task of that work is still running (see the class). Nothing by
  /// default, for platforms that queue no such work.
  virtual void run_queued_work();

  /// Puts \a data on the system clipboard. Called from any thread.
  /// not_supported by default.
  /// \param data The data, one entry per MIME type.
  /// \return Nothing on success; ErrorCode::not_supported by default.
  [[nodiscard]] virtual std::expected<void, Error> set_clipboard(
      const ClipboardData& data);
  /// What the system clipboard holds. Called from any thread. not_supported
  /// by default.
  /// \return The data, one entry per MIME type; ErrorCode::not_supported by
  /// default.
  [[nodiscard]] virtual std::expected<ClipboardData, Error> clipboard() const;

  /// Shows \a cursor for the mouse. Called from any thread. Nothing by
  /// default.
  /// \param cursor The system cursor or image to show.
  virtual void set_cursor(const CursorSpec& cursor);
  /// Shows or hides the mouse cursor. Called from any thread. Nothing by
  /// default.
  /// \param visible true to show the cursor, false to hide it.
  virtual void set_cursor_visible(bool visible);

  /// Draws everything \a scale times as large, on top of the scaling of the
  /// display (Application::set_ui_scale(), ADR-165). Logical pixels grow with
  /// it: the windows that exist keep their logical size as far as the screen
  /// has room and get msg_window_resized with the new "be:scale", and
  /// displays() tells smaller screens at a larger scale. Called from any
  /// thread, first when the application takes the platform. Nothing by default.
  /// \param scale The user's scale, from 0.5 to 4; 1 for the system's size.
  virtual void set_ui_scale(float scale);

  /// Shows the system's file dialog and returns at once; \a done is called
  /// later with the result, from any thread. The function itself is called
  /// from any thread. not_supported by default.
  /// \param spec What the dialog asks for.
  /// \param done Called once with the chosen paths, empty if canceled, or an
  /// error. It must not throw (ADR-151): it may run inside the window system's
  /// callback.
  /// \return Nothing if the dialog was shown; ErrorCode::not_supported by
  /// default.
  [[nodiscard]] virtual std::expected<void, Error> show_file_dialog(
      const FileDialogSpec& spec, std::function<void(FileDialogResult)> done);

  /// Light or dark as the user chose for the system; system_colors_changed to
  /// the application when it changes. Called from any thread. Unknown by
  /// default.
  /// \return The scheme; SystemColorScheme::unknown if the system does not
  /// say.
  [[nodiscard]] virtual SystemColorScheme color_scheme() const;
  /// The accent color the user chose for the system; system_colors_changed to
  /// the application when it changes. Called from any thread. std::nullopt
  /// (none) by default.
  /// \return The accent color; std::nullopt if the system has none.
  [[nodiscard]] virtual std::optional<gfx::Color> accent_color() const;
  /// The fonts the desktop shows its own interface in, by name, for
  /// Application::set_system_fonts(). Asked when an application starts and when
  /// its look or that setting changes; a change by the user is not told. Called
  /// from any thread, and must not wait for the main thread. No names by
  /// default.
  /// \return The names; empty where the system does not say.
  [[nodiscard]] virtual SystemFontNames system_fonts() const;
  /// Whether windows may be transparent (WindowSpec::transparent), for the
  /// frames NewGUI draws. Called from any thread. False by default.
  /// \return true if windows may be transparent, false otherwise.
  [[nodiscard]] virtual bool has_transparent_windows() const;
  /// NewGUI (18.20): whether the window system draws materials behind
  /// transparent windows (PlatformWindow::set_materials()). Called from any
  /// thread. False by default.
  /// \return true if the window system draws materials, false otherwise.
  [[nodiscard]] virtual bool has_materials() const;
  /// Hands \a spec to the system's notifications and returns at once; a click
  /// later sends its on_click to its target. Called from any thread.
  /// not_supported by default.
  /// \param spec The notification.
  /// \return Nothing if the system took it; ErrorCode::not_supported by
  /// default.
  [[nodiscard]] virtual std::expected<void, Error> show_notification(
      const NotificationSpec& spec);
  /// What the desktop knows the application by, for the windows that open after
  /// it and the notifications. Called from any thread. Nothing by default.
  /// \param metadata The application's name, version and ID.
  virtual void set_app_metadata(const AppMetadata& metadata);
};

/// The platform of the running application, nullptr without one. Valid while
/// Application::run() runs; windows must be closed before it returns, since
/// the platform goes with the application and a platform window does not
/// outlive its platform (Platform::create_platform_window()). The
/// thread that runs the application may use it until run() returns. Another
/// thread cannot know when run() ends: the pointer may be gone right after this
/// returns. The functions of NewGUI that may be called from any thread
/// (Application::set_color_scheme(), Notification::send(), the system
/// Clipboard, the cursor functions, FilePanel::show(), the windows) therefore
/// hold the platform for the length of their call: the end of run() waits for
/// them, and once it has begun they do nothing, or return not_supported.
/// \return The platform, not owned by the caller; nullptr without one.
LIBNGUI_EXPORT
Platform* current();

}  // namespace ngui::platform::extension
