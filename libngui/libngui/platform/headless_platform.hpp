// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief HeadlessPlatform: windows without a window system, for tests.

#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform {

class HeadlessPlatform;

/// A window of the HeadlessPlatform: no window system behind it. It keeps what
/// is done to it and the last frame shown, and sends events to its Window the
/// way a window system does (send()). Thread-safe.
///
/// What overrides nothing of extension::PlatformWindow inspects or simulates
/// for the test kit of the same version and may change with any minor version
/// (ADR-087); an application tests through ngui::test.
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

  /// Leaves its platform's list (HeadlessPlatform::windows()) and its
  /// stacking order. If it was the active window, no window is active
  /// afterwards and the application gets msg_app_activated with "active"
  /// false, as from HeadlessPlatform::deactivate_all(); the window itself
  /// gets no msg_window_activated any more.
  ~HeadlessWindow() override;
  HeadlessWindow(const HeadlessWindow&) = delete;
  HeadlessWindow& operator=(const HeadlessWindow&) = delete;
  HeadlessWindow(HeadlessWindow&&) = delete;
  HeadlessWindow& operator=(HeadlessWindow&&) = delete;

  /// Keeps the title.
  /// \param title The new title, UTF-8.
  void set_title(std::string_view title) override;
  /// Marks it shown and puts it in front (HeadlessPlatform::stacking_order()).
  void show() override;
  /// Marks it hidden.
  void hide() override;
  /// Moves its frame.
  /// \param where The new left top corner of the content area, in logical
  /// pixels on the virtual screen.
  void move_to(gfx::Point where) override;
  /// Resizes its frame.
  /// \param size The new size of the content area, in logical pixels.
  void resize_to(gfx::Size size) override;
  /// Keeps the limits.
  /// \param min The smallest size, in logical pixels.
  /// \param max The largest size, in logical pixels.
  void set_size_limits(gfx::Size min, gfx::Size max) override;
  /// Its content area on the virtual screen.
  /// \return The content area, in logical pixels on the virtual screen.
  [[nodiscard]] gfx::Rect frame() const override;
  /// The scale the virtual screen had when the window was made, times the
  /// user's scale (HeadlessPlatform::set_ui_scale()). A later
  /// HeadlessPlatform::set_screen() does not change it (nor native()): it
  /// sends no msg_window_resized with another scale, so the
  /// Window goes on drawing at this one.
  /// \return The scale, device pixels per logical pixel.
  [[nodiscard]] float scale() const override;
  /// Its size and scale, no handle: windows render into CPU surfaces.
  /// \return The size of the content area and the scale; no native handle.
  [[nodiscard]] gfx::extension::NativeWindow native() const override;
  /// Puts it right behind \a other (a window of this platform), or with nullptr
  /// behind all, in HeadlessPlatform::stacking_order(). A HeadlessWindow that
  /// is not in that order (one never shown, activated or sent behind, or one
  /// of another HeadlessPlatform) is taken as nullptr: the window goes behind
  /// all, and the call succeeds.
  /// \param other The window to go behind, not owned; nullptr for behind all.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a other is
  /// this window or no HeadlessWindow.
  [[nodiscard]] std::expected<void, Error> send_behind(
      extension::PlatformWindow* other) override;
  /// Records it (is_always_on_top()).
  /// \param on_top true to keep it above all other windows, false for a normal
  /// window.
  void set_always_on_top(bool on_top) override;
  /// Records it (is_decorated()).
  /// \param decorated true for the window system's frame, false for none.
  void set_decorated(bool decorated) override;
  /// Records it and answers, as a window system, with msg_minimize to the
  /// target.
  /// \param minimize true to minimize it, false to bring it back.
  void minimize(bool minimize) override;
  /// Puts it in front and makes it the active window: msg_window_activated to
  /// it, and with "active" false to the one before; if no window was active,
  /// msg_app_activated to the application.
  void activate() override;
  /// Keeps a copy of \a pixels as the last frame.
  /// \param pixels The CPU surface to show, which has to live only during the
  /// call; its pixels are copied.
  /// \param dirty The areas to show anew, in device pixels; ignored, the whole
  /// frame is kept.
  /// \return Always nothing: the headless window cannot fail.
  [[nodiscard]] std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override;
  /// As set_accessibility_active() set it; false at first.
  /// \return true while assistive technology listens
  /// (set_accessibility_active()), false otherwise.
  [[nodiscard]] bool is_accessibility_active() const override;
  /// Keeps \a tree as the last one and counts it.
  /// \param tree The whole accessibility tree of the window.
  void update_accessibility(const accessibility::AccessibleTree& tree) override;
  /// Options::system_drag, for a window that is no popup.
  /// \return true if Options::system_drag is set and the window is no popup,
  /// false otherwise.
  [[nodiscard]] bool can_drag_to_system() const override;
  /// Keeps \a items as a drag to the system.
  /// \param items The data to drag, one item per MIME type.
  /// \return Nothing if the drag was kept; ErrorCode::not_supported if
  /// can_drag_to_system() is false.
  [[nodiscard]] std::expected<void, Error> start_system_drag(
      std::vector<extension::DragItem> items) override;
  /// Options::system_menu_bar, for a window that is no popup.
  /// \return true if Options::system_menu_bar is set and the window is no
  /// popup, false otherwise.
  [[nodiscard]] bool has_system_menu_bar() const override;
  /// Keeps \a menus as the last ones and counts them.
  /// \param menus The menus of the bar, each with its items; empty for none.
  void set_system_menu_bar(
      std::vector<extension::SystemMenuItem> menus) override;
  /// Keeps \a layout for frame_layout(). send() does not shift positions by
  /// it: whoever sends a mouse event gives its position in window coordinates
  /// (PlatformWindow::set_frame_layout()), as the test driver does, which
  /// adds the content's offset from frame_layout().
  /// \param layout Where the content lies and which areas the frame covers.
  void set_frame_layout(const extension::WindowFrameLayout& layout) override;
  /// Keeps \a areas (materials()).
  /// \param areas The areas and their materials; empty for none.
  void set_materials(
      const std::vector<extension::MaterialArea>& areas) override;

  /// The title.
  /// \return The title, UTF-8; empty if none was set.
  [[nodiscard]] std::string title() const;
  /// Whether show() was called last.
  /// \return true if show() was called after the last hide(), false otherwise.
  [[nodiscard]] bool is_shown() const;
  /// Whether minimize() was called last with true.
  /// \return true if the last minimize() asked to minimize it, false otherwise.
  [[nodiscard]] bool is_minimized() const;
  /// As set_always_on_top() set it last; false as made.
  /// \return true if it stays above all other windows, false otherwise.
  [[nodiscard]] bool is_always_on_top() const;
  /// With the window system's frame: as made (WindowSpec::decorated) or as
  /// set_decorated() set it last.
  /// \return true if it has the window system's frame, false otherwise.
  [[nodiscard]] bool is_decorated() const;
  /// A popup (a menu or tooltip) of parent().
  /// \return true for a popup, false for a window of its own.
  [[nodiscard]] bool is_popup() const;
  /// Made transparent where it draws nothing (WindowSpec::transparent).
  /// \return true if it was made transparent, false otherwise.
  [[nodiscard]] bool is_transparent() const;
  /// WindowSpec::parent as the window was made with: the window of a popup.
  /// \return The window of a popup, not owned; for a window that is no popup
  /// what its spec named, normally nullptr.
  [[nodiscard]] extension::PlatformWindow* parent() const;
  /// The limits set last.
  /// \return The smallest and the largest size, in logical pixels; both (0, 0)
  /// before set_size_limits().
  [[nodiscard]] std::pair<gfx::Size, gfx::Size> size_limits() const;
  /// Where its events go.
  /// \return The messenger its events go to: WindowSpec::target as the window
  /// was made with; an invalid one if
  /// neither named one.
  [[nodiscard]] Messenger target() const;
  /// The last frame shown, nullptr before the first.
  /// \return The last frame shown, shared with the window; nullptr before the
  /// first.
  [[nodiscard]] std::shared_ptr<const PresentedFrame> last_frame() const;
  /// How many frames were shown.
  /// \return The number of present() calls.
  [[nodiscard]] std::size_t count_frames() const;

  /// Sends \a message to its Window as an event of the window system: input,
  /// msg_window_resized ... Mouse positions are in window coordinates
  /// (PlatformWindow::set_frame_layout()); the message goes on unchanged.
  /// \param message The event to send; copied and marked as an event of the
  /// platform.
  /// \return Nothing on success; the error of Messenger::send_message(), such
  /// as one for no target.
  [[nodiscard]] std::expected<void, Error> send(const Message& message) const;
  /// Asks it to close, as its close button does: msg_quit_requested with
  /// user_close_field, which a window with WindowFlag::not_closable ignores.
  /// \return Nothing on success; the error of send().
  [[nodiscard]] std::expected<void, Error> request_close() const;
  /// Acts as assistive technology that begins to listen
  /// (accessibility_requested to its Window) or stops, for tests.
  /// \param active true for assistive technology that begins to listen, false
  /// for one that stops.
  void set_accessibility_active(bool active);
  /// The tree its Window passed on last, nullopt before the first.
  /// \return A copy of the last tree; std::nullopt before the first.
  [[nodiscard]] std::optional<accessibility::AccessibleTree>
  last_accessible_tree() const;
  /// How many trees its Window passed on.
  /// \return The number of update_accessibility() calls.
  [[nodiscard]] std::size_t count_accessible_updates() const;
  /// The drags handed to the system, oldest first.
  /// \return The items of each drag, oldest drag first; empty if there was
  /// none.
  [[nodiscard]] std::vector<std::vector<extension::DragItem>> system_drags()
      const;
  /// The menus its Window passed on last for the system's menu bar.
  /// \return The menus, each with its items; empty before the first or for
  /// none.
  [[nodiscard]] std::vector<extension::SystemMenuItem> system_menu_bar() const;
  /// How many times it passed them on.
  /// \return The number of set_system_menu_bar() calls.
  [[nodiscard]] std::size_t count_system_menu_bar_updates() const;
  /// The frame its Window draws, as it passed it on last; none (offset 0) for
  /// the window system's.
  /// \return The frame layout set last; the default (offset 0) before the
  /// first.
  [[nodiscard]] extension::WindowFrameLayout frame_layout() const;
  /// The materials its Window asked for last, none at first.
  /// \return The areas and their materials; empty at first.
  [[nodiscard]] std::vector<extension::MaterialArea> materials() const;
  /// Acts as a user choosing the entry \a id in the system's menu bar: the
  /// menus open (system_menus_beginning), the entry is chosen
  /// (system_menu_invoked), the menus close (system_menus_ended).
  /// \param id The id of the menu entry, as the SystemMenuItem has it.
  /// \return Nothing on success; the error of the first send() that failed.
  [[nodiscard]] std::expected<void, Error> choose_system_menu_item(
      std::uint64_t id) const;

 private:
  friend class HeadlessPlatform;
  struct Shared;

  void to_front();

  HeadlessWindow(std::shared_ptr<Shared> shared,
                 const extension::WindowSpec& spec, float screen_scale,
                 float ui_scale);

  // What the windows share with their platform (HeadlessWindow::Shared).
  // Invariant: its lock is taken before lock_, never while lock_ is held.
  const std::shared_ptr<Shared> shared_;
  // Guards every member below that is not const; the const ones are fixed
  // when the window is made and read without a lock.
  mutable std::mutex lock_;
  std::string title_;
  gfx::Rect frame_;
  // the virtual screen's when it was made, and with the user's scale
  const float screen_scale_;
  float scale_;
  gfx::Size min_size_ = {0, 0};
  gfx::Size max_size_ = {0, 0};
  const Messenger target_;
  extension::PlatformWindow* const parent_;
  const bool popup_;
  bool shown_ = false;
  bool minimized_ = false;
  bool decorated_ = true;
  const bool transparent_ = false;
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
///
/// What overrides nothing of extension::Platform inspects or simulates for the
/// test kit of the same version and may change with any minor version
/// (ADR-087).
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
    /// The fonts of its interface (system_fonts()), none by default.
    extension::SystemFontNames system_fonts = {};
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
  /// \param options The virtual screen and what the platform acts as.
  explicit HeadlessPlatform(const Options& options);

  /// "headless".
  /// \return "headless"; lives as long as the program.
  [[nodiscard]] std::string_view name() const override;
  /// A HeadlessWindow.
  /// \param spec What the window looks like and where its events go.
  /// \return The HeadlessWindow, owned by the caller;
  /// ErrorCode::invalid_argument for a popup without a parent.
  [[nodiscard]] std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
  create_platform_window(const extension::WindowSpec& spec) override;
  /// The virtual screen.
  /// \return The one virtual screen, as Options or set_screen() describe it.
  [[nodiscard]] std::vector<extension::DisplayInfo> displays() const override;
  /// Runs the work posted so far.
  void process_events() override;
  /// Waits for work or wake().
  void wait_for_events() override;
  /// Ends a wait_for_events().
  void wake() override;
  /// Fills the virtual clipboard.
  /// \param data The data, one entry per MIME type.
  /// \return Always nothing: the virtual clipboard cannot fail.
  [[nodiscard]] std::expected<void, Error> set_clipboard(
      const extension::ClipboardData& data) override;
  /// The virtual clipboard.
  /// \return A copy of the data on the virtual clipboard; empty at first.
  [[nodiscard]] std::expected<extension::ClipboardData, Error> clipboard()
      const override;
  /// Keeps the cursor.
  /// \param cursor The system cursor or image to show.
  void set_cursor(const extension::CursorSpec& cursor) override;
  /// Keeps whether it shows.
  /// \param visible true to show the cursor, false to hide it.
  void set_cursor_visible(bool visible) override;
  /// The placeholder: \a done gets the answer of set_file_dialog_answer() (by
  /// default none, as canceled) on the main thread, later.
  /// \param spec What the dialog asks for; kept for file_dialogs().
  /// \param done Called once with the answer, on the main thread in a later
  /// process_events().
  /// \return Nothing if the dialog was recorded; ErrorCode::invalid_argument if
  /// \a done is empty.
  [[nodiscard]] std::expected<void, Error> show_file_dialog(
      const extension::FileDialogSpec& spec,
      std::function<void(extension::FileDialogResult)> done) override;
  /// Keeps \a spec as shown; one with the id of an earlier one takes its place.
  /// \param spec The notification; kept for notifications().
  /// \return Always nothing: the headless platform takes every notification.
  [[nodiscard]] std::expected<void, Error> show_notification(
      const extension::NotificationSpec& spec) override;
  /// True: its windows show whatever they draw.
  /// \return Always true.
  [[nodiscard]] bool has_transparent_windows() const override;
  /// Options::materials.
  /// \return The value of Options::materials.
  [[nodiscard]] bool has_materials() const override;
  /// Keeps \a metadata (app_metadata()).
  /// \param metadata The application's name, version and ID.
  void set_app_metadata(const extension::AppMetadata& metadata) override;
  /// Options::color_scheme, or as set_color_scheme() set it.
  /// \return The scheme of the virtual system.
  [[nodiscard]] extension::SystemColorScheme color_scheme() const override;
  /// Options::accent_color, or as set_accent_color() set it.
  /// \return The accent color; std::nullopt for none.
  [[nodiscard]] std::optional<gfx::Color> accent_color() const override;
  /// Options::system_fonts.
  /// \return The names of the virtual system's fonts; empty for none.
  [[nodiscard]] extension::SystemFontNames system_fonts() const override;

  /// Runs \a work on the main thread in the next process_events().
  /// \param work The function to run; called once, on the main thread.
  void post(std::function<void()> work);
  /// Its windows, popups too, oldest first. The pointers are valid while the
  /// windows live.
  /// \return The windows, not owned; empty if there is none.
  [[nodiscard]] std::vector<HeadlessWindow*> windows() const;
  /// The window activated last, nullptr if none.
  /// \return The active window, not owned; nullptr if none is active.
  [[nodiscard]] HeadlessWindow* active_window() const;
  /// Its windows from front to back, as show(), activate() and send_behind()
  /// put them; valid while the windows live. A window enters the order with
  /// the first of these calls: one only made is in windows() and not here.
  /// \return The windows, not owned, front first; empty if there is none.
  [[nodiscard]] std::vector<HeadlessWindow*> stacking_order() const;
  /// Acts as a user switching to another application: msg_window_activated with
  /// "active" false to the active window, and msg_app_activated with "active"
  /// false to the application. Nothing if no window is active; so it is when
  /// the active window goes away.
  void deactivate_all();
  /// The cursor set last.
  /// \return A copy of the cursor set last; the default before the first.
  [[nodiscard]] extension::CursorSpec cursor() const;
  /// Whether the cursor shows.
  /// \return true if the cursor shows, false if set_cursor_visible() hid it.
  [[nodiscard]] bool cursor_visible() const;
  /// The virtual screen's size in logical pixels is divided by \a scale, its
  /// scale multiplied; every window keeps its logical frame and gets
  /// msg_window_resized with the new "be:scale", one that is no popup
  /// msg_screen_changed too.
  /// \param scale The user's scale, greater than 0.
  void set_ui_scale(float scale) override;
  /// Acts as a user switching the system to light or dark:
  /// system_colors_changed to the application.
  /// \param scheme The new scheme of the virtual system.
  void set_color_scheme(extension::SystemColorScheme scheme);
  /// Acts as a user choosing another accent color: system_colors_changed to the
  /// application.
  /// \param accent The new accent color; std::nullopt for none.
  void set_accent_color(std::optional<gfx::Color> accent);
  /// Acts as a user changing the screen's resolution or scale: displays() tells
  /// the new one, and every window that is no popup gets msg_screen_changed.
  /// The windows that exist keep the scale they were made with
  /// (HeadlessWindow::scale()); windows made afterwards get the new one.
  /// \param size The screen's new size, in logical pixels at a user's scale
  /// of 1 (set_ui_scale()).
  /// \param scale The new scale, device pixels per logical pixel at a user's
  /// scale of 1.
  void set_screen(gfx::Size size, float scale);
  /// How file dialogs are answered from now on; nullptr: as canceled.
  /// \param answer Called with each dialog's spec on the main thread, returns
  /// the answer; nullptr answers as canceled.
  void set_file_dialog_answer(FileDialogAnswer answer);
  /// The file dialogs asked for so far.
  /// \return Copies of the dialogs' specs, oldest first; empty if there was
  /// none.
  [[nodiscard]] std::vector<extension::FileDialogSpec> file_dialogs() const;
  /// The notifications shown, oldest first (one that replaced another in its
  /// place).
  /// \return Copies of the notifications, oldest first; empty if there was
  /// none.
  [[nodiscard]] std::vector<extension::NotificationSpec> notifications() const;
  /// What the application set last (Application::set_app_metadata()); empty
  /// values before.
  /// \return A copy of the metadata.
  [[nodiscard]] extension::AppMetadata app_metadata() const;
  /// Acts as a user clicking the notification \a index of notifications(): its
  /// on_click goes to its target. invalid_argument for none or one without a
  /// click.
  /// \param index The notification's index in notifications(), from 0.
  /// \return Nothing on success; ErrorCode::invalid_argument for an index out
  /// of range or a notification without on_click, or the error of
  /// Messenger::send_message().
  [[nodiscard]] std::expected<void, Error> click_notification(
      std::size_t index) const;
  /// No posted work waits or runs (for the test driver's wait_for_idle()).
  /// \return true if no posted work waits or runs, false otherwise.
  [[nodiscard]] bool is_idle() const;
  /// Grows with every work posted and run: unchanged over a look, nothing
  /// happened.
  /// \return The counter; it only grows.
  [[nodiscard]] std::uint64_t activity() const;

 private:
  friend class HeadlessWindow;

  // As the constructor got them. What changes later (the screen, the color
  // scheme, the accent color) lives in shared_, under its lock; from here
  // only what nothing changes is read, without a lock.
  const Options options_;
  // What the platform shares with its windows, which may outlive it.
  const std::shared_ptr<HeadlessWindow::Shared> shared_;
};

}  // namespace ngui::platform
