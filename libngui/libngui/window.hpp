/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/flags.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/view.hpp>

namespace ngui::look {
class WindowDecorator;
}  // namespace ngui::look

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

/*! How a window looks (Haiku's window_look, as far as the platform can
    show it). */
enum class WindowLook : std::uint8_t {
  titled,    /*!< B_TITLED_WINDOW_LOOK */
  bordered,  /*!< B_BORDERED_WINDOW_LOOK: a frame without a title bar. */
  no_border, /*!< B_NO_BORDER_WINDOW_LOOK */
  document,  /*!< B_DOCUMENT_WINDOW_LOOK: titled, with the resize knob in the
                  content's corner (where scroll bars meet). */
  modal,     /*!< B_MODAL_WINDOW_LOOK: the border of a titled window without a
                  title bar, for dialogs. */
  floating   /*!< B_FLOATING_WINDOW_LOOK: a thinner border and a smaller title
                  bar, for palettes; with the window system's frame its
                  utility window (SDL_WINDOW_UTILITY: not in the task bar). */
};

/*! How a window behaves towards the other windows (Haiku's window_feel). */
enum class WindowFeel : std::uint8_t {
  normal,    /*!< B_NORMAL_WINDOW_FEEL */
  modal_app, /*!< B_MODAL_APP_WINDOW_FEEL: while it is shown, the other windows
                         of the application take no mouse and keyboard input,
                 their popups neither; a click on one of them brings it to the
                   front. Of several, the one shown last has the input. */
  floating_app, /*!< B_FLOATING_APP_WINDOW_FEEL: above the application's other
                        windows (a palette) while the application is active;
                    hidden while it is not, without is_hidden() changing
                   (Haiku's app_server does so). */
  floating_all, /*!< B_FLOATING_ALL_WINDOW_FEEL: above all windows, of all
                    applications. */
  modal_subset, /*!< B_MODAL_SUBSET_WINDOW_FEEL: as modal_app, but it takes the
                    input only of the windows of its subset (add_to_subset()).
                 */
  modal_all, /*!< B_MODAL_ALL_WINDOW_FEEL: as modal_app, and above all windows
                 (Haiku blocks all applications; here the others go on). */
  floating_subset /*!< B_FLOATING_SUBSET_WINDOW_FEEL: floats while the front
                      window of the application is one of its subset
                      (add_to_subset()), hidden otherwise, is_hidden()
                     unchanged.
                 */
};

/*! A look and a feel together (Haiku's window_type), for set_type(). */
enum class WindowType : std::uint8_t {
  titled,   /*!< B_TITLED_WINDOW: WindowLook::titled, WindowFeel::normal. */
  document, /*!< B_DOCUMENT_WINDOW: WindowLook::document, WindowFeel::normal.
             */
  modal,    /*!< B_MODAL_WINDOW: WindowLook::modal, WindowFeel::modal_app. */
  bordered, /*!< B_BORDERED_WINDOW: WindowLook::bordered, WindowFeel::normal.
             */
  untyped   /*!< B_UNTYPED_WINDOW: any other pair; set_type() leaves the
                 window as it is. */
};

/*! Window options (Haiku's B_NOT_RESIZABLE ...). */
enum class WindowFlag : std::uint32_t {
  not_resizable = 1u << 0, /*!< B_NOT_RESIZABLE */
  not_closable = 1u << 1, /*!< B_NOT_CLOSABLE: the close button does nothing. */
  quit_on_window_close = 1u << 2, /*!< B_QUIT_ON_WINDOW_CLOSE: the application
                                    quits with it. */
  auto_update_size_limits =
      1u << 3,            /*!< B_AUTO_UPDATE_SIZE_LIMITS: the size limits follow
                               the root view's minimum and maximum size. */
  not_zoomable = 1u << 4, /*!< B_NOT_ZOOMABLE: no zoom button in the frame
                              NewGUI draws (WindowFrames::look); zoom() still
                              works. */
  not_minimizable = 1u << 5 /*!< B_NOT_MINIMIZABLE: no minimize button in the
                                frame NewGUI draws (WindowFrames::look), where
                                its look has one; minimize() still works. */
};
LIBNGUI_FLAG_ENUM(WindowFlag)

/*! A set of WindowFlag. */
using WindowFlags = Flags<WindowFlag>;

/*! How Window::move_on_screen() brings a window onto the screen. */
enum class MoveOnScreenFlag : std::uint32_t {
  do_not_resize_to_fit = 1u
                         << 0, /*!< B_DO_NOT_RESIZE_TO_FIT: keeps the size, also
                                if the window is larger than the screen. */
  move_if_partially_offscreen = 1u << 1
  /*!< B_MOVE_IF_PARTIALLY_OFFSCREEN: moves a window that is
       partly off the screen just as far as needed (else it
       is centered). */
};
LIBNGUI_FLAG_ENUM(MoveOnScreenFlag)

/*! A set of MoveOnScreenFlag. */
using MoveOnScreenFlags = Flags<MoveOnScreenFlag>;

/*! What Window::set_window_alignment() counts in (Haiku's
    window_alignment). */
enum class WindowAlignment : std::uint8_t {
  byte, /*!< B_BYTE_ALIGNMENT: bytes of the frame buffer. */
  pixel /*!< B_PIXEL_ALIGNMENT: pixels. */
};

/*! A window alignment as Window::get_window_alignment() gives it: steps and
    offsets of the content area's left edge, width, top edge and height. */
struct WindowAlignmentInfo {
  WindowAlignment mode = WindowAlignment::pixel;
  /*!< What the values count. */
  std::int32_t h = 0;             /*!< Step of the left edge; 0 none. */
  std::int32_t h_offset = 0;      /*!< Offset of the left edge. */
  std::int32_t width = 0;         /*!< Step of the width; 0 none. */
  std::int32_t width_offset = 0;  /*!< Offset of the width. */
  std::int32_t v = 0;             /*!< Step of the top edge; 0 none. */
  std::int32_t v_offset = 0;      /*!< Offset of the top edge. */
  std::int32_t height = 0;        /*!< Step of the height; 0 none. */
  std::int32_t height_offset = 0; /*!< Offset of the height. */

  bool operator==(const WindowAlignmentInfo&) const = default;
  /*!< All the same. */
};

/*! A window (module G9), as Haiku's BWindow: a looper with a window of the
    platform and a tree of views below its root view, which covers the
    content area. It distributes the platform's events to the views and
    draws them.

    Life: made on any thread before it runs, then handed to its thread with
    Looper::run() (CONVENTION.md, section N2.4); show() makes it visible. Its
    platform window is created in the constructor if an application with a
    platform runs; without one the window still records and renders, for
    tests.

    Frames: an invalidate() of a view, a change of the tree or of a frame
    asks for a frame. The window puts the views' DisplayLists together
    (specification 11.4), renders them with its backend into its window
    surface and hands the changed areas to the platform's presenter.

    Events, as in Haiku: mouse events go to the view under the mouse,
    unless a view asked for them with set_mouse_event_mask() in mouse_down(),
    which then gets them until the buttons are up (controls track a click
    this way). Key events go to the focus view; Tab moves the focus through
    the views with ViewFlag::navigable (a view's default key_down() does
    that, so views that use Tab themselves override it), Option+Tab through
    those with navigable_jump, Shift goes backwards. The close button asks
    quit_requested().

    The application knows its windows: Application::quit_requested() asks
    them, and windows left when the application ends are quit.
*/
class LIBNGUI_EXPORT Window : public Looper {
 public:
  Window(gfx::Rect frame, std::string_view title,
         WindowLook look = WindowLook::titled, WindowFlags flags = {});
  /*!< A hidden window; \a frame is the content area on the
       desktop. */
  Window(gfx::Rect frame, std::string_view title, WindowLook look,
         WindowFeel feel, WindowFlags flags = {});
  /*!< A hidden window with \a feel. */
  ~Window() override;
  /*!< Destroys its views and closes its platform window. */

  std::expected<void, Error> use_backend(
      std::unique_ptr<gfx::extension::Backend> backend);
  /*!< The backend to render with, before the first frame;
       otherwise the one of BackendRegistry::get_default() with
       the highest priority. The window adds the fonts of
       TextSystem::get_default() to it (Backend::add_font()). */

  // Views

  View* add_child(std::unique_ptr<View> child, View* before = nullptr);
  /*!< Adds \a child to the root view. */
  std::unique_ptr<View> remove_child(View* child);
  /*!< Takes a child of the root view back. */
  std::int32_t count_children() const;
  /*!< The children of the root view. */
  View* child_at(std::int32_t index) const;
  /*!< Child \a index of the root view. */
  View* find_view(std::string_view name) const;
  /*!< The first view called \a name. */
  View* find_view(gfx::Point where) const;
  /*!< The visible view deepest in the tree at \a where
       (content-area coordinates), the root view if no other;
       nullptr outside. */
  View* current_focus() const;
  /*!< The view with the focus, nullptr if none. */
  View* last_mouse_moved_view() const;
  /*!< The view the mouse was last over in the content
       area (the one that got mouse_moved()), nullptr if
       none or it was removed. On the window's thread. */
  View* root_view() const;
  /*!< The view that covers the content area. */

  // Look and default button (module W2)

  const look::ControlLook& look() const;
  /*!< The look of this cycle: taken at the start of each
       layout and drawing cycle (rule L10), the window's own
       (set_control_look()) or LookRegistry::default_look(), and
       kept until the next one. */
  std::expected<void, Error> set_control_look(std::string_view id);
  /*!< Gives the window a look of its own that overrides the
       current one (18.5), e.g. for a live preview; an empty
       \a id goes back to the current one. Lays out and draws
       anew. not_found or not_supported as
       LookRegistry::find() for the window's backend; the
       look is unchanged then. Call with the window locked. */
  widgets::Button* default_button() const;
  /*!< The button Enter invokes, or nullptr; while the
       focus is in a popup, Enter goes to the focus. */
  void set_default_button(widgets::Button* button);
  /*!< Makes \a button (a view of this window) the default
       button, the old one an ordinary one; nullptr for
       none. */

  // Layout (module G10)

  layout::Layout* set_layout(std::unique_ptr<layout::Layout> layout);
  /*!< The layout of the root view (View::set_layout()). */
  layout::Layout* get_layout() const;
  /*!< The root view's layout, or nullptr. */
  layout::LayoutItem* add_child(std::unique_ptr<layout::LayoutItem> child);
  /*!< Adds \a child to the root view's layout. */
  void invalidate_layout(bool descendants = false);
  /*!< View::invalidate_layout() of the root view. */
  void layout(bool force);
  /*!< Updates the size limits (auto_update_size_limits) and
       lays out the views. Done before each frame in which
       a layout was invalidated. */
  void resize_to_preferred();
  /*!< Resizes to the root view's preferred size within its
       minimum and maximum. */
  void set_size_limits(float min_width, float max_width, float min_height,
                       float max_height);
  /*!< Limits the size of the content area (ignored if a
       minimum is above its maximum; a negative minimum
       becomes 0, a maximum below it the minimum); resizes
       the window into the limits. */
  void get_size_limits(float* min_width, float* max_width, float* min_height,
                       float* max_height) const;
  /*!< The limits; each pointer may be nullptr. */
  void update_size_limits();
  /*!< With auto_update_size_limits: the limits from the root
       view's minimum and maximum size. */

  // The window

  void show();
  /*!< Makes it visible; nested with hide(), as in Haiku. */
  void hide();
  /*!< Hides it. */
  bool is_hidden() const;
  /*!< Hidden. */
  gfx::Rect frame() const;
  /*!< The content area on the desktop. */
  gfx::Rect decorator_frame() const;
  /*!< The window with its frame (border and tab) on the
       desktop: the one NewGUI draws (WindowFrames::look),
       else the window system's if it tells it; else, as
       Haiku without decorator settings, a border of 5
       (Bordered: 1, no_border: none) and no tab. */
  gfx::Rect bounds() const;
  /*!< The content area in its own coordinates. */
  void move_to(gfx::Point where);
  /*!< Moves the content area's left top corner. */
  void resize_to(float width, float height);
  /*!< Resizes the content area, within the size limits. */
  void move_by(float dx, float dy);
  /*!< Moves the content area by \a dx, \a dy. */
  void resize_by(float dw, float dh);
  /*!< Grows the content area by \a dw, \a dh, within the
       size limits. */
  void center_in(const gfx::Rect& rect);
  /*!< Moves the content area into the middle of \a rect (on
       the desktop), on whole pixels; it keeps its size. */
  void center_on_screen();
  /*!< center_in() the screen the window is on (its middle;
       else the first screen), without the system's panels
       (Haiku: the whole screen). Nothing without a
       platform. */
  void move_on_screen(MoveOnScreenFlags flags = {});
  /*!< Brings the window with its frame (decorator_frame())
       onto the screen it is on, without the system's
       panels, as Haiku's: first shrinks it to fit (unless
       do_not_resize_to_fit); a window wholly off the screen,
       or partly without move_if_partially_offscreen, is
       centered (center_on_screen()), else moved just as far
       as needed. Nothing without a platform. */
  gfx::Point convert_to_screen(gfx::Point point) const;
  /*!< \a point of the content area on the desktop. */
  gfx::Rect convert_to_screen(const gfx::Rect& rect) const;
  /*!< \a rect of the content area on the desktop. */
  gfx::Point convert_from_screen(gfx::Point point) const;
  /*!< \a point of the desktop in the content area. */
  gfx::Rect convert_from_screen(const gfx::Rect& rect) const;
  /*!< \a rect of the desktop in the content area. */
  void zoom();
  /*!< Haiku's zoom(): makes the window as large as the
       screen allows without the system's panels (Haiku:
       Deskbar), within the zoom and size limits and with
       its frame, or puts it back where it was if it has
       that size; through the hook zoom(origin, width,
       height). The zoom button calls it. */
  virtual void zoom(gfx::Point origin, float width, float height);
  /*!< The hook of zoom(): moves the content area's left top
       corner to \a origin and resizes it. */
  void set_zoom_limits(float max_width, float max_height);
  /*!< The largest content area zoom() gives. */
  const std::string& title() const;
  /*!< The title. */
  void set_title(std::string_view title);
  /*!< Changes the title. */
  WindowFlags flags() const;
  /*!< Its flags. */
  bool is_active() const;
  /*!< It has the focus of the window system. */
  bool is_front() const;
  /*!< It is shown, not minimized, and in front of the
       application's other such windows (the one activated
       or shown last). Haiku asks the app_server for the
       front window of the whole screen; other programs'
       windows are not known here. */
  virtual void minimize(bool minimize);
  /*!< Minimizes it, or with false brings it back, as
       Haiku's: not a modal or hidden window. Also the hook
       of msg_minimize: called so when the user minimizes it
       or brings it back. */
  bool is_minimized() const;
  /*!< It is minimized. */
  std::expected<void, Error> send_behind(const Messenger& window);
  /*!< Puts it right behind \a window, another window of
       the application (Haiku takes a Window*), or with an
       invalid messenger behind all windows; is_front()
       follows. invalid_argument for itself or a messenger
       that is no window of the application;
       not_supported where the window system does not let a
       program restack its windows (Wayland), the order then
       unchanged. */
  void activate(bool active = true);
  /*!< Brings it to the front with the focus (Haiku: false
       gives the focus away; NewGUI: does nothing). */
  void set_look(WindowLook look);
  /*!< Changes how it looks while it is there, as Haiku's:
       the frame NewGUI draws (WindowFrames::look) or the
       window system's follows, the content keeps its
       place and size. A window made without a frame of
       NewGUI's gets the system's; the system's utility
       window of Floating comes only with the window as
       made (SDL). */
  WindowLook window_look() const;
  /*!< How it looks (Haiku's Look(); here look() is the
       control look of its views). */
  void set_type(WindowType type);
  /*!< Its look and feel as \a type says (Haiku's
       set_type()); nothing for WindowType::untyped. */
  WindowType type() const;
  /*!< The type of its look and feel, Untyped for a pair
       no type has. */
  void set_feel(WindowFeel feel);
  /*!< How it behaves towards the other windows. */
  WindowFeel feel() const;
  /*!< Its feel. */
  bool is_modal() const;
  /*!< Its feel is modal (modal_app, modal_subset,
       modal_all). */
  bool is_floating() const;
  /*!< Its feel is floating (floating_app, floating_all,
       floating_subset). */
  bool is_offscreen_window() const;
  /*!< Always false: NewGUI has no windows that draw into
       a bitmap (Haiku: those of BBitmap's views). */
  std::expected<void, Error> add_to_subset(const Messenger& window);
  /*!< Adds \a window, another window of the application
       with the normal feel, to its subset, as Haiku's
       (which takes a Window*): a modal_subset window then
       takes its input, a floating_subset window floats
       above it. invalid_argument for another feel of
       either, or a messenger that is no window. */
  std::expected<void, Error> remove_from_subset(const Messenger& window);
  /*!< Takes \a window out of its subset; invalid_argument
       if it is not in it. */

  gfx::DisplayListRef display_list() const;
  /*!< The DisplayList of the last frame (for screenshots,
       specification 19.1); nullptr before the first. */
  std::uint64_t frame_count() const;
  /*!< Frames drawn so far. */
  void update_if_needed();
  /*!< Draws a frame now if one is due, as Haiku's. */
  void disable_updates();
  /*!< Draws no frames until enable_updates(), as Haiku's:
       the changes meanwhile (invalidations, layout) show
       together afterwards. Not counted: one
       enable_updates() ends any number of these. */
  void enable_updates();
  /*!< Draws again, at once what changed meanwhile. */
  bool needs_update() const;
  /*!< Whether a frame is due that has not been drawn yet
       (also one disable_updates() or a view transaction
       holds back). */
  void begin_view_transaction();
  /*!< Holds the frames back, like disable_updates(), until
       end_view_transaction(), so that changes to several
       views show together (Haiku: they reach the
       app_server together). */
  void end_view_transaction();
  /*!< Ends it; a held back frame is drawn. */
  bool in_view_transaction() const;
  /*!< Between the two. */
  void flush() const;
  /*!< Nothing: NewGUI talks to no app_server; each frame
       goes out when it is drawn. */
  void sync() const;
  /*!< Nothing, as flush(). */
  std::expected<void, Error> set_decorator_settings(const Message& settings);
  /*!< Sets the float "tab location" (pixels from the left
       of the frame) of the frame NewGUI draws, as Haiku's
       decorators take it. not_supported for a window in the
       window system's frame. */
  std::expected<void, Error> get_decorator_settings(Message* settings) const;
  /*!< The rect "tab frame" (on the desktop, as Haiku's),
       float "border width" and float "tab location" of the
       frame NewGUI draws, added to \a settings.
       not_supported for a window in the window system's
       frame. */
  std::expected<void, Error> set_window_alignment(
      WindowAlignment mode, std::int32_t h, std::int32_t h_offset = 0,
      std::int32_t width = 0, std::int32_t width_offset = 0, std::int32_t v = 0,
      std::int32_t v_offset = 0, std::int32_t height = 0,
      std::int32_t height_offset = 0);
  /*!< Keeps the alignment for get_window_alignment(); it
       does not move or size the window, as Haiku's
       app_server does not either. invalid_argument for a
       negative step or an offset not below its step. */
  WindowAlignmentInfo get_window_alignment() const;
  /*!< As set; no steps at first. */

  void set_pulse_rate(Clock::Time rate);
  /*!< The interval at which the views with
       ViewFlag::pulse_needed get View::pulse(); 0 stops
       it. 500 ms by default, as Haiku's. The pulse runs
       only while such a view is in the window. */
  Clock::Time pulse_rate() const;
  /*!< The interval of the views' pulse(). */

  std::future<std::expected<gfx::Bitmap, Error>> snapshot(
      const SnapshotOptions& options = {});
  /*!< The window rendered anew into a bitmap (B_RGBA32,
       specification 19.1, level a): its current views,
       after pending layout and drawing (S1), as its
       backend draws them in CPU raster at the same scale,
       bit for bit (S2); also hidden. From any thread while
       it lives (see the Messenger form). */
  static std::future<std::expected<gfx::Bitmap, Error>> snapshot(
      const Messenger& window, const SnapshotOptions& options = {});
  /*!< snapshot() of the window \a window; not_found if it
       is gone. On that window's own thread the result is
       ready at once, also in its message filters. On the
       main thread of a running application the call waits
       for the window, doing the platform's work for the
       main thread meanwhile (the window may need it), and
       the result is ready then. From another window's
       thread, waiting for the future deadlocks if
       \a window waits for that one at the same time. */
  std::future<std::expected<gfx::Bitmap, Error>> capture_frame();
  /*!< The frame shown last, as it is (level b); not_found
       before the first. From any thread while it lives. */
  static std::future<std::expected<gfx::Bitmap, Error>> capture_frame(
      const Messenger& window);
  /*!< capture_frame() of the window \a window; on its
       own thread and on the main thread at once, as
       snapshot(). */
  std::future<std::expected<gfx::DisplayListRef, Error>> record(
      const SnapshotOptions& options = {});
  /*!< The window recorded anew as a DisplayList, for an
       export (gfx::export_svg(), gfx::export_pdf(),
       printing; specification 19): its current views
       after pending layout and drawing (S1) on the panel
       background, over its bounds or \a options' area,
       which become the list's bounds(); drawn for
       \a options' backend (the window's if empty) at its
       scale. From any thread while it lives. */
  static std::future<std::expected<gfx::DisplayListRef, Error>> record(
      const Messenger& window, const SnapshotOptions& options = {});
  /*!< record() of the window \a window; not_found if it
       is gone. On its own thread and on the main thread at
       once, as snapshot(). */

  // Keyboard shortcuts

  void add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                    std::unique_ptr<Message> message);
  /*!< Sends \a message to the window when \a key is typed
       with \a modifiers; Command is always needed, unless
       Modifier::no_command is given. Replaces a shortcut
       of the same keys. */
  void add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                    std::unique_ptr<Message> message, Handler* target);
  /*!< As above, to \a target; nullptr for the focus view
       (or the window without one). A shortcut for a view
       is removed when the view leaves the window. */
  void remove_shortcut(std::uint32_t key, ModifierFlags modifiers);
  /*!< Removes the shortcut; Command+Q too, which is not a
       real one. */
  bool has_shortcut(std::uint32_t key, ModifierFlags modifiers) const;
  /*!< Whether there is such a shortcut. */

  void set_key_menu_bar(widgets::MenuBar* bar);
  /*!< The menu bar Command+Escape opens (a menu bar
       sets itself when attached). */
  widgets::MenuBar* key_menu_bar() const;
  /*!< The menu bar Command+Escape opens, or nullptr. */

  // Popups (NewGUI): menus and tooltips of the window

  View* open_popup(std::unique_ptr<View> view);
  /*!< Shows \a view in a popup of the window, at its frame,
       which is on the screen: a surface without frame
       above the window that gets no keyboard focus; keys
       go to the window's focus, also in the popup, and
       Enter there not to the default button. It is
       drawn and gets its mouse events in the window's
       thread; moving or resizing \a view moves or
       resizes the popup. From the window's thread. */
  std::unique_ptr<View> close_popup(View* view);
  /*!< Closes the popup of \a view and gives the view back;
       nullptr if \a view has no popup, or if it is one of
       the window's own (an open menu, the tooltip, a drag
       image), which close with what opened them. */
  std::int32_t count_popups() const;
  /*!< The open popups. */
  View* popup_at(std::int32_t index) const;
  /*!< The view of popup \a index, or nullptr. */

  // Hooks

  virtual void frame_moved(gfx::Point new_position);
  /*!< The window moved. */
  virtual void frame_resized(float new_width, float new_height);
  /*!< The content area changed its size. */
  virtual void window_activated(bool active);
  /*!< It became active or inactive; then the views'
       hooks are called. */
  virtual void screen_changed(gfx::Rect screen_frame, float scale);
  /*!< Its screen changed (msg_screen_changed): it moved to
       another one, or the screen's size or scale changed;
       \a screen_frame on the desktop, \a scale device pixels
       per logical pixel (Haiku: a color space). Nothing by
       default. */
  virtual void menus_beginning();
  /*!< Hook: a menu of the window is about to open. */
  virtual void menus_ended();
  /*!< Hook: the menus of the window have closed. */
  void quit() override;
  /*!< As Looper's, and ends the menus, the tooltip and a
       drag and closes the popups at once, while the window
       is whole: done callbacks and menus_ended() may use the
       subclass. */
  void dispatch_message(Message* message, Handler* handler) override;
  /*!< The platform's events to the views, then as
       Looper's. */
  void message_received(Message* message) override;
  /*!< Answers its scripting properties "Active", "Frame",
       "Hidden" and "Title" (get and set); otherwise as
       Looper's. */
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Its properties; "View" leads to the root view, whose
       children are the top views (Haiku: the top view),
       without taking the specifier. */
  std::expected<void, Error> get_supported_suites(Message* data) override;
  /*!< "suite/vnd.Be-window" and Looper's. */

  // Accessibility (toolkit scope 11.3, ngui/Accessibility.h)

  virtual void get_accessible_info(accessibility::AccessibleInfo* info) const;
  /*!< The window's: role window (dialog and modal for
       WindowFeel::modal_app), its title as name. */
  void announce(std::string_view text,
                accessibility::AccessibleLive live =
                    accessibility::AccessibleLive::polite);
  /*!< Has assistive technology announce \a text ("Saved",
       "3 results"): a node of its own below the window,
       new for each announcement, so that the same text
       is announced again; empty \a text takes the last
       one away. On the window's thread; other threads
       send announce to its messenger. */
  accessibility::AccessibleTree get_accessible_tree() const;
  /*!< The accessibility tree of the window, on its
       thread: the window, then its shown views whose role
       is not none, each under the nearest such parent,
       with its bounds in window coordinates. The focus
       is the focus view or the nearest exposed view it is
       in, focused while the window is active.
       accessible_action does an action of a node. */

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
  gfx::Point surface_origin(const View* root) const;
  void root_frame_changed(View* root);
  PopupSurface* popup_of(const View* root) const;
  bool in_popup(const View* view) const;
  View* view_with_token(std::int32_t token) const;
  void accessible_action(Message* message);
  void update_accessibility();
  void popup_event(PopupSurface* popup, Message* message);
  void wheel_to_menus(const Message* message);
  View* open_popup_surface(std::unique_ptr<View> view, bool tooltip);
  std::unique_ptr<View> close_popup_surface(View* view);
  void close_popups();
  void mouse_moved_for_tool_tip(gfx::Point screen);
  void mouse_idle_check();
  void check_tool_tip_owner(const View* under);
  void update_cursor(const View* under);
  void drop_event(Message* message);
  void drag_moved(gfx::Point where, const Message& drag);
  void start_drag(const Message& message, std::unique_ptr<gfx::Bitmap> image,
                  gfx::Point offset, Messenger reply_to);
  void drag_to(gfx::Point screen, bool drop);
  void end_drag();
  void drag_track(Message* track);
  void publish_place(bool to_front);
  void view_cursor_changed(const View* view);
  void update_popup(PopupSurface& popup, const gfx::extension::Caps& caps,
                    const text::TextSystem& text);
  void add_fonts(const text::TextSystem& text);
  std::expected<gfx::Bitmap, Error> take_snapshot(
      const SnapshotOptions& options, View* view);
  std::expected<gfx::Bitmap, Error> capture_frame_now();
  std::expected<gfx::DisplayListRef, Error> record_display_list(
      const SnapshotOptions& options, View* view,
      const gfx::extension::Caps& caps, float scale, bool background);
  std::expected<gfx::DisplayListRef, Error> record_for_export(
      const SnapshotOptions& options, View* view);
  std::expected<gfx::DisplayListRef, Error> record_for_print(
      const SnapshotOptions& options, View* view);
  void schedule_update();
  void update_system_menu_bar();
  widgets::MenuItem* system_menu_item(std::uint64_t id) const;
  static Window* dispatching_window();
  void set_text_input_area(gfx::Rect rect, std::int32_t cursor);
  void clear_composition();
  void dispose_later(std::unique_ptr<View> view);
  gfx::Rect platform_frame(gfx::Rect content) const;
  gfx::Point content_offset() const;
  void to_content(Message* message) const;
  bool frame_mouse(Message* message);
  void frame_changed();
  gfx::DisplayListRef with_frame(const gfx::DisplayListRef& content,
                                 const DrawEnvironment& environment);
  bool handle_key_down(Message* event);
  void add_item_shortcut(std::uint32_t* key, ModifierFlags* modifiers,
                         widgets::MenuItem* item);
  Shortcut* find_shortcut(std::uint32_t key, ModifierFlags modifiers) const;
  void view_detached(View* view);
  void set_focus(View* view);
  void set_mouse_capture(View* view);
  void update();
  void mouse_event(Message* message, View* root);
  void key_event(Message* message);
  void keyboard_navigation();
  View* find_next_navigable(View* focus, ViewFlags flags) const;
  View* find_previous_navigable(View* focus, ViewFlags flags) const;
  View* last_view_child(View* parent) const;

  static std::vector<Messenger> windows();
  void update_modal();
  bool blocked_by_modal(Messenger* modal) const;
  void resized(float width, float height, float scale);
  void layout_invalidated();
  void take_look();
  std::shared_ptr<const look::ControlLook> frame_look() const;
  std::optional<gfx::Rect> screen_area() const;
  void need_pulse();
  void apply_feel();
  bool front_in_subset() const;
  void tell_floating_subsets() const;
  void set_event_mask(View* view, EventMaskFlags mask);
  void set_key_capture(View* view);
  void begin_rect_tracking(gfx::Rect rect, ngui::RectTracking style);
  void end_rect_tracking();
  void track_rect(gfx::Point screen);
  gfx::DisplayListRef with_tracking(gfx::DisplayListRef content) const;
  void to_listeners(const std::vector<View*>& listeners, const View* skip,
                    const std::function<void(View&)>& send);
  bool pulse(View* view);
  const look::Palette& frame_palette() const;
  void look_changed();

  std::string title_;
  std::uint64_t serial_ = 0;
  // its place in the order the windows were made
  WindowFlags flags_;
  WindowFeel feel_ = WindowFeel::normal;
  std::unique_ptr<View> root_;
  std::unique_ptr<platform::extension::PlatformWindow> platform_window_;
  std::vector<platform::extension::SystemMenuItem> system_menus_;
  // passed on last (module P3)
  std::unique_ptr<gfx::extension::Backend> backend_;
  gfx::extension::SurfaceRef surface_;
  const text::TextSystem* fonts_of_ = nullptr;
  std::size_t fonts_added_ = 0;
  // The text system whose fonts backend_ has.
  gfx::Rect frame_;
  float scale_ = 1;
  std::vector<gfx::Rect> dirty_;
  gfx::DisplayListRef last_frame_;
  std::optional<accessibility::AccessibleTree> accessible_tree_;
  std::string announcement_;
  accessibility::AccessibleLive announcement_live_ =
      accessibility::AccessibleLive::polite;
  std::uint32_t announcements_ = 0;
  // the last announcement and how many there were
  // what the platform has, while it listens
  std::uint64_t frame_count_ = 0;
  View* focus_ = nullptr;
  View* mouse_view_ = nullptr;
  View* capture_ = nullptr;
  std::uint32_t buttons_ = 0;
  // set_event_mask(): the views that get every mouse or key event;
  // set_mouse_event_mask(Keyboard): the one that gets the keys until
  // the buttons are up
  std::vector<View*> pointer_listeners_;
  std::vector<View*> key_listeners_;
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
  bool hidden_by_feel_ = false;
  // floating_app while the application is inactive
  bool on_top_ = false;
  std::vector<Messenger> subset_;
  // add_to_subset(): the windows a subset feel is for
  WindowLook window_look_ = WindowLook::titled;
  bool look_frames_ = false;
  // made for NewGUI's frames (transparent): set_look()
  // may add and remove them
  bool updates_disabled_ = false;
  // disable_updates(); a frame waits meanwhile
  bool update_deferred_ = false;
  Clock::Time pulse_rate_ = std::chrono::milliseconds(500);
  std::unique_ptr<MessageRunner> pulse_runner_;
  std::shared_ptr<const look::ControlLook> look_;
  look::Palette palette_;
  // the application's colors for this frame
  std::shared_ptr<const look::ControlLook> own_look_;
  // set_control_look(), or nullptr for the current one.
  widgets::Button* default_button_ = nullptr;
  gfx::Size min_size_ = {0, 0};
  gfx::Size max_size_ = {layout::size_unlimited, layout::size_unlimited};
  bool active_ = false;
  std::vector<std::unique_ptr<PopupSurface>> popups_;
  widgets::details::MenuTracking* menu_tracking_ = nullptr;
  // the menu tracking that gets the events, while it runs
  std::vector<std::unique_ptr<Shortcut>> shortcuts_;
  widgets::MenuBar* key_menu_bar_ = nullptr;
  bool no_quit_shortcut_ = false;
  std::optional<gfx::Point> last_mouse_;
  // on the screen, from the last mouse event
  std::vector<std::unique_ptr<View>> disposals_;
  // destroyed after the message being dispatched
  const View* cursor_view_ = nullptr;
  std::optional<std::uint8_t> frame_cursor_;
  // NewGUI (18.9): a resize cursor (a StandardCursor) over
  // the part of NewGUI's frame that resizes, before
  // the cursor of the view under the mouse
  std::vector<std::string> drop_paths_;
  std::string drop_text_;
  bool drop_text_seen_ = false;
  Message drop_data_;
  // MIME data of a drop from another application
  View* drag_view_ = nullptr;
  std::uint64_t views_detached_ = 0;
  // counts view_detached(): a hook removed views
  // the view a drag is over (from outside or from a
  // window of the application)
  struct Drag;
  std::unique_ptr<Drag> drag_;
  // a drag started in this window (drag_message())
  std::optional<Message> drag_over_;
  // the message dragged over this window, for the
  // exit of its view
  // the view under the mouse whose cursor shows
  std::unique_ptr<widgets::details::ToolTipPopup> tool_tip_;
  // the tooltip shown, once one was
  std::unique_ptr<MessageRunner> idle_runner_;
  Clock::Time last_move_{0};
  bool idle_pending_ = false;
  bool in_view_transaction_ = false;
  WindowAlignmentInfo alignment_;
  bool printing_ = false;
  // views are drawn for PrintJob (View::is_printing())
  // the mouse moved and has not rested yet
  bool main_update_wanted_ = true;
  // The content area needs a frame (not only popups).
  std::shared_ptr<const look::ControlLook> decorator_look_;
  // the look that made decorator_, kept while it lives:
  // its code may be a plugin's (declared before it, so
  // that it goes after it)
  std::unique_ptr<look::WindowDecorator> decorator_;
  // the frame NewGUI draws (WindowFrames::look),
  // nullptr for the window system's
  struct FrameTracking;
  std::unique_ptr<FrameTracking> frame_tracking_;
  // the mouse pressed on the frame
  bool frame_dirty_ = false;
  // the frame needs drawing
  std::optional<gfx::Rect> previous_frame_;
  // where zoom() found the window
  gfx::Size max_zoom_ = {layout::size_unlimited, layout::size_unlimited};
};

}  // namespace ngui
