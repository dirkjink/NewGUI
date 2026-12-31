// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief SdlPlatform: the window system through SDL3.

#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace ngui::platform::details {
class PlatformState;
}  // namespace ngui::platform::details

namespace ngui::platform {

/// The platform on SDL3, for Linux (X11, Wayland), Windows and macOS;
/// part of the library ngui_sdl3, built with LIBNGUI_WITH_SDL3. This header
/// includes no SDL header.
///
/// Threads (\ref threads): SDL wants its video functions on one thread, the
/// main thread: create(), the destructor and video_driver() must be called
/// there, and so must the application's run(). Every other member, of the
/// platform and of its windows, is thread-safe as Platform asks; what needs
/// SDL is handed to the main thread when called from another thread.
/// create_platform_window(), displays(), color_scheme(), set_clipboard(),
/// clipboard(), under macOS accent_color(), and a window's read_shown_frame()
/// wait for the main thread to run it: the main thread must then be in the
/// application's loop or in one of the waits that serve the queued work (see
/// Platform), or the caller hangs. A call on the main thread runs at once.
///
/// Events become the messages msg_mouse_down, msg_key_down and the others of
/// their kind. "key" is the USB HID usage of
/// the key (the keyboard page, as SDL's scancodes); "bytes" is the text a
/// key types, taken from the text input that follows it.
class SdlPlatform final : public extension::Platform {
 public:
  /// Initializes SDL's video on the calling thread, the main thread;
  /// not_supported if SDL cannot.
  /// \return The platform, owned by the caller; ErrorCode::not_supported with
  /// SDL's message if SDL cannot initialize its video or has no user events
  /// left.
  [[nodiscard]] static std::expected<std::unique_ptr<SdlPlatform>, Error>
  create();
  /// Adds "sdl3" to \a registry (normally PlatformRegistry::get_default()).
  /// \param registry The registry to add the "sdl3" entry to; the entry calls
  /// create() when chosen.
  /// \param priority The entry's priority in \a registry.
  /// \return Nothing if the entry was added; PlatformRegistry::add()'s error
  /// else, ErrorCode::already_exists if \a registry has "sdl3".
  [[nodiscard]] static std::expected<void, Error> add_to_registry(
      PlatformRegistry& registry, int priority = 100);
  /// Shuts SDL down, on the main thread. All its windows must be gone
  /// (Platform::create_platform_window()): one destroyed afterwards would
  /// close its SDL window in an SDL that was shut down, or hand that to a
  /// main thread that no longer takes it.
  ~SdlPlatform() override;
  SdlPlatform(const SdlPlatform&) = delete;
  SdlPlatform& operator=(const SdlPlatform&) = delete;
  SdlPlatform(SdlPlatform&&) = delete;
  SdlPlatform& operator=(SdlPlatform&&) = delete;

  /// "sdl3".
  /// \return Always "sdl3".
  [[nodiscard]] std::string_view name() const override;
  /// SDL's video driver: "x11", "wayland", "windows", "offscreen" ... Asks
  /// SDL, which allows that question on the main thread only; the platform
  /// itself asks once, in create(), and answers has_transparent_windows() and
  /// has_materials() from any thread with the name it got then.
  /// \return The name of the current driver; empty if SDL's video is not
  /// initialized.
  [[nodiscard]] static std::string_view video_driver();
  /// See Platform.
  /// \param spec What the window looks like and where it goes; a popup needs an
  /// SdlPlatform window as its parent.
  /// \return The new, hidden window, owned by the caller;
  /// ErrorCode::invalid_argument for a popup without an SDL parent window or
  /// with a closed one, ErrorCode::not_supported with SDL's message if SDL
  /// cannot make the window.
  [[nodiscard]] std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
  create_platform_window(const extension::WindowSpec& spec) override;
  /// See Platform.
  /// \return The screens SDL knows, the primary one first; a screen whose
  /// bounds SDL cannot tell is left out.
  [[nodiscard]] std::vector<extension::DisplayInfo> displays() const override;
  /// See Platform.
  void process_events() override;
  /// See Platform.
  void wait_for_events() override;
  /// See Platform.
  void wake() override;
  /// Runs what other threads handed to the main thread
  /// (create_platform_window(), displays(), the clipboard, the methods of the
  /// windows, run_on_main_thread()); see Platform.
  void run_queued_work() override;
  /// SDL's clipboard: text with SDL_SetClipboardText(), other types with
  /// SDL_SetClipboardData().
  /// \param data The types and their bytes; empty clears the clipboard.
  /// \return Nothing on success; ErrorCode::io_error with SDL's message if SDL
  /// refuses.
  [[nodiscard]] std::expected<void, Error> set_clipboard(
      const extension::ClipboardData& data) override;
  /// SDL's clipboard: "text/plain" from SDL_GetClipboardText(), the other types
  /// as offered.
  /// \return The types with their bytes, "text/plain" first if there is text;
  /// empty if the clipboard is empty.
  [[nodiscard]] std::expected<extension::ClipboardData, Error> clipboard()
      const override;

  /// SDL's system cursor nearest to the StandardCursor, or a color cursor of
  /// the image; the transparent pixel for no_cursor.
  /// \param cursor The system cursor or the image with its hot spot.
  void set_cursor(const extension::CursorSpec& cursor) override;
  /// The user's scale on top of the display's (ADR-165): the windows keep
  /// their logical size, at most the usable area of their screen, and hear the
  /// new scale. Handed to the main thread; the caller does not wait.
  /// \param scale Greater than 0.
  void set_ui_scale(float scale) override;
  /// SDL_ShowCursor() or SDL_HideCursor().
  /// \param visible Whether to show the cursor.
  void set_cursor_visible(bool visible) override;
  /// SDL_ShowFileDialogWithProperties(): the system's dialog (Windows' and
  /// macOS' own; under Linux the xdg-desktop-portal's, without one zenity's).
  /// \param spec The kind of dialog, its filters and its parent window.
  /// \param done Gets the result later, called from any thread; must not be
  /// empty.
  /// \return Nothing once the dialog is requested; ErrorCode::invalid_argument
  /// for an empty \a done.
  [[nodiscard]] std::expected<void, Error> show_file_dialog(
      const extension::FileDialogSpec& spec,
      std::function<void(extension::FileDialogResult)> done) override;
  /// SDL_GetSystemTheme(): under Linux the desktop's portal
  /// (org.freedesktop.appearance color-scheme), under Windows and macOS their
  /// own setting; SDL_EVENT_SYSTEM_THEME_CHANGED becomes system_colors_changed.
  /// \return Light or dark as SDL reports it; unknown if SDL cannot tell.
  [[nodiscard]] extension::SystemColorScheme color_scheme() const override;
  /// Under Linux the desktop's portal (org.freedesktop.appearance
  /// accent-color), under Windows the desktop window manager's (the registry),
  /// under macOS NSColor's controlAccentColor; a change becomes
  /// system_colors_changed. Asked on first use.
  /// \return The accent color; std::nullopt if the system names none.
  [[nodiscard]] std::optional<gfx::Color> accent_color() const override;
  /// Under Linux GNOME's font-name and monospace-font-name from the desktop's
  /// portal (org.gnome.desktop.interface), under Windows the font of message
  /// boxes (NONCLIENTMETRICS); none under macOS, whose interface font is not in
  /// the list of the installed fonts. Asked anew with every call.
  /// \return The names; empty where the system names none.
  [[nodiscard]] extension::SystemFontNames system_fonts() const override;
  /// Under Wayland, Windows and macOS; under X11 while a compositing manager
  /// runs; not with the offscreen driver.
  /// \return Whether windows may be transparent, as described above.
  [[nodiscard]] bool has_transparent_windows() const override;
  /// Under macOS (the video driver "cocoa"): NSVisualEffectView behind the
  /// window's pixels (18.20).
  /// \return true under macOS (the video driver "cocoa"), false otherwise.
  [[nodiscard]] bool has_materials() const override;
  /// The system's notifications: under Linux org.freedesktop.Notifications on
  /// the session bus (not_supported without one; after it went away a new
  /// connection, io_error for a notification on the lost one), under Windows a
  /// balloon of an icon in the notification area (Shell_NotifyIcon(), shown as
  /// a toast), under macOS UNUserNotificationCenter, in an application bundle
  /// only (not_supported otherwise).
  /// \param spec The notification: its texts, how long it shows and where a
  /// click goes.
  /// \return Nothing once it is handed over; ErrorCode::not_supported or
  /// ErrorCode::io_error as described above.
  [[nodiscard]] std::expected<void, Error> show_notification(
      const extension::NotificationSpec& spec) override;
  /// SDL_SetAppMetadata(): the ID names the windows opened after it (Wayland's
  /// app_id, X11's WM_CLASS) and goes with the notifications as their
  /// desktop-entry; empty values leave SDL's (the program's name).
  /// \param metadata The application's name, version and ID; empty values keep
  /// SDL's.
  void set_app_metadata(const extension::AppMetadata& metadata) override;

  /// Whether windows made from now on render on the GPU (phase G): the main
  /// thread draws their lists through an OpenGL context of each window with the
  /// backend of the BackendRegistry that has GPU surfaces; without OpenGL, such
  /// a backend or a context they draw on the CPU (reported once,
  /// set_diagnostic_handler()). Popups always draw on the CPU, and so does a
  /// window made with WindowSpec::transparent (one with the frame its Window
  /// draws), without a diagnostic; PlatformWindow::draws_lists() tells how a
  /// window draws. Off by default; NGUI_RENDERER=gpu turns it on at create().
  /// \param gpu Whether windows made from now on render on the GPU.
  void set_gpu_rendering(bool gpu);
  /// Whether new windows render on the GPU.
  /// \return true if new windows render on the GPU (asked for, not necessarily
  /// available), false if on the CPU.
  [[nodiscard]] bool gpu_rendering() const;
  /// Runs \a work on the main thread: at once if called there, otherwise during
  /// the next process_events() or run_queued_work(); does not wait for it.
  /// \param work The work to run; run once, on the main thread.
  void run_on_main_thread(std::function<void()> work);

 private:
  SdlPlatform();

  std::shared_ptr<details::PlatformState> data_;
};

}  // namespace ngui::platform
