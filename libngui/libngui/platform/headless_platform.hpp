/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief HeadlessPlatform: windows without a window system, for tests.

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

/// A window of the HeadlessPlatform: no window system behind it. It keeps what
/// is done to it and the last frame shown, and sends events to its Window the
/// way a window system does (send()). Thread-safe.
class LIBNGUI_EXPORT HeadlessWindow final : public extension::PlatformWindow {
 public:
  /// The last frame shown, as the window's CPU surface had it.
  struct PresentedFrame {
    std::int32_t width = 0;   ///< Device pixels.
    std::int32_t height = 0;  ///< Device pixels.
    std::size_t stride = 0;   ///< Bytes per row.
    /// Byte order and alpha.
    gfx::extension::PixelFormat format =
        gfx::extension::PixelFormat::rgba8_premul;
    std::vector<std::byte> bytes;  ///< The pixels.
  };

  /// Leaves its platform's list.
  ~HeadlessWindow() override;
  HeadlessWindow(const HeadlessWindow&) = delete;
  HeadlessWindow& operator=(const HeadlessWindow&) = delete;
  HeadlessWindow(HeadlessWindow&&) = delete;
  HeadlessWindow& operator=(HeadlessWindow&&) = delete;

  /// Keeps the title.
  void set_title(std::string_view title) override;
  /// Marks it shown and puts it in front (HeadlessPlatform::stacking_order()).
  void show() override;
  /// Marks it hidden.
  void hide() override;
  /// Moves its frame.
  void move_to(gfx::Point where) override;
  /// Resizes its frame.
  void resize_to(gfx::Size size) override;
  /// Keeps the limits.
  void set_size_limits(gfx::Size min, gfx::Size max) override;
  /// Its content area on the virtual screen.
  gfx::Rect frame() const override;
  /// The virtual screen's scale.
  float scale() const override;
  /// Its size and scale, no handle: windows render into CPU surfaces.
  gfx::extension::NativeWindow native() const override;
  /// Where send() sends.
  void set_target(Messenger target) override;
  /// Puts it right behind \a other (a window of this platform), or with nullptr
  /// behind all, in HeadlessPlatform::stacking_order().
  std::expected<void, Error> send_behind(
      extension::PlatformWindow* other) override;
  /// Records it (is_always_on_top()).
  void set_always_on_top(bool on_top) override;
  /// Records it (is_decorated()).
  void set_decorated(bool decorated) override;
  /// Records it and answers, as a window system, with msg_minimize to the
  /// target.
  void minimize(bool minimize) override;
  /// Puts it in front and makes it the active window: msg_window_activated to
  /// it, and with "active" false to the one before; if no window was active,
  /// msg_app_activated to the application.
  void activate() override;
  /// Keeps a copy of \a pixels as the last frame.
  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override;
  /// As set_accessibility_active() set it; false at first.
  bool is_accessibility_active() const override;
  /// Keeps \a tree as the last one and counts it.
  void update_accessibility(const accessibility::AccessibleTree& tree) override;
  /// Options::system_drag, for a window that is no popup.
  bool can_drag_to_system() const override;
  /// Keeps \a items as a drag to the system.
  std::expected<void, Error> start_system_drag(
      std::vector<extension::DragItem> items) override;
  /// Options::system_menu_bar, for a window that is no popup.
  bool has_system_menu_bar() const override;
  /// Keeps \a menus as the last ones and counts them.
  void set_system_menu_bar(
      std::vector<extension::SystemMenuItem> menus) override;
  /// Keeps \a layout: send() and the test driver place mouse positions by it.
  void set_frame_layout(const extension::WindowFrameLayout& layout) override;
  /// Keeps \a areas (materials()).
  void set_materials(
      const std::vector<extension::MaterialArea>& areas) override;

  /// The title.
  std::string title() const;
  /// Whether show() was called last.
  bool is_shown() const;
  /// Whether minimize() was called last with true.
  bool is_minimized() const;
  /// As set_always_on_top() set it last; false as made.
  bool is_always_on_top() const;
  /// With the window system's frame: as made (WindowSpec::decorated) or as
  /// set_decorated() set it last.
  bool is_decorated() const;
  /// A popup (a menu or tooltip) of parent().
  bool is_popup() const;
  /// Made transparent where it draws nothing (WindowSpec::transparent).
  bool is_transparent() const;
  /// The window of a popup, nullptr otherwise.
  extension::PlatformWindow* parent() const;
  /// The limits set last.
  std::pair<gfx::Size, gfx::Size> size_limits() const;
  /// Where its events go.
  Messenger target() const;
  /// The last frame shown, nullptr before the first.
  std::shared_ptr<const PresentedFrame> last_frame() const;
  /// How many frames were shown.
  std::size_t count_frames() const;

  /// Sends \a message to its Window as an event of the window system: input,
  /// msg_window_resized ...
  std::expected<void, Error> send(const Message& message) const;
  /// Asks it to close, as its close button does (msg_quit_requested).
  std::expected<void, Error> request_close() const;
  /// Acts as assistive technology that begins to listen
  /// (accessibility_requested to its Window) or stops, for tests.
  void set_accessibility_active(bool active);
  /// The tree its Window passed on last, nullopt before the first.
  std::optional<accessibility::AccessibleTree> last_accessible_tree() const;
  /// How many trees its Window passed on.
  std::size_t count_accessible_updates() const;
  /// The drags handed to the system, oldest first.
  std::vector<std::vector<extension::DragItem>> system_drags() const;
  /// The menus its Window passed on last for the system's menu bar.
  std::vector<extension::SystemMenuItem> system_menu_bar() const;
  /// How many times it passed them on.
  std::size_t count_system_menu_bar_updates() const;
  /// The frame its Window draws, as it passed it on last; none (offset 0) for
  /// the window system's.
  extension::WindowFrameLayout frame_layout() const;
  /// The materials its Window asked for last, none at first.
  std::vector<extension::MaterialArea> materials() const;
  /// Acts as a user choosing the entry \a id in the system's menu bar: the
  /// menus open (system_menus_beginning), the entry is chosen
  /// (system_menu_invoked), the menus close (system_menus_ended).
  std::expected<void, Error> choose_system_menu_item(std::uint64_t id) const;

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

/// A platform without a window system (specification 20.2), for tests and
/// tools: windows render into CPU surfaces on a virtual screen of a given size
/// and scale; a virtual clipboard; the system's file dialogs replaced by a
/// placeholder that answers as the program says (by default as if canceled).
/// Application::use_platform("headless") or the environment variable
/// NGUI_PLATFORM=headless choose it.
///
/// post() runs work on the main thread, as the events of a window system come
/// there; HeadlessWindow::send() delivers events to a window. Thread-safe.
class LIBNGUI_EXPORT HeadlessPlatform final : public extension::Platform {
 public:
  /// The virtual screen.
  struct LIBNGUI_EXPORT Options {
    /// Its size in logical pixels.
    gfx::Size screen = {1920, 1080};
    /// Device pixels per logical pixel.
    float scale = 1;
    /// The part of the screen free of panels (DisplayInfo::usable); empty for
    /// all of it.
    gfx::Rect usable = {0, 0, 0, 0};
    /// The colors the user chose for the virtual system (color_scheme()).
    extension::SystemColorScheme color_scheme =
        extension::SystemColorScheme::light;
    /// Its accent color (accent_color()), none by default.
    std::optional<gfx::Color> accent_color = std::nullopt;
    /// Acts as a platform whose drags go on to other applications
    /// (PlatformWindow::can_drag_to_system()).
    bool system_drag = false;
    /// Acts as a platform with a menu bar of the system (macOS): windows take
    /// their menus there (PlatformWindow::has_system_menu_bar()).
    bool system_menu_bar = false;
    /// Acts as a platform that draws materials behind transparent windows
    /// (has_materials()).
    bool materials = false;
  };

  /// How the placeholder answers a file dialog.
  using FileDialogAnswer = std::function<extension::FileDialogResult(
      const extension::FileDialogSpec&)>;

  /// A screen of 1920 × 1080 at scale 1.
  HeadlessPlatform();
  /// The screen of \a options.
  explicit HeadlessPlatform(const Options& options);

  /// "headless".
  [[nodiscard]] std::string_view name() const override;
  /// A HeadlessWindow.
  std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
  create_platform_window(const extension::WindowSpec& spec) override;
  /// The virtual screen.
  [[nodiscard]] std::vector<extension::DisplayInfo> displays() const override;
  /// Runs the work posted so far.
  void process_events() override;
  /// Waits for work or wake().
  void wait_for_events() override;
  /// Ends a wait_for_events().
  void wake() override;
  /// Fills the virtual clipboard.
  std::expected<void, Error> set_clipboard(
      const extension::ClipboardData& data) override;
  /// The virtual clipboard.
  [[nodiscard]] std::expected<extension::ClipboardData, Error> clipboard()
      const override;
  /// Keeps the cursor.
  void set_cursor(const extension::CursorSpec& cursor) override;
  /// Keeps whether it shows.
  void set_cursor_visible(bool visible) override;
  /// The placeholder: \a done gets the answer of set_file_dialog_answer() (by
  /// default none, as canceled) on the main thread, later.
  std::expected<void, Error> show_file_dialog(
      const extension::FileDialogSpec& spec,
      std::function<void(extension::FileDialogResult)> done) override;
  /// Keeps \a spec as shown; one with the id of an earlier one takes its place.
  std::expected<void, Error> show_notification(
      const extension::NotificationSpec& spec) override;
  /// True: its windows show whatever they draw.
  [[nodiscard]] bool has_transparent_windows() const override;
  /// Options::materials.
  [[nodiscard]] bool has_materials() const override;
  /// Keeps \a metadata (app_metadata()).
  void set_app_metadata(const extension::AppMetadata& metadata) override;
  /// Options::color_scheme, or as set_color_scheme() set it.
  [[nodiscard]] extension::SystemColorScheme color_scheme() const override;
  /// Options::accent_color, or as set_accent_color() set it.
  [[nodiscard]] std::optional<gfx::Color> accent_color() const override;

  /// Runs \a work on the main thread in the next process_events().
  void post(std::function<void()> work);
  /// Its windows, popups too, oldest first. The pointers are valid while the
  /// windows live.
  [[nodiscard]] std::vector<HeadlessWindow*> windows() const;
  /// The window activated last, nullptr if none.
  [[nodiscard]] HeadlessWindow* active_window() const;
  /// Its windows from front to back, as show(), activate() and send_behind()
  /// put them; valid while the windows live.
  [[nodiscard]] std::vector<HeadlessWindow*> stacking_order() const;
  /// Acts as a user switching to another application: msg_window_activated with
  /// "active" false to the active window, and msg_app_activated with "active"
  /// false to the application. Nothing if no window is active; so it is when
  /// the active window goes away.
  void deactivate_all();
  /// The cursor set last.
  [[nodiscard]] extension::CursorSpec cursor() const;
  /// Whether the cursor shows.
  [[nodiscard]] bool cursor_visible() const;
  /// Acts as a user switching the system to light or dark:
  /// system_colors_changed to the application.
  void set_color_scheme(extension::SystemColorScheme scheme);
  /// Acts as a user choosing another accent color: system_colors_changed to the
  /// application.
  void set_accent_color(std::optional<gfx::Color> accent);
  /// Acts as a user changing the screen's resolution or scale: displays() tells
  /// the new one, and every window that is no popup gets msg_screen_changed.
  void set_screen(gfx::Size size, float scale);
  /// How file dialogs are answered from now on; nullptr: as canceled.
  void set_file_dialog_answer(FileDialogAnswer answer);
  /// The file dialogs asked for so far.
  [[nodiscard]] std::vector<extension::FileDialogSpec> file_dialogs() const;
  /// The notifications shown, oldest first (one that replaced another in its
  /// place).
  [[nodiscard]] std::vector<extension::NotificationSpec> notifications() const;
  /// What the application set last (Application::set_app_metadata()); empty
  /// values before.
  [[nodiscard]] extension::AppMetadata app_metadata() const;
  /// Acts as a user clicking the notification \a index of notifications(): its
  /// on_click goes to its target. invalid_argument for none or one without a
  /// click.
  [[nodiscard]] std::expected<void, Error> click_notification(
      std::size_t index) const;
  /// No posted work waits or runs (for the test driver's wait_for_idle()).
  [[nodiscard]] bool is_idle() const;
  /// Grows with every work posted and run: unchanged over a look, nothing
  /// happened.
  [[nodiscard]] std::uint64_t activity() const;

 private:
  friend class HeadlessWindow;

  Options options_;
  std::shared_ptr<HeadlessWindow::Shared> shared_;
};

}  // namespace ngui::platform
