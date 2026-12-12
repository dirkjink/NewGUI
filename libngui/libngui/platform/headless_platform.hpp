/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui::platform {

class HeadlessPlatform;

/*! A window of the HeadlessPlatform: no window system behind it. It keeps
    what is done to it and the last frame shown, and sends events to its
    Window the way a window system does (send()). Thread-safe.
*/
class LIBNGUI_EXPORT HeadlessWindow final : public extension::PlatformWindow {
 public:
  /*! The last frame shown, as the window's CPU surface had it. */
  struct PresentedFrame {
    std::int32_t width = 0;  /*!< Device pixels. */
    std::int32_t height = 0; /*!< Device pixels. */
    std::size_t stride = 0;  /*!< Bytes per row. */
    gfx::extension::PixelFormat format =
        gfx::extension::PixelFormat::rgba8_premul;
    /*!< Byte order and alpha. */
    std::vector<std::byte> bytes; /*!< The pixels. */
  };

  ~HeadlessWindow() override;
  /*!< Leaves its platform's list. */

  void set_title(std::string_view title) override;
  /*!< Keeps the title. */
  void show() override;
  /*!< Marks it shown and puts it in front
       (HeadlessPlatform::stacking_order()). */
  void hide() override;
  /*!< Marks it hidden. */
  void move_to(gfx::Point where) override;
  /*!< Moves its frame. */
  void resize_to(gfx::Size size) override;
  /*!< Resizes its frame. */
  void set_size_limits(gfx::Size min, gfx::Size max) override;
  /*!< Keeps the limits. */
  gfx::Rect frame() const override;
  /*!< Its content area on the virtual screen. */
  float scale() const override;
  /*!< The virtual screen's scale. */
  gfx::extension::NativeWindow native() const override;
  /*!< Its size and scale, no handle: windows render
       into CPU surfaces. */
  void set_target(Messenger target) override;
  /*!< Where send() sends. */
  std::expected<void, Error> send_behind(
      extension::PlatformWindow* other) override;
  /*!< Puts it right behind \a other (a window of this
       platform), or with nullptr behind all, in
       HeadlessPlatform::stacking_order(). */
  void set_always_on_top(bool on_top) override;
  /*!< Records it (is_always_on_top()). */
  void set_decorated(bool decorated) override;
  /*!< Records it (is_decorated()). */
  void minimize(bool minimize) override;
  /*!< Records it and answers, as a window system,
       with msg_minimize to the target. */
  void activate() override;
  /*!< Puts it in front and makes it the active window:
       msg_window_activated to it, and with "active" false to
       the one before; if no window was active,
       msg_app_activated to the application. */
  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override;
  /*!< Keeps a copy of \a pixels as the last frame. */
  bool is_accessibility_active() const override;
  /*!< As set_accessibility_active() set it; false at
       first. */
  void update_accessibility(const accessibility::AccessibleTree& tree) override;
  /*!< Keeps \a tree as the last one and counts it. */
  bool can_drag_to_system() const override;
  /*!< Options::system_drag, for a window that is no
       popup. */
  std::expected<void, Error> start_system_drag(
      std::vector<extension::DragItem> items) override;
  /*!< Keeps \a items as a drag to the system. */
  bool has_system_menu_bar() const override;
  /*!< Options::system_menu_bar, for a window that is no
       popup. */
  void set_system_menu_bar(
      std::vector<extension::SystemMenuItem> menus) override;
  /*!< Keeps \a menus as the last ones and counts them. */
  void set_frame_layout(const extension::WindowFrameLayout& layout) override;
  /*!< Keeps \a layout: send() and the test driver place
       mouse positions by it. */
  void set_materials(
      const std::vector<extension::MaterialArea>& areas) override;
  /*!< Keeps \a areas (materials()). */

  std::string title() const;
  /*!< The title. */
  bool is_shown() const;
  /*!< Whether show() was called last. */
  bool is_minimized() const;
  /*!< Whether minimize() was called last with true. */
  bool is_always_on_top() const;
  /*!< As set_always_on_top() set it last; false as made. */
  bool is_decorated() const;
  /*!< With the window system's frame: as made
       (WindowSpec::decorated) or as set_decorated() set it
       last. */
  bool is_popup() const;
  /*!< A popup (a menu or tooltip) of parent(). */
  bool is_transparent() const;
  /*!< Made transparent where it draws nothing
       (WindowSpec::transparent). */
  extension::PlatformWindow* parent() const;
  /*!< The window of a popup, nullptr otherwise. */
  std::pair<gfx::Size, gfx::Size> size_limits() const;
  /*!< The limits set last. */
  Messenger target() const;
  /*!< Where its events go. */
  std::shared_ptr<const PresentedFrame> last_frame() const;
  /*!< The last frame shown, nullptr before the first. */
  std::size_t count_frames() const;
  /*!< How many frames were shown. */

  std::expected<void, Error> send(const Message& message) const;
  /*!< Sends \a message to its Window as an event of the
       window system: input, msg_window_resized ... */
  std::expected<void, Error> request_close() const;
  /*!< Asks it to close, as its close button does
       (msg_quit_requested). */
  void set_accessibility_active(bool active);
  /*!< Acts as assistive technology that begins to
       listen (accessibility_requested to its Window)
       or stops, for tests. */
  std::optional<accessibility::AccessibleTree> last_accessible_tree() const;
  /*!< The tree its Window passed on last, nullopt
       before the first. */
  std::size_t count_accessible_updates() const;
  /*!< How many trees its Window passed on. */
  std::vector<std::vector<extension::DragItem>> system_drags() const;
  /*!< The drags handed to the system, oldest first. */
  std::vector<extension::SystemMenuItem> system_menu_bar() const;
  /*!< The menus its Window passed on last for the
       system's menu bar. */
  std::size_t count_system_menu_bar_updates() const;
  /*!< How many times it passed them on. */
  extension::WindowFrameLayout frame_layout() const;
  /*!< The frame its Window draws, as it passed it on
       last; none (offset 0) for the window system's. */
  std::vector<extension::MaterialArea> materials() const;
  /*!< The materials its Window asked for last, none at
       first. */
  std::expected<void, Error> choose_system_menu_item(std::uint64_t id) const;
  /*!< Acts as a user choosing the entry \a id in the
       system's menu bar: the menus open
       (system_menus_beginning), the entry is chosen
       (system_menu_invoked), the menus close
       (system_menus_ended). */

 private:
  friend class HeadlessPlatform;
  struct Shared;

  void to_front();

  HeadlessWindow(std::shared_ptr<Shared> shared,
                 const extension::WindowSpec& spec, float scale);

  std::shared_ptr<Shared> shared_;
  mutable std::mutex lock_;
  std::string title_;
  gfx::Rect frame_;
  float scale_;
  gfx::Size min_size_ = {0, 0};
  gfx::Size max_size_ = {0, 0};
  Messenger target_;
  extension::PlatformWindow* parent_;
  bool popup_;
  bool shown_ = false;
  bool minimized_ = false;
  bool decorated_ = true;
  bool transparent_ = false;
  bool on_top_ = false;
  std::shared_ptr<const PresentedFrame> last_frame_;
  std::size_t frames_ = 0;
  bool accessibility_active_ = false;
  std::optional<accessibility::AccessibleTree> accessible_tree_;
  std::size_t accessible_updates_ = 0;
  std::vector<std::vector<extension::DragItem>> system_drags_;
  std::vector<extension::SystemMenuItem> system_menus_;
  std::vector<extension::MaterialArea> materials_;
  std::size_t system_menu_updates_ = 0;
  extension::WindowFrameLayout frame_layout_;
};

/*! A platform without a window system (specification 20.2), for tests and
    tools: windows render into CPU surfaces on a virtual screen of a given
    size and scale; a virtual clipboard; the system's file dialogs replaced
    by a placeholder that answers as the program says (by default as if
    canceled). Application::use_platform("headless") or the environment
    variable NGUI_PLATFORM=headless choose it.

    post() runs work on the main thread, as the events of a window system
    come there; HeadlessWindow::send() delivers events to a window.
    Thread-safe.
*/
class LIBNGUI_EXPORT HeadlessPlatform final : public extension::Platform {
 public:
  /*! The virtual screen. */
  struct LIBNGUI_EXPORT Options {
    gfx::Size screen = {1920, 1080};
    /*!< Its size in logical pixels. */
    float scale = 1;
    /*!< Device pixels per logical pixel. */
    gfx::Rect usable = {0, 0, 0, 0};
    /*!< The part of the screen free of panels
         (DisplayInfo::usable); empty for all of it. */
    extension::SystemColorScheme color_scheme =
        extension::SystemColorScheme::light;
    /*!< The colors the user chose for the virtual
         system (color_scheme()). */
    std::optional<gfx::Color> accent_color = std::nullopt;
    /*!< Its accent color (accent_color()), none by
         default. */
    bool system_drag = false;
    /*!< Acts as a platform whose drags go on to other
         applications (PlatformWindow::can_drag_to_system()). */
    bool system_menu_bar = false;
    /*!< Acts as a platform with a menu bar of the
         system (macOS): windows take their menus there
         (PlatformWindow::has_system_menu_bar()). */
    bool materials = false;
    /*!< Acts as a platform that draws materials behind
         transparent windows (has_materials()). */
  };

  /*! How the placeholder answers a file dialog. */
  using FileDialogAnswer = std::function<extension::FileDialogResult(
      const extension::FileDialogSpec&)>;

  HeadlessPlatform();
  /*!< A screen of 1920 × 1080 at scale 1. */
  explicit HeadlessPlatform(const Options& options);
  /*!< The screen of \a options. */
  ~HeadlessPlatform() override;
  /*!< Its windows must be gone. */

  std::string_view name() const override;
  /*!< "headless". */
  std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
  create_platform_window(const extension::WindowSpec& spec) override;
  /*!< A HeadlessWindow. */
  std::vector<extension::DisplayInfo> displays() const override;
  /*!< The virtual screen. */
  void process_events() override;
  /*!< Runs the work posted so far. */
  void wait_for_events() override;
  /*!< Waits for work or wake(). */
  void wake() override;
  /*!< Ends a wait_for_events(). */
  std::expected<void, Error> set_clipboard(
      const extension::ClipboardData& data) override;
  /*!< Fills the virtual clipboard. */
  std::expected<extension::ClipboardData, Error> clipboard() const override;
  /*!< The virtual clipboard. */
  void set_cursor(const extension::CursorSpec& cursor) override;
  /*!< Keeps the cursor. */
  void set_cursor_visible(bool visible) override;
  /*!< Keeps whether it shows. */
  std::expected<void, Error> show_file_dialog(
      const extension::FileDialogSpec& spec,
      std::function<void(extension::FileDialogResult)> done) override;
  /*!< The placeholder: \a done gets the answer of
       set_file_dialog_answer() (by default none, as
       canceled) on the main thread, later. */
  std::expected<void, Error> show_notification(
      const extension::NotificationSpec& spec) override;
  /*!< Keeps \a spec as shown; one with the id of an
       earlier one takes its place. */
  bool has_transparent_windows() const override;
  /*!< True: its windows show whatever they draw. */
  bool has_materials() const override;
  /*!< Options::materials. */
  void set_app_metadata(const extension::AppMetadata& metadata) override;
  /*!< Keeps \a metadata (app_metadata()). */
  extension::SystemColorScheme color_scheme() const override;
  /*!< Options::color_scheme, or as set_color_scheme() set
       it. */
  std::optional<gfx::Color> accent_color() const override;
  /*!< Options::accent_color, or as set_accent_color() set
       it. */

  void post(std::function<void()> work);
  /*!< Runs \a work on the main thread in the next
       process_events(). */
  std::vector<HeadlessWindow*> windows() const;
  /*!< Its windows, popups too, oldest first. The
       pointers are valid while the windows live. */
  HeadlessWindow* active_window() const;
  /*!< The window activated last, nullptr if none. */
  std::vector<HeadlessWindow*> stacking_order() const;
  /*!< Its windows from front to back, as show(),
       activate() and send_behind() put them; valid while
       the windows live. */
  void deactivate_all();
  /*!< Acts as a user switching to another application:
       msg_window_activated with "active" false to the active
       window, and msg_app_activated with "active" false to the
       application. Nothing if no window is active; so it
       is when the active window goes away. */
  extension::CursorSpec cursor() const;
  /*!< The cursor set last. */
  bool cursor_visible() const;
  /*!< Whether the cursor shows. */
  void set_color_scheme(extension::SystemColorScheme scheme);
  /*!< Acts as a user switching the system to light or
       dark: system_colors_changed to the application. */
  void set_accent_color(std::optional<gfx::Color> accent);
  /*!< Acts as a user choosing another accent color:
       system_colors_changed to the application. */
  void set_screen(gfx::Size size, float scale);
  /*!< Acts as a user changing the screen's resolution
       or scale: displays() tells the new one, and every
       window that is no popup gets msg_screen_changed. */
  void set_file_dialog_answer(FileDialogAnswer answer);
  /*!< How file dialogs are answered from now on;
       nullptr: as canceled. */
  std::vector<extension::FileDialogSpec> file_dialogs() const;
  /*!< The file dialogs asked for so far. */
  std::vector<extension::NotificationSpec> notifications() const;
  /*!< The notifications shown, oldest first (one that
       replaced another in its place). */
  extension::AppMetadata app_metadata() const;
  /*!< What the application set last
       (Application::set_app_metadata()); empty values
       before. */
  std::expected<void, Error> click_notification(std::size_t index) const;
  /*!< Acts as a user clicking the notification \a index
       of notifications(): its on_click goes to its target.
       invalid_argument for none or one without a click. */
  bool is_idle() const;
  /*!< No posted work waits or runs (for the test
       driver's wait_for_idle()). */
  std::uint64_t activity() const;
  /*!< Grows with every work posted and run: unchanged
       over a look, nothing happened. */

 private:
  friend class HeadlessWindow;

  Options options_;
  std::shared_ptr<HeadlessWindow::Shared> shared_;
};

}  // namespace ngui::platform
