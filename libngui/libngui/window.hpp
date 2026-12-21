/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Window: a window of the application, its looks, feels and flags.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::look {
class WindowDecorator;
}  // namespace ngui::look

namespace ngui::platform::extension {
class PlatformWindow;
struct SystemMenuItem;
}  // namespace ngui::platform::extension

namespace ngui::print {
class PrintJob;
}  // namespace ngui::print

namespace ngui::widgets {
class Alert;
class Button;
class FilePanel;
class Menu;
class MenuBar;
class MenuItem;
class PopUpMenu;
class TextView;
class ToolTipManager;
}  // namespace ngui::widgets

namespace ngui::widgets::details {
class MenuTracker;
class MenuTracking;
class ToolTipPopup;
}  // namespace ngui::widgets::details

namespace ngui::details {
struct WindowAccess;
}  // namespace ngui::details

namespace ngui {

class MessageRunner;

/// How a window looks (Haiku's window_look, as far as the platform can show
/// it).
enum class WindowLook : std::uint8_t {
  titled,     ///< B_TITLED_WINDOW_LOOK
  bordered,   ///< B_BORDERED_WINDOW_LOOK: a frame without a title bar.
  no_border,  ///< B_NO_BORDER_WINDOW_LOOK
  /// B_DOCUMENT_WINDOW_LOOK: titled, with the resize knob in the content's
  /// corner (where scroll bars meet).
  document,
  /// B_MODAL_WINDOW_LOOK: the border of a titled window without a title bar,
  /// for dialogs.
  modal,
  /// B_FLOATING_WINDOW_LOOK: a thinner border and a smaller title bar, for
  /// palettes; with the window system's frame its utility window
  /// (SDL_WINDOW_UTILITY: not in the task bar).
  floating
};

/// How a window behaves towards the other windows (Haiku's window_feel).
enum class WindowFeel : std::uint8_t {
  normal,  ///< B_NORMAL_WINDOW_FEEL
  /// B_MODAL_APP_WINDOW_FEEL: while it is shown, the other windows of the
  /// application take no mouse and keyboard input, their popups neither; a
  /// click on one of them brings it to the front. Of several, the one shown
  /// last has the input.
  modal_app,
  /// B_FLOATING_APP_WINDOW_FEEL: above the application's other windows (a
  /// palette) while the application is active; hidden while it is not, without
  /// is_hidden() changing (Haiku's app_server does so).
  floating_app,
  /// B_FLOATING_ALL_WINDOW_FEEL: above all windows, of all applications.
  floating_all,
  /// B_MODAL_SUBSET_WINDOW_FEEL: as modal_app, but it takes the input only of
  /// the windows of its subset (add_to_subset()).
  modal_subset,
  /// B_MODAL_ALL_WINDOW_FEEL: as modal_app, and above all windows (Haiku blocks
  /// all applications; here the others go on).
  modal_all,
  /// B_FLOATING_SUBSET_WINDOW_FEEL: floats while the front window of the
  /// application is one of its subset (add_to_subset()), hidden otherwise,
  /// is_hidden() unchanged.
  floating_subset
};

/// A look and a feel together (Haiku's window_type), for set_type().
enum class WindowType : std::uint8_t {
  titled,  ///< B_TITLED_WINDOW: WindowLook::titled, WindowFeel::normal.
  /// B_DOCUMENT_WINDOW: WindowLook::document, WindowFeel::normal.
  document,
  modal,  ///< B_MODAL_WINDOW: WindowLook::modal, WindowFeel::modal_app.
  /// B_BORDERED_WINDOW: WindowLook::bordered, WindowFeel::normal.
  bordered,
  /// B_UNTYPED_WINDOW: any other pair; set_type() leaves the window as it is.
  untyped
};

/// Window options (Haiku's B_NOT_RESIZABLE ...).
enum class WindowFlag : std::uint32_t {
  not_resizable = 1U << 0,  ///< B_NOT_RESIZABLE
  /// B_NOT_CLOSABLE: the user cannot close the window. The frame NewGUI draws
  /// (WindowFrames::look) has no close button, the window has no Command+W, and
  /// it ignores the user's close request, a msg_quit_requested with
  /// user_close_field: the close event of the window system (the close button
  /// of its frame) and the close button of NewGUI's frame. A msg_quit_requested
  /// the program sends (a control, a menu item, a shortcut,
  /// Looper::post_message()) still closes it, whatever else it carries.
  not_closable = 1U << 1,
  /// B_QUIT_ON_WINDOW_CLOSE: the application quits with it.
  quit_on_window_close = 1U << 2,
  /// B_AUTO_UPDATE_SIZE_LIMITS: the size limits follow the root view's minimum
  /// and maximum size.
  auto_update_size_limits = 1U << 3,
  /// B_NOT_ZOOMABLE: no zoom button in the frame NewGUI draws
  /// (WindowFrames::look); zoom() still works.
  not_zoomable = 1U << 4,
  /// B_NOT_MINIMIZABLE: no minimize button in the frame NewGUI draws
  /// (WindowFrames::look), where its look has one; minimize() still works.
  not_minimizable = 1U << 5
};
LIBNGUI_FLAG_ENUM(WindowFlag)

/// A set of WindowFlag.
using WindowFlags = Flags<WindowFlag>;

/// How Window::move_on_screen() brings a window onto the screen.
enum class MoveOnScreenFlag : std::uint32_t {
  /// B_DO_NOT_RESIZE_TO_FIT: keeps the size, also if the window is larger than
  /// the screen.
  do_not_resize_to_fit = 1U << 0,
  /// B_MOVE_IF_PARTIALLY_OFFSCREEN: moves a window that is partly off the
  /// screen just as far as needed (else it is centered).
  move_if_partially_offscreen = 1U << 1
};
LIBNGUI_FLAG_ENUM(MoveOnScreenFlag)

/// A set of MoveOnScreenFlag.
using MoveOnScreenFlags = Flags<MoveOnScreenFlag>;

/// What Window::set_window_alignment() counts in (Haiku's window_alignment).
enum class WindowAlignment : std::uint8_t {
  byte,  ///< B_BYTE_ALIGNMENT: bytes of the frame buffer.
  pixel  ///< B_PIXEL_ALIGNMENT: pixels.
};

/// A window alignment as Window::get_window_alignment() gives it: steps and
/// offsets of the content area's left edge, width, top edge and height.
struct WindowAlignmentInfo {
  /// What the values count.
  WindowAlignment mode = WindowAlignment::pixel;
  std::int32_t h = 0;              ///< Step of the left edge; 0 none.
  std::int32_t h_offset = 0;       ///< Offset of the left edge.
  std::int32_t width = 0;          ///< Step of the width; 0 none.
  std::int32_t width_offset = 0;   ///< Offset of the width.
  std::int32_t v = 0;              ///< Step of the top edge; 0 none.
  std::int32_t v_offset = 0;       ///< Offset of the top edge.
  std::int32_t height = 0;         ///< Step of the height; 0 none.
  std::int32_t height_offset = 0;  ///< Offset of the height.

  /// All the same.
  /// \param other The alignment to compare with.
  /// \return true if the mode and all steps and offsets are equal.
  bool operator==(const WindowAlignmentInfo& other) const = default;
};

/// The smallest and largest size of a window's content, as
/// Window::size_limits() gives it, in logical pixels.
struct SizeLimits {
  float min_width;   ///< The smallest width.
  float max_width;   ///< The largest width.
  float min_height;  ///< The smallest height.
  float max_height;  ///< The largest height.

  /// All four equal.
  /// \param other The limits to compare with.
  /// \return true if all four are equal.
  constexpr bool operator==(const SizeLimits& other) const = default;
};

/// A window, as Haiku's BWindow: a looper with a window of the
/// platform and a tree of views below its root view, which covers the content
/// area. It distributes the platform's events to the views and draws them.
///
/// Life: made from any thread before it runs, then handed to its thread with
/// Looper::run() (CONVENTION.md, section N2.4); show() makes it visible. Its
/// platform window is created in the constructor if an application with a
/// platform runs; without one the window still records and renders, for tests.
/// If the platform cannot make the window, or one for a popup, the window goes
/// on the same way, and a line on stderr ("ngui: window ...") says why.
///
/// Threads (\ref threads): every member, also one that only reads, is on the
/// window's thread, unless its documentation says "from any thread". Until
/// the window is handed to Looper::run() that is the thread that made it. The
/// exceptions are the member forms of snapshot(), capture_frame() and
/// record(), which are from any thread; their static forms take a Messenger
/// and are thread-safe. Other threads reach a window with messages through
/// its Messenger. Of Window's own members only quit() checks the calling
/// thread (asserted, then ignored, ADR-138); the members it inherits from
/// Looper and Handler check it as those classes say. Every other member is
/// not checked: a call from another thread is a data race.
///
/// Frames: an invalidate() of a view, a change of the tree or of a frame asks
/// for a frame. The window puts the views' DisplayLists together (specification
/// 11.4), renders them with its backend into its window surface and hands the
/// changed areas to the platform's presenter.
///
/// Events, as in Haiku: mouse events go to the view under the mouse, unless a
/// view asked for them with set_mouse_event_mask() in mouse_down(), which then
/// gets them until the buttons are up (controls track a click this way). Key
/// events go to the focus view; Tab moves the focus through the views with
/// ViewFlag::navigable (a view's default key_down() does that, so views that
/// use Tab themselves override it), Option+Tab through those with
/// navigable_jump, Shift goes backwards. The close button asks
/// quit_requested().
///
/// A hook that the window calls while it dispatches a message (a view's
/// key_down(), mouse_down() or message_received(), a frame hook) may take
/// that message with detach_current_message() and destroy it or pass it on.
/// The window does not read the message afterwards: the views that hear a key
/// after the focus view get the text typed, a message for every view
/// (msg_colors_updated, msg_look_changed) reaches the views after the taker as
/// a copy, and the reply to a scripting request is then up to the taker.
///
/// The application knows its windows: Application::quit_requested() asks them,
/// and windows left when the application ends are quit.
class LIBNGUI_EXPORT Window : public Looper {
 public:
  /// A hidden window; \a frame is the content area on the desktop.
  /// \param frame The content area, in screen coordinates.
  /// \param title The title, UTF-8.
  /// \param look The kind of frame and tab (window_look()).
  /// \param flags How the window behaves (flags()).
  Window(gfx::Rect frame, std::string_view title,
         WindowLook look = WindowLook::titled, WindowFlags flags = {});
  /// A hidden window with \a feel.
  /// \param frame The content area, in screen coordinates.
  /// \param title The title, UTF-8.
  /// \param look The kind of frame and tab (window_look()).
  /// \param feel How it stays above other windows (feel()).
  /// \param flags How the window behaves (flags()).
  Window(gfx::Rect frame, std::string_view title, WindowLook look,
         WindowFeel feel, WindowFlags flags = {});
  /// Destroys its views and closes its platform window.
  ~Window() override;
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  Window(Window&&) = delete;
  Window& operator=(Window&&) = delete;

  /// The backend to render with, before the first frame; otherwise the one of
  /// BackendRegistry::get_default() with the highest priority. The window adds
  /// the fonts of TextSystem::get_default() to it (Backend::add_font()).
  /// \param backend The backend, taken over.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a backend is
  /// nullptr or the window has drawn a frame already.
  [[nodiscard]] std::expected<void, Error> use_backend(
      std::unique_ptr<gfx::extension::Backend> backend);

  // Views

  /// View::add_child() of the root view, which states what happens to a
  /// child that is refused or that an attach hook takes out again.
  /// \param child The view to add, taken over by the root view.
  /// \param before The child of the root view to insert it before; nullptr
  /// appends it.
  /// \return The added view, owned by the root view; nullptr in the cases of
  /// View::add_child(): \a child is nullptr, \a before is not a child of the
  /// root view, or an attach hook took the child out again (it then belongs to
  /// whoever took it).
  View* add_child(std::unique_ptr<View> child, View* before = nullptr);
  /// View::remove_child() of the root view: takes a child of it back.
  /// \param child The child to remove.
  /// \return The removed view, now owned by the caller; nullptr if \a child is
  /// not a child of the root view, or is none any more after its detach hooks
  /// ran (View::remove_child()).
  [[nodiscard]] std::unique_ptr<View> remove_child(View* child);
  /// The children of the root view.
  /// \return The number of direct children of the root view.
  [[nodiscard]] std::int32_t count_children() const;
  /// Child \a index of the root view.
  /// \param index The position among the root view's children, from 0.
  /// \return The child, owned by the root view; nullptr if \a index is out of
  /// range.
  [[nodiscard]] View* child_at(std::int32_t index) const;
  /// The first view called \a name.
  /// \param name The name to look for (Handler::name()), compared exactly.
  /// \return The view found, depth first from the root view, owned by its
  /// parent; nullptr if none.
  [[nodiscard]] View* find_view(std::string_view name) const;
  /// The visible view deepest in the tree at \a where (content-area
  /// coordinates), the root view if no other; nullptr outside.
  /// \param where The point, in content-area coordinates.
  /// \return The view, owned by its parent; nullptr if \a where is outside
  /// the content area.
  [[nodiscard]] View* find_view(gfx::Point where) const;
  /// The view with the focus, nullptr if none.
  /// \return The focus view, owned by its parent; nullptr if none.
  [[nodiscard]] View* current_focus() const;
  /// The view the mouse was last over in the content area (the one that got
  /// mouse_moved()), nullptr if none or it was removed. On the window's thread.
  /// \return The view, owned by its parent; nullptr if none.
  [[nodiscard]] View* last_mouse_moved_view() const;
  /// The view that covers the content area.
  /// \return The root view, owned by the window; never nullptr.
  [[nodiscard]] View* root_view() const;

  // Look and default button

  /// The look of this cycle: taken at the start of each layout and drawing
  /// cycle (rule L10), the window's own (set_control_look()) or
  /// LookRegistry::default_look(), and kept until the next one. The window's
  /// look also changes between two cycles: set_control_look(), a new current
  /// look of the application and new system colors take a look at once.
  /// \return The look, not owned by the caller; valid until the next layout
  /// or drawing cycle or until the window's look changes, whichever comes
  /// first. View::look() refers to this bound.
  [[nodiscard]] const look::ControlLook& look() const;
  /// Gives the window a look of its own that overrides the current one (18.5),
  /// e.g. for a live preview; an empty \a id goes back to the current one. Lays
  /// out and draws anew. not_found or not_supported as LookRegistry::find() for
  /// the window's backend; the look is unchanged then. On the window's thread.
  /// \param id The look's id, e.g. "be"; empty to go back to the current one.
  /// \return Nothing on success; ErrorCode::not_found or
  /// ErrorCode::not_supported as above.
  [[nodiscard]] std::expected<void, Error> set_control_look(
      std::string_view id);
  /// The button Enter invokes, or nullptr; while the focus is in a popup, Enter
  /// goes to the focus.
  /// \return The default button, owned by its parent; nullptr if none.
  [[nodiscard]] widgets::Button* default_button() const;
  /// Makes \a button (a view of this window) the default button, the old one an
  /// ordinary one; nullptr for none. A button that is in no window or in
  /// another one is a programming error: asserted, then ignored (ADR-138).
  /// \param button The new default button, a view of this window; nullptr for
  /// none.
  void set_default_button(widgets::Button* button);

  // Layout

  /// The layout of the root view (View::set_layout()).
  /// \param layout The new layout, taken over; nullptr removes the layout.
  /// \return The new layout, owned by the root view; nullptr if \a layout was
  /// nullptr.
  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout);
  /// The root view's layout, or nullptr.
  /// \return The layout, owned by the root view; nullptr if it has none.
  [[nodiscard]] layout::Layout* get_layout() const;
  /// Adds \a child to the root view's layout (View::add_child()).
  /// \param child The layout item to add, taken over by the layout; destroyed
  /// without a layout or when the layout refuses it.
  /// \return The added item, owned by the layout; nullptr without a layout or
  /// if the layout refuses it.
  layout::LayoutItem* add_child(std::unique_ptr<layout::LayoutItem> child);
  /// View::invalidate_layout() of the root view.
  /// \param descendants true to invalidate the layouts of all views too.
  void invalidate_layout(bool descendants = false);
  /// Updates the size limits (auto_update_size_limits) and lays out the views.
  /// Done before each frame in which a layout was invalidated.
  /// \param force true to lay out all views, false only those that need it.
  void layout(bool force);
  /// Resizes to the root view's preferred size within its minimum and maximum.
  void resize_to_preferred();
  /// Limits the size of the content area (ignored if a minimum is above its
  /// maximum; a negative minimum becomes 0, a maximum below it the minimum;
  /// a limit that is NaN keeps its value, ADR-138); resizes the window into
  /// the limits.
  /// \param min_width The smallest width, in logical pixels.
  /// \param max_width The largest width, in logical pixels.
  /// \param min_height The smallest height, in logical pixels.
  /// \param max_height The largest height, in logical pixels.
  void set_size_limits(float min_width, float max_width, float min_height,
                       float max_height);
  /// The limits (NewGUI: returned; Haiku's GetSizeLimits() writes them into
  /// four out-parameters).
  /// \return The smallest and largest width and height, in logical pixels.
  [[nodiscard]] SizeLimits size_limits() const;
  /// With auto_update_size_limits: the limits from the root view's minimum and
  /// maximum size.
  void update_size_limits();

  // The window

  /// Undoes one hide(), and makes the window visible when none is left; a new
  /// window counts as hidden once. NewGUI: on a window that is shown it does
  /// nothing; Haiku counted on, so that the next Hide() did not hide it.
  void show();
  /// Hides it.
  void hide();
  /// Hidden.
  /// \return true while it is hidden; a new window is hidden until show().
  [[nodiscard]] bool is_hidden() const;
  /// The content area on the desktop.
  /// \return The content area, in screen coordinates.
  [[nodiscard]] gfx::Rect frame() const;
  /// The window with its frame (border and tab) on the desktop: the one NewGUI
  /// draws (WindowFrames::look), else the window system's if it tells it; else,
  /// as Haiku without decorator settings, a border of 5 (WindowLook::bordered:
  /// 1, WindowLook::no_border: none) and no tab.
  /// \return The frame with border and tab, in screen coordinates.
  [[nodiscard]] gfx::Rect decorator_frame() const;
  /// The content area in its own coordinates.
  /// \return The content area with its left top corner at 0, 0.
  [[nodiscard]] gfx::Rect bounds() const;
  /// Moves the content area's left top corner. A coordinate that is no finite
  /// number (NaN or infinite) keeps its value (ADR-138).
  /// \param where The new left top corner, in screen coordinates.
  void move_to(gfx::Point where);
  /// Resizes the content area, within the size limits. A width or height that
  /// is NaN keeps its value (ADR-138); an infinite one goes through the
  /// limits like any other.
  /// \param width The new width, in logical pixels.
  /// \param height The new height, in logical pixels.
  void resize_to(float width, float height);
  /// Moves the content area by \a dx, \a dy, as move_to() does.
  /// \param dx The horizontal distance, in logical pixels.
  /// \param dy The vertical distance, in logical pixels.
  void move_by(float dx, float dy);
  /// Grows the content area by \a dw, \a dh, within the size limits, as
  /// resize_to() does.
  /// \param dw What to add to the width, in logical pixels; negative shrinks.
  /// \param dh What to add to the height, in logical pixels; negative shrinks.
  void resize_by(float dw, float dh);
  /// Moves the content area into the middle of \a rect (on the desktop), on
  /// whole pixels; it keeps its size.
  /// \param rect The area to center in, in screen coordinates.
  void center_in(const gfx::Rect& rect);
  /// center_in() the screen the window is on (its middle; else the first
  /// screen), without the system's panels (Haiku: the whole screen). Nothing
  /// without a platform.
  void center_on_screen();
  /// Brings the window with its frame (decorator_frame()) onto the screen it is
  /// on, without the system's panels, as Haiku's: first shrinks it to fit
  /// (unless do_not_resize_to_fit); a window wholly off the screen, or partly
  /// without move_if_partially_offscreen, is centered (center_on_screen()),
  /// else moved just as far as needed. Nothing without a platform.
  /// \param flags do_not_resize_to_fit and move_if_partially_offscreen.
  void move_on_screen(MoveOnScreenFlags flags = {});
  /// \a point of the content area on the desktop.
  /// \param point A point, in content-area coordinates.
  /// \return The point, in screen coordinates.
  [[nodiscard]] gfx::Point convert_to_screen(gfx::Point point) const;
  /// \a rect of the content area on the desktop.
  /// \param rect A rectangle, in content-area coordinates.
  /// \return The rectangle, in screen coordinates.
  [[nodiscard]] gfx::Rect convert_to_screen(const gfx::Rect& rect) const;
  /// \a point of the desktop in the content area.
  /// \param point A point, in screen coordinates.
  /// \return The point, in content-area coordinates.
  [[nodiscard]] gfx::Point convert_from_screen(gfx::Point point) const;
  /// \a rect of the desktop in the content area.
  /// \param rect A rectangle, in screen coordinates.
  /// \return The rectangle, in content-area coordinates.
  [[nodiscard]] gfx::Rect convert_from_screen(const gfx::Rect& rect) const;
  /// Haiku's Zoom(): makes the window as large as the screen allows without the
  /// system's panels (Haiku: Deskbar), within the zoom and size limits and with
  /// its frame, or puts it back where it was if it has that size; through the
  /// hook zoom(origin, width, height). The zoom button calls it.
  void zoom();
  /// The hook of zoom(): moves the content area's left top corner to \a origin
  /// and resizes it.
  /// \param origin The new left top corner, in screen coordinates.
  /// \param width The new width of the content area, in logical pixels.
  /// \param height The new height of the content area, in logical pixels.
  virtual void zoom(gfx::Point origin, float width, float height);
  /// The largest content area zoom() gives.
  /// \param max_width The largest width, in logical pixels.
  /// \param max_height The largest height, in logical pixels.
  void set_zoom_limits(float max_width, float max_height);
  /// The title.
  /// \return The title, UTF-8.
  [[nodiscard]] const std::string& title() const;
  /// Changes the title.
  /// \param title The new title, UTF-8.
  void set_title(std::string_view title);
  /// Its flags.
  /// \return The flags given to the constructor or set since.
  [[nodiscard]] WindowFlags flags() const;
  /// It has the focus of the window system.
  /// \return true while the window is active.
  [[nodiscard]] bool is_active() const;
  /// It is shown, not minimized, and in front of the application's other such
  /// windows (the one activated or shown last). Haiku asks the app_server for
  /// the front window of the whole screen; other programs' windows are not
  /// known here.
  /// \return true if it is the application's front window.
  [[nodiscard]] bool is_front() const;
  /// Minimizes it, or with false brings it back, as Haiku's: nothing happens
  /// for a modal (is_modal()), a floating (is_floating()) or a hidden window.
  /// Also the hook of msg_minimize: called so when the user minimizes it or
  /// brings it back.
  /// \param minimize true to minimize, false to bring it back.
  virtual void minimize(bool minimize);
  /// It is minimized.
  /// \return true while the window is minimized.
  [[nodiscard]] bool is_minimized() const;
  /// Puts it right behind \a window, another window of the application (Haiku
  /// takes a Window*), or with an invalid messenger behind all windows;
  /// is_front() follows. invalid_argument for itself, not_found for a
  /// messenger that is no window of the application; not_supported where the
  /// window system does not let a program restack its windows (Wayland), the
  /// order then unchanged.
  /// \param window The window to go behind; an invalid messenger for behind
  /// all windows.
  /// \return Nothing on success; ErrorCode::invalid_argument,
  /// ErrorCode::not_found or ErrorCode::not_supported as above.
  [[nodiscard]] std::expected<void, Error> send_behind(const Messenger& window);
  /// Brings it to the front with the focus (Haiku: false gives the focus away;
  /// NewGUI: does nothing).
  /// \param active true to bring it to the front; false does nothing.
  void activate(bool active = true);
  /// Changes how it looks while it is there, as Haiku's: the frame NewGUI draws
  /// (WindowFrames::look) or the window system's follows, the content keeps its
  /// place and size. A window made without a frame of NewGUI's gets the
  /// system's; the system's utility window of WindowLook::floating comes only
  /// with the window as made (SDL).
  /// \param look The new look of the window's frame.
  void set_look(WindowLook look);
  /// How it looks (Haiku's Look(); here look() is the control look of its
  /// views).
  /// \return The look of the window's frame.
  [[nodiscard]] WindowLook window_look() const;
  /// Its look and feel as \a type says (Haiku's SetType()); nothing for
  /// WindowType::untyped.
  /// \param type The type whose look and feel to take.
  void set_type(WindowType type);
  /// The type of its look and feel, WindowType::untyped for a pair no type
  /// has.
  /// \return The type; WindowType::untyped if no type has this look and feel.
  [[nodiscard]] WindowType type() const;
  /// How it behaves towards the other windows.
  /// \param feel The new feel.
  void set_feel(WindowFeel feel);
  /// Its feel.
  /// \return The feel.
  [[nodiscard]] WindowFeel feel() const;
  /// Its feel is modal (modal_app, modal_subset, modal_all).
  /// \return true for a modal feel.
  [[nodiscard]] bool is_modal() const;
  /// Its feel is floating (floating_app, floating_all, floating_subset).
  /// \return true for a floating feel.
  [[nodiscard]] bool is_floating() const;
  /// Always false: NewGUI has no windows that draw into a bitmap (Haiku: those
  /// of BBitmap's views).
  /// \return false.
  static bool is_offscreen_window();
  /// Adds \a window, another window of the application with the normal feel, to
  /// its subset, as Haiku's (which takes a Window*): a modal_subset window then
  /// takes its input, a floating_subset window floats above it.
  /// invalid_argument for another feel of either or for itself, not_found for a
  /// messenger that is no window of the application.
  /// \param window A messenger to the window to add.
  /// \return Nothing on success; ErrorCode::invalid_argument or
  /// ErrorCode::not_found as above.
  [[nodiscard]] std::expected<void, Error> add_to_subset(
      const Messenger& window);
  /// Takes \a window out of its subset; not_found if it is not in it.
  /// \param window A messenger to the window to take out.
  /// \return Nothing on success; ErrorCode::not_found if \a window is not in
  /// the subset.
  [[nodiscard]] std::expected<void, Error> remove_from_subset(
      const Messenger& window);

  /// The DisplayList of the last frame (for screenshots, specification 19.1);
  /// nullptr before the first.
  /// \return The list, shared; nullptr before the first frame.
  [[nodiscard]] gfx::DisplayListRef display_list() const;
  /// Frames drawn so far.
  /// \return The number of frames drawn since the window was made.
  [[nodiscard]] std::uint64_t frame_count() const;
  /// Draws a frame now if one is due, as Haiku's.
  void update_if_needed();
  /// Draws no frames until enable_updates(), as Haiku's: the changes meanwhile
  /// (invalidations, layout) show together afterwards. Not counted: one
  /// enable_updates() ends any number of these.
  void disable_updates();
  /// Draws again, at once what changed meanwhile.
  void enable_updates();
  /// Whether a frame is due that has not been drawn yet (also one
  /// disable_updates() or a view transaction holds back).
  /// \return true if a frame is due.
  [[nodiscard]] bool needs_update() const;
  /// Holds the frames back, like disable_updates(), until
  /// end_view_transaction(), so that changes to several views show together
  /// (Haiku: they reach the app_server together).
  void begin_view_transaction();
  /// Ends it; a held back frame is drawn.
  void end_view_transaction();
  /// Between the two.
  /// \return true between begin_view_transaction() and
  /// end_view_transaction().
  [[nodiscard]] bool in_view_transaction() const;
  /// Nothing: NewGUI talks to no app_server; each frame goes out when it is
  /// drawn.
  void flush() const;
  /// Nothing, as flush().
  void sync() const;
  /// Sets the float "tab location" (pixels from the left of the frame) of the
  /// frame NewGUI draws, as Haiku's decorators take it. not_supported for a
  /// window in the window system's frame.
  /// \param settings The settings; only the float "tab location" is read.
  /// \return Nothing on success; ErrorCode::not_supported as above.
  [[nodiscard]] std::expected<void, Error> set_decorator_settings(
      const Message& settings);
  /// The rect "tab frame" (on the desktop, as Haiku's), float "border width"
  /// and float "tab location" of the frame NewGUI draws, added to \a settings.
  /// not_supported for a window in the window system's frame.
  /// \param settings The message to add the fields to.
  /// \return Nothing on success; ErrorCode::not_supported as above,
  /// ErrorCode::invalid_argument if \a settings is nullptr.
  [[nodiscard]] std::expected<void, Error> get_decorator_settings(
      Message* settings) const;
  /// Keeps the alignment for get_window_alignment(); it does not move or size
  /// the window, as Haiku's app_server does not either. Each step is 0 (none)
  /// or more; each offset is from 0 to below its step, and 0 for the step 0.
  /// invalid_argument otherwise (a negative step or offset, an offset not below
  /// its step, an offset other than 0 without a step); the alignment is
  /// unchanged then.
  /// \param mode What the values count: bytes or pixels.
  /// \param h The step of the content area's left edge; 0 for none.
  /// \param h_offset The offset of the left edge.
  /// \param width The step of the width; 0 for none.
  /// \param width_offset The offset of the width.
  /// \param v The step of the top edge; 0 for none.
  /// \param v_offset The offset of the top edge.
  /// \param height The step of the height; 0 for none.
  /// \param height_offset The offset of the height.
  /// \return Nothing on success; ErrorCode::invalid_argument as above.
  [[nodiscard]] std::expected<void, Error> set_window_alignment(
      WindowAlignment mode, std::int32_t h, std::int32_t h_offset = 0,
      std::int32_t width = 0, std::int32_t width_offset = 0, std::int32_t v = 0,
      std::int32_t v_offset = 0, std::int32_t height = 0,
      std::int32_t height_offset = 0);
  /// As set; no steps at first.
  /// \return The alignment of the last successful set_window_alignment().
  [[nodiscard]] WindowAlignmentInfo get_window_alignment() const;

  /// The interval at which the views with ViewFlag::pulse_needed get
  /// View::pulse(); 0 stops it. 500 ms by default, as Haiku's. The pulse runs
  /// only while such a view is in the window.
  /// \param rate The interval, in microseconds; 0 stops the pulse. A negative
  /// one is a programming error: asserted, then ignored.
  void set_pulse_rate(Clock::Time rate);
  /// The interval of the views' pulse().
  /// \return The interval, in microseconds; 0 if stopped.
  [[nodiscard]] Clock::Time pulse_rate() const;

  /// The window rendered anew into a bitmap (B_RGBA32, specification 19.1,
  /// level a): its current views, after pending layout and drawing (S1), as its
  /// backend draws them in CPU raster at the same scale, bit for bit (S2); also
  /// hidden. From any thread (\ref threads). On the window's thread the future
  /// is ready at once; for a window that does not run yet that is the calling
  /// thread, the one that made it. From another thread the call is the
  /// Messenger form with this window. The window has to live during the call,
  /// and its thread destroys it when it quits: a thread that cannot rule that
  /// out uses the Messenger form, which reports a window that is gone.
  /// \param options The area, scale and backend; the defaults give all of the
  /// window at its scale.
  /// \return A future of the bitmap, or of the error of rendering it.
  [[nodiscard]] std::future<std::expected<gfx::Bitmap, Error>> snapshot(
      const SnapshotOptions& options = {});
  /// snapshot() of the window \a window; not_found if it is gone, or if it
  /// was not handed to Looper::run() yet (it answers no message then; its
  /// member form works). Thread-safe. On that window's own thread the result
  /// is ready at once, also in its message filters. On the main thread of a
  /// running application the call waits for the window, doing the platform's
  /// work for the main thread meanwhile (the window may need it), and the
  /// result is ready then. From any other thread a thread of the library waits
  /// for the window, and the future is that thread's: its destructor waits
  /// until the window answered, as std::async()'s does, so dropping it unread
  /// waits as well. From another window's thread, waiting for the future, or
  /// destroying it, deadlocks if \a window waits for that one at the same
  /// time. The same holds for the member forms called from another thread and
  /// for the Messenger forms of capture_frame() and record().
  /// \param window A messenger to the window.
  /// \param options The area, scale and backend; the defaults give all of the
  /// window at its scale.
  /// \return A future of the bitmap; ErrorCode::not_found if the window is
  /// gone, ErrorCode::out_of_memory if the system refuses the thread that
  /// waits for it, else the errors of rendering.
  [[nodiscard]] static std::future<std::expected<gfx::Bitmap, Error>> snapshot(
      const Messenger& window, const SnapshotOptions& options = {});
  /// The frame shown last, as it is (level b); not_found before the first. From
  /// any thread, under the conditions of the member form of snapshot().
  /// \return A future of the bitmap; ErrorCode::not_found before the first
  /// frame.
  [[nodiscard]] std::future<std::expected<gfx::Bitmap, Error>> capture_frame();
  /// capture_frame() of the window \a window; on its own thread and on the main
  /// thread at once, as snapshot().
  /// \param window A messenger to the window.
  /// \return A future of the bitmap; ErrorCode::not_found if the window is
  /// gone or has shown no frame yet, ErrorCode::out_of_memory as snapshot().
  [[nodiscard]] static std::future<std::expected<gfx::Bitmap, Error>>
  capture_frame(const Messenger& window);
  /// The window recorded anew as a DisplayList, for an export
  /// (gfx::export_svg(), gfx::export_pdf(), printing; specification 19): its
  /// current views after pending layout and drawing (S1) on the panel
  /// background, over its bounds or \a options' area, which become the list's
  /// bounds(); drawn for \a options' backend (the window's if empty) at its
  /// scale. From any thread, under the conditions of the member form of
  /// snapshot().
  /// \param options The area, scale and backend; the defaults give all of the
  /// window at its scale.
  /// \return A future of the list, or of the error of recording it.
  [[nodiscard]] std::future<std::expected<gfx::DisplayListRef, Error>> record(
      const SnapshotOptions& options = {});
  /// record() of the window \a window; not_found if it is gone. On its own
  /// thread and on the main thread at once, as snapshot().
  /// \param window A messenger to the window.
  /// \param options The area, scale and backend; the defaults give all of the
  /// window at its scale.
  /// \return A future of the list; ErrorCode::not_found if the window is
  /// gone, ErrorCode::out_of_memory as snapshot(), else the errors of
  /// recording.
  [[nodiscard]] static std::future<std::expected<gfx::DisplayListRef, Error>>
  record(const Messenger& window, const SnapshotOptions& options = {});

  // Keyboard shortcuts

  /// Sends \a message to the window when \a key is typed with \a modifiers;
  /// Command is always needed, unless Modifier::no_command is given. Replaces a
  /// shortcut of the same keys.
  /// \param key The character of the key; a to z count as A to Z.
  /// \param modifiers The modifier keys; Command is added unless
  /// Modifier::no_command is among them.
  /// \param message The message to send, taken over; nullptr adds nothing.
  void add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                    std::unique_ptr<Message> message);
  /// As above, to \a target; nullptr for the focus view (or the window without
  /// one). A shortcut for a view is removed when the view leaves the window.
  /// One for another handler stays and sends nothing while that handler is
  /// not a handler of the window; the handler may be destroyed before the
  /// shortcut is removed (NewGUI: Haiku keeps and follows the pointer).
  /// \param key The character of the key; a to z count as A to Z.
  /// \param modifiers The modifier keys; Command is added unless
  /// Modifier::no_command is among them.
  /// \param message The message to send, taken over; nullptr adds nothing.
  /// \param target The handler the message goes to, not owned and alive at
  /// this call; nullptr for the focus view.
  void add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                    std::unique_ptr<Message> message, Handler* target);
  /// Removes the shortcut; Command+Q too, which is not a real one.
  /// \param key The character of the key, as given to add_shortcut().
  /// \param modifiers The modifier keys, as given to add_shortcut().
  /// \return Nothing if it was removed; ErrorCode::not_found if there is no
  /// such shortcut (NewGUI: Haiku's RemoveShortcut() says nothing).
  [[nodiscard]] std::expected<void, Error> remove_shortcut(
      std::uint32_t key, ModifierFlags modifiers);
  /// Whether there is such a shortcut.
  /// \param key The character of the key, as given to add_shortcut().
  /// \param modifiers The modifier keys, as given to add_shortcut().
  /// \return true if the window has a shortcut for these keys.
  [[nodiscard]] bool has_shortcut(std::uint32_t key,
                                  ModifierFlags modifiers) const;

  /// The menu bar Command+Escape opens (a menu bar sets itself when attached).
  /// \param bar The menu bar, a view of this window; nullptr for none.
  void set_key_menu_bar(widgets::MenuBar* bar);
  /// The menu bar Command+Escape opens, or nullptr.
  /// \return The menu bar, owned by its parent; nullptr if none.
  [[nodiscard]] widgets::MenuBar* key_menu_bar() const;

  // Popups (NewGUI): menus and tooltips of the window

  /// Shows \a view in a popup of the window, at its frame, which is on the
  /// screen: a surface without frame above the window that gets no keyboard
  /// focus; keys go to the window's focus, also in the popup, and Enter there
  /// not to the default button. It is drawn and gets its mouse events in the
  /// window's thread; moving or resizing \a view moves or resizes the popup.
  /// On the window's thread.
  /// \param view The view to show, taken over; its frame is in screen
  /// coordinates. It must not be in a window or have a parent.
  /// \return The view, owned by the popup; nullptr if \a view is nullptr, has
  /// a parent or is in a window.
  View* open_popup(std::unique_ptr<View> view);
  /// Closes the popup of \a view and gives the view back; nullptr if \a view
  /// has no popup, or if it is one of the window's own (an open menu, the
  /// tooltip, a drag image), which close with what opened them.
  /// \param view The view open_popup() returned.
  /// \return The view, now owned by the caller; nullptr as above.
  [[nodiscard]] std::unique_ptr<View> close_popup(View* view);
  /// The open popups.
  /// \return The number of open popups, the window's own included.
  [[nodiscard]] std::int32_t count_popups() const;
  /// The view of popup \a index, or nullptr.
  /// \param index The popup's position, from 0.
  /// \return The view, owned by the popup; nullptr if \a index is out of
  /// range.
  [[nodiscard]] View* popup_at(std::int32_t index) const;

  // Hooks

  /// The window moved.
  /// \param new_position The content area's new left top corner, in screen
  /// coordinates.
  virtual void frame_moved(gfx::Point new_position);
  /// The content area changed its size.
  /// \param new_width The content area's new width, in logical pixels.
  /// \param new_height The content area's new height, in logical pixels.
  virtual void frame_resized(float new_width, float new_height);
  /// It became active or inactive; then the views' hooks are called.
  /// \param active true if it became active, false if inactive.
  virtual void window_activated(bool active);
  /// Its screen changed (msg_screen_changed): it moved to another one, or the
  /// screen's size or scale changed; \a screen_frame on the desktop, \a scale
  /// device pixels per logical pixel (Haiku: a color space). Nothing by
  /// default.
  /// \param screen_frame The screen's frame, in screen coordinates.
  /// \param scale Device pixels per logical pixel.
  virtual void screen_changed(gfx::Rect screen_frame, float scale);
  /// Hook: a menu of the window is about to open.
  virtual void menus_beginning();
  /// Hook: the menus of the window have closed.
  virtual void menus_ended();
  /// As Looper's, and ends the menus, the tooltip and a drag and closes the
  /// popups at once, while the window is whole: done callbacks and
  /// menus_ended() may use the subclass. On the window's thread. From another
  /// thread it is a programming error, asserted and ignored as a whole
  /// (ADR-138): the window neither quits nor closes anything; other threads
  /// send msg_quit_requested.
  void quit() override;
  /// The platform's events to the views, then as Looper's.
  /// \param message The message to dispatch; owned by the looper, not nullptr.
  /// \param handler The target handler, after the filters; in this looper, not
  /// nullptr.
  void dispatch_message(Message* message, Handler* handler) override;
  /// Answers its scripting properties "Active", "Frame", "Hidden" and "Title"
  /// (get and set); otherwise as Looper's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Its properties; "View" leads to the root view, whose children are the top
  /// views (Haiku: the top view), without taking the specifier.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This window for its own properties, the root view for "View",
  /// else Looper's answer; nullptr after an error was replied to \a message.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-window" and Looper's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  // Accessibility (accessibility::AccessibleTree)

  /// The window's: role window (dialog and modal for WindowFeel::modal_app),
  /// its title as name.
  /// \param info Receives the description; nothing happens for nullptr.
  virtual void get_accessible_info(accessibility::AccessibleInfo* info) const;
  /// Has assistive technology announce \a text ("Saved", "3 results"): a node
  /// of its own below the window, new for each announcement, so that the same
  /// text is announced again; empty \a text takes the last one away. On the
  /// window's thread; other threads send announce to its messenger.
  /// \param text The text to announce, UTF-8; empty takes the last one away.
  /// \param live How urgently it is announced: polite waits until the user is
  /// idle, assertive interrupts.
  void announce(std::string_view text,
                accessibility::AccessibleLive live =
                    accessibility::AccessibleLive::polite);
  /// The accessibility tree of the window: the window, then its shown views
  /// whose role is not none, each under the nearest such parent,
  /// with its bounds in window coordinates. The focus is the focus view or the
  /// nearest exposed view it is in, focused while the window is active.
  /// accessible_action does an action of a node. On the window's thread.
  /// \return The tree, a snapshot of this moment.
  [[nodiscard]] accessibility::AccessibleTree get_accessible_tree() const;

 private:
  friend class Application;
  friend class View;

  class PopupSurface;
  struct Shortcut;
  friend class widgets::details::MenuTracker;
  friend class widgets::Menu;
  friend class widgets::MenuItem;
  friend class widgets::MenuBar;
  friend class widgets::Alert;
  friend class widgets::PopUpMenu;
  friend class widgets::TextView;
  friend class widgets::FilePanel;
  friend class print::PrintJob;
  friend class widgets::ToolTipManager;
  friend class widgets::details::ToolTipPopup;
  friend struct details::WindowAccess;

  void add_dirty(const gfx::Rect& rect);
  void add_dirty(const View* root, const gfx::Rect& rect);
  [[nodiscard]] gfx::Point surface_origin(const View* root) const;
  void root_frame_changed(View* root);
  [[nodiscard]] PopupSurface* popup_of(const View* root) const;
  [[nodiscard]] PopupSurface* next_popup(
      std::vector<std::int32_t>& visited) const;
  void for_each_popup(const std::function<void(PopupSurface&)>& visit) const;
  void invalidate_all_views();
  [[nodiscard]] bool in_popup(const View* view) const;
  [[nodiscard]] View* view_with_token(std::int32_t token) const;
  void accessible_action(Message* message);
  void update_accessibility();
  static void add_accessible_children(accessibility::AccessibleTree& tree,
                                      const View* view, std::size_t parent,
                                      gfx::Point offset);
  static void add_accessible_view(accessibility::AccessibleTree& tree,
                                  const View* view, std::size_t parent,
                                  gfx::Point offset);
  void add_accessible_menus(accessibility::AccessibleTree& tree) const;
  void find_accessible_focus(accessibility::AccessibleTree& tree) const;
  void mark_accessible_focus(accessibility::AccessibleTree& tree) const;
  void popup_event(PopupSurface* popup, Message* message);
  void wheel_to_menus(const Message* message);
  View* open_popup_surface(std::unique_ptr<View> view, bool tooltip);
  [[nodiscard]] std::unique_ptr<View> close_popup_surface(View* view);
  void close_popups();
  void mouse_moved_for_tool_tip(gfx::Point screen);
  void mouse_idle_check();
  void check_tool_tip_owner(const View* under);
  void update_cursor(const View* under);
  void drop_event(Message* message);
  void take_drop_data(const Message& message);
  void drag_moved(gfx::Point where, const Message& drag);
  void start_drag(const Message& message, std::unique_ptr<gfx::Bitmap> image,
                  gfx::Point offset, Messenger reply_to);
  void drag_to(gfx::Point screen, bool drop);
  void end_drag();
  void drag_track(Message* track, const Messenger& reply_to);
  void publish_place(bool to_front);
  void view_cursor_changed(const View* view);
  void update_popup(PopupSurface& popup, const gfx::extension::Caps& caps,
                    const text::TextSystem& text);
  void add_fonts(const text::TextSystem& text);
  void present_main_list(const gfx::extension::Caps& caps,
                         const text::TextSystem& text);
  bool create_main_surface();
  [[nodiscard]] std::vector<gfx::Rect> surface_areas() const;
  bool draw_main_surface(const gfx::extension::Caps& caps,
                         const text::TextSystem& text);
  [[nodiscard]] std::expected<gfx::Bitmap, Error> take_snapshot(
      const SnapshotOptions& options, View* view);
  [[nodiscard]] std::expected<gfx::Bitmap, Error> capture_frame_now();
  [[nodiscard]] std::expected<gfx::DisplayListRef, Error> record_display_list(
      const SnapshotOptions& options, View* view,
      const gfx::extension::Caps& caps, float scale, bool background);
  [[nodiscard]] std::expected<gfx::DisplayListRef, Error> record_for_export(
      const SnapshotOptions& options, View* view);
  [[nodiscard]] std::expected<gfx::DisplayListRef, Error> record_for_print(
      const SnapshotOptions& options, View* view);
  void schedule_update();
  void update_system_menu_bar();
  [[nodiscard]] widgets::MenuItem* system_menu_item(std::uint64_t id) const;
  static Window* dispatching_window();
  void set_text_input_area(gfx::Rect rect, std::int32_t cursor);
  void clear_composition();
  void dispose_later(std::unique_ptr<View> view);
  [[nodiscard]] gfx::Rect platform_frame(gfx::Rect content) const;
  [[nodiscard]] gfx::Point content_offset() const;
  void to_content(Message* message) const;
  bool frame_mouse(Message* message);
  void resize_by_borders(float dx, float dy);
  void frame_tracking_moved(gfx::Point where, gfx::Point screen);
  void frame_tracking_released();
  void frame_mouse_moved(const Message& message, gfx::Point where);
  bool frame_mouse_down(const Message& message, gfx::Point where,
                        gfx::Point screen);
  void frame_changed();
  gfx::DisplayListRef with_frame(const gfx::DisplayListRef& content,
                                 const DrawEnvironment& environment);
  bool handle_key_down(std::string_view bytes, ModifierFlags modifiers);
  bool handle_shortcut(std::uint32_t key, ModifierFlags modifiers);
  void post_shortcut_message(const Shortcut& shortcut);
  void add_item_shortcut(std::uint32_t* key, ModifierFlags* modifiers,
                         widgets::MenuItem* item);
  [[nodiscard]] Shortcut* find_shortcut(std::uint32_t key,
                                        ModifierFlags modifiers) const;
  void remove_shortcut_to(std::uint32_t key, ModifierFlags modifiers,
                          const Handler* target);
  void view_detached(View* view);
  void set_focus(View* view);
  void set_mouse_capture(View* view);
  void update();
  void mouse_event(Message* message, View* root);
  void mouse_to_menus(std::uint32_t what, std::optional<MouseButtons> pressed,
                      gfx::Point screen, bool exited);
  [[nodiscard]] bool is_surface_root(const View* root) const;
  void mouse_down_to_views(MouseButtons buttons, View* under,
                           gfx::Point screen);
  void mouse_up_to_views(MouseButtons buttons, View* under, gfx::Point screen);
  bool mouse_moved_to_capture(View* under, gfx::Point screen, bool exited);
  void mouse_moved_over(View* under, gfx::Point screen);
  static void move_over(View*& hovered, View* under,
                        const std::function<gfx::Point(const View&)>& at,
                        const Message* drag);
  void key_event(Message* message);
  bool focus_context_menu();
  void key_to_views(std::uint32_t what, std::string_view bytes);
  [[nodiscard]] bool is_own_input(const Message& message,
                                  const Handler* handler) const;
  void on_delayed_invalidate(Handler* handler);
  bool blocked_input(const Message& message, const Handler* handler);
  void on_minimize(const Message& message);
  void on_pulse();
  void on_mouse(Message* message);
  void on_input_method(Message* message);
  void on_mouse_wheel(Message* message);
  void on_window_resized(const Message& message);
  void on_colors_updated(Message* message, Handler* handler);
  void on_look_changed(Message* message, Handler* handler);
  bool tell_views(Message* message);
  void on_system_menu_invoked(const Message& message);
  void on_window_activated(const Message& message);
  [[nodiscard]] std::expected<void, Error> script_active(const Message& message,
                                                         bool get, bool set,
                                                         Message* reply);
  [[nodiscard]] std::expected<void, Error> script_frame(const Message& message,
                                                        bool get, bool set,
                                                        Message* reply);
  [[nodiscard]] std::expected<void, Error> script_hidden(const Message& message,
                                                         bool get, bool set,
                                                         Message* reply);
  [[nodiscard]] std::expected<void, Error> script_title(const Message& message,
                                                        bool get, bool set,
                                                        Message* reply);
  void keyboard_navigation();
  [[nodiscard]] View* find_next_navigable(View* focus, ViewFlags flags) const;
  [[nodiscard]] View* find_previous_navigable(View* focus,
                                              ViewFlags flags) const;
  static View* last_view_child(View* parent);

  static std::vector<Messenger> windows();
  void update_modal();
  [[nodiscard]] bool blocked_by_modal(Messenger* modal) const;
  void resized(float width, float height, float scale);
  void layout_invalidated();
  void take_look();
  [[nodiscard]] std::shared_ptr<const look::ControlLook> frame_look() const;
  // NewGUI: a decorator of \a frame_look with the window's look, flags,
  // title, focus and content size; nullptr if the look has none
  [[nodiscard]] std::unique_ptr<look::WindowDecorator> make_decorator(
      const look::ControlLook& frame_look) const;
  [[nodiscard]] std::optional<gfx::Rect> screen_area() const;
  void need_pulse();
  void apply_feel();
  [[nodiscard]] bool front_in_subset() const;
  void tell_floating_subsets() const;
  void set_event_mask(View* view, EventMaskFlags mask);
  void set_key_capture(View* view);
  void begin_rect_tracking(gfx::Rect rect, ngui::RectTracking style);
  void end_rect_tracking();
  void track_rect(gfx::Point screen);
  [[nodiscard]] gfx::DisplayListRef with_tracking(
      gfx::DisplayListRef content) const;
  static void to_listeners(const std::vector<View*>& listeners,
                           const View* skip,
                           const std::function<void(View&)>& send);
  bool pulse(View* view);
  // The views from \a root down, parents first; with nullptr those of the
  // window and of its popups.
  [[nodiscard]] std::vector<View*> views_below(View* root) const;
  // Calls \a visit for each of \a views that still is a view of the window
  // when its turn comes: \a visit may take views out of the window and
  // destroy them, its own too.
  void visit_views_that_stay(const std::vector<View*>& views,
                             const std::function<void(View*)>& visit);
  static void visit_views_still_there(
      const std::vector<View*>& views, const std::uint64_t* changes,
      const std::function<std::vector<View*>()>& current,
      const std::function<void(View*)>& visit);
  [[nodiscard]] const look::Palette& frame_palette() const;
  void look_changed();

  std::string title_;
  // its place in the order the windows were made
  std::uint64_t serial_ = 0;
  WindowFlags flags_;
  WindowFeel feel_ = WindowFeel::normal;
  std::unique_ptr<View> root_;
  std::unique_ptr<platform::extension::PlatformWindow> platform_window_;
  // the items of the system's menu bar as passed on last
  std::vector<platform::extension::SystemMenuItem> system_menus_;
  std::unique_ptr<gfx::extension::Backend> backend_;
  gfx::extension::SurfaceRef surface_;
  // The text system whose fonts backend_ has.
  const text::TextSystem* fonts_of_ = nullptr;
  // how many of its fonts backend_ has, in the order of TextSystem::fonts()
  std::size_t fonts_added_ = 0;
  gfx::Rect frame_;
  float scale_ = 1;
  std::vector<gfx::Rect> dirty_;
  gfx::DisplayListRef last_frame_;
  // what the platform has, while it listens
  std::optional<accessibility::AccessibleTree> accessible_tree_;
  // the last announcement and how many there were
  std::string announcement_;
  accessibility::AccessibleLive announcement_live_ =
      accessibility::AccessibleLive::polite;
  std::uint32_t announcements_ = 0;
  std::uint64_t frame_count_ = 0;
  View* focus_ = nullptr;
  View* mouse_view_ = nullptr;
  View* capture_ = nullptr;
  MouseButtons buttons_;
  // set_event_mask(): the views that get every mouse or key event
  std::vector<View*> pointer_listeners_;
  std::vector<View*> key_listeners_;
  // set_mouse_event_mask() with EventMask::keyboard: the one that gets the
  // keys until the buttons are up
  View* key_capture_ = nullptr;
  // begin_rect_tracking(): the rectangle over the content
  struct RectTracking {
    gfx::Rect rect;
    ngui::RectTracking style;
  };
  std::optional<RectTracking> rect_tracking_;
  int hide_level_ = 1;
  bool update_pending_ = false;
  bool minimized_ = false;
  // away with its feel, is_hidden() unchanged (apply_feel()): floating_app
  // while the application is inactive, floating_subset also while the front
  // window is not in its subset
  bool hidden_by_feel_ = false;
  bool on_top_ = false;
  // add_to_subset(): the windows a subset feel is for
  std::vector<Messenger> subset_;
  WindowLook window_look_ = WindowLook::titled;
  // made for NewGUI's frames (transparent): set_look()
  // may add and remove them
  bool look_frames_ = false;
  // disable_updates()
  bool updates_disabled_ = false;
  // a frame waits for enable_updates() or end_view_transaction()
  bool update_deferred_ = false;
  Clock::Time pulse_rate_ = std::chrono::milliseconds(500);
  std::unique_ptr<MessageRunner> pulse_runner_;
  std::shared_ptr<const look::ControlLook> look_;
  // the application's colors for this frame
  look::Palette palette_;
  // set_control_look(), or nullptr for the current one.
  std::shared_ptr<const look::ControlLook> own_look_;
  widgets::Button* default_button_ = nullptr;
  gfx::Size min_size_ = {0, 0};
  gfx::Size max_size_ = {layout::size_unlimited, layout::size_unlimited};
  bool active_ = false;
  std::vector<std::unique_ptr<PopupSurface>> popups_;
  // the menu tracking that gets the events, while it runs
  widgets::details::MenuTracking* menu_tracking_ = nullptr;
  std::vector<std::unique_ptr<Shortcut>> shortcuts_;
  widgets::MenuBar* key_menu_bar_ = nullptr;
  bool no_quit_shortcut_ = false;
  // on the screen, from the last mouse event
  std::optional<gfx::Point> last_mouse_;
  // destroyed after the message being dispatched
  std::vector<std::unique_ptr<View>> disposals_;
  // the view under the mouse whose cursor shows
  const View* cursor_view_ = nullptr;
  // NewGUI (18.9): a resize cursor over
  // the part of NewGUI's frame that resizes, before
  // the cursor of the view under the mouse
  std::optional<StandardCursor> frame_cursor_;
  std::vector<std::string> drop_paths_;
  std::string drop_text_;
  bool drop_text_seen_ = false;
  // MIME data of a drop from another application
  Message drop_data_;
  // the view a drag is over (from outside or from a
  // window of the application)
  View* drag_view_ = nullptr;
  // counts view_detached(): a hook removed views
  std::uint64_t views_detached_ = 0;
  struct Drag;
  // a drag started in this window (drag_message())
  std::unique_ptr<Drag> drag_;
  // the message dragged over this window, for the
  // exit of its view
  std::optional<Message> drag_over_;
  // the tooltip shown, once one was
  std::unique_ptr<widgets::details::ToolTipPopup> tool_tip_;
  std::unique_ptr<MessageRunner> idle_runner_;
  Clock::Time last_move_{0};
  // the mouse moved and has not rested yet
  bool idle_pending_ = false;
  bool in_view_transaction_ = false;
  WindowAlignmentInfo alignment_;
  // views are drawn for PrintJob (View::is_printing())
  bool printing_ = false;
  // The content area needs a frame (not only popups).
  bool main_update_wanted_ = true;
  // the look that made decorator_, kept while it lives:
  // its code may be a plugin's (declared before it, so
  // that it goes after it)
  std::shared_ptr<const look::ControlLook> decorator_look_;
  // the frame NewGUI draws (WindowFrames::look),
  // nullptr for the window system's
  std::unique_ptr<look::WindowDecorator> decorator_;
  struct FrameTracking;
  // the mouse pressed on the frame
  std::unique_ptr<FrameTracking> frame_tracking_;
  // the frame needs drawing
  bool frame_dirty_ = false;
  // where zoom() found the window
  std::optional<gfx::Rect> previous_frame_;
  gfx::Size max_zoom_ = {layout::size_unlimited, layout::size_unlimited};
};

}  // namespace ngui
