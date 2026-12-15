/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The application: its looper, its windows, its color scheme and the
/// platform it runs on.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/looper.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

namespace ngui {

class Cursor;

namespace remote::details {
class RemoteServer;
}

/// Which colors the application shows (Haiku's light or dark ui colors).
enum class ColorScheme : std::uint8_t {
  system,  ///< As the user chose for the system (light without a choice).
  light,   ///< Haiku's light colors (Palette::get_default()).
  dark     ///< Haiku's dark colors (Palette::dark()).
};

/// NewGUI: whose accent color the application shows.
enum class AccentColor : std::uint8_t {
  /// The system's, as the user chose it, while the application follows the
  /// system's colors (ColorScheme::system; Palette::with_accent(), or the
  /// look's colors with it, ControlLook::colors()).
  system,
  /// The look's own: no system accent reaches the colors, so a look with colors
  /// of its own shows its accent roles as it brings them (the macOS look its
  /// measured blues) and any other Haiku's.
  look,
  /// The application's own (Application::set_accent_color() with a color), in
  /// every color scheme and whatever the system's is.
  custom
};

/// Which key of a PC keyboard is the Command key (Modifier::command), the key
/// of the shortcuts: Command+C copies, Command+Q quits.
enum class CommandKey : std::uint8_t {
  /// Alt is Command and Ctrl is Control, as in Haiku's default keymap.
  alt,
  /// Ctrl is Command and Alt is Control, as usual under Windows and Linux
  /// (Haiku's keymap option for Windows/Linux shortcuts).
  control
};

/// Who draws the frames of the windows (title tab, borders).
enum class WindowFrames : std::uint8_t {
  system,  ///< The window system, as it draws them for other programs.
  /// NewGUI, as the look's decorator: Haiku's (the yellow tab of "be") where
  /// the platform has transparent windows and the look a decorator, the window
  /// system's otherwise.
  look
};

/// What identifies a running application (Haiku's app_info, without the launch
/// flags and the port, which have no counterpart here).
struct AppInfo {
  std::string signature;  ///< The MIME type (signature()).
  /// The id of its process (Haiku's team).
  std::int64_t process = 0;
  /// The thread that runs the application's loop (thread()); std::thread::id()
  /// before run().
  std::thread::id thread;
  /// The running executable (Haiku's ref), empty if the system does not tell
  /// it.
  std::filesystem::path executable;
};

/// The application (module G4), as Haiku's BApplication: a looper whose
/// loop runs on the thread that calls run(), the main thread, as macOS and
/// SDL require. There is one per process.
///
/// \code
/// int
/// main(int argc, char** argv)
/// {
///     MyApp app("application/x-vnd.example", argc, argv);
///     return app.run();
/// }
/// \endcode
///
/// Differences to Haiku, from the rules on ownership and threads
/// (CONVENTION.md, sections N2.3 and N2.4):
/// - The application belongs to main: an object on its stack, no `new`
///   and no `delete be_app`. run() blocks until the application quits and
///   returns an exit code instead of a thread id.
/// - There is no global `be_app` pointer. Other threads reach the
///   application through app_messenger(), Haiku's be_app_messenger.
/// - argv_received() takes the arguments as strings.
/// - The pulse is timed by Clock::get_default() (rule T1).
/// - Windows are reached through messengers (windows()); windows left when
///   run() ends are quit without being asked, and run() waits for them.
///   So are the other loopers that run on threads of their own, which in
///   Haiku end with the team: run() returns once their threads have ended,
///   thread_local objects destroyed, so nothing of theirs runs on while
///   main() returns. A window that never ran (made, but not handed to
///   Looper::run()) is neither asked nor quit: it has no thread to
///   answer, its owner destroys it.
/// - The cursor functions are static (there is no be_app to call them on):
///   any thread may call them, and they act on the process's cursor.
class LIBNGUI_EXPORT Application : public Looper {
 public:
  /// The default pulse rate of Haiku: 0.5 s.
  static constexpr Clock::Time default_pulse_rate = Clock::Time(500000);

  /// The application with MIME type \a signature; \a argc and \a argv as main
  /// got them. init_check() tells whether it can run.
  Application(std::string_view signature, int argc = 0, char** argv = nullptr);
  /// Ends app_messenger().
  ~Application() override;
  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;
  Application(Application&&) = delete;
  Application& operator=(Application&&) = delete;

  /// The window system for this application, before run(); its loop then waits
  /// for the platform's events and the messages together, and
  /// platform::extension::current() gives it to other threads. invalid_argument
  /// for nullptr or while it runs.
  std::expected<void, Error> use_platform(
      std::unique_ptr<platform::extension::Platform> platform);
  /// The platform \a name of platform::PlatformRegistry::get_default(), or with
  /// an empty name the one it prefers (NGUI_PLATFORM, e.g. "headless" for
  /// tests, else the first that can run); its error otherwise.
  std::expected<void, Error> use_platform(std::string_view name);
  /// The platform, nullptr without one.
  platform::extension::Platform* platform() const;

  /// invalid_argument for a signature that is not an application MIME type
  /// ("application/..."), or if another application exists in the process.
  std::expected<void, Error> init_check() const;
  /// Runs the loop on the calling thread until the application quits; first
  /// argv_received() (if there are arguments) and ready_to_run(). At its end it
  /// quits the windows that ran, then the other loopers with threads of their
  /// own, without asking, and waits until their threads have ended (a looper
  /// that does not end within 10 s is reported on stderr); then it waits for
  /// the calls of other threads that use the platform
  /// (platform::extension::current()). 0, or 1 if init_check() fails.
  int run();

  /// The arguments after the program name.
  virtual void argv_received(std::span<const std::string> arguments);
  /// Files to open (msg_refs_received, their paths in "paths"): from a
  /// FilePanel whose target is the application, or from the system, such as
  /// documents opened with it in the Finder or dropped on its Dock icon (macOS;
  /// SDL reports them as a drop without a window). Nothing by default.
  virtual void refs_received(Message* message);
  /// The application is about to process messages.
  virtual void ready_to_run();
  /// Called at the pulse rate.
  virtual void pulse();
  /// The application became active (one of its windows has the input focus) or
  /// inactive (none has it); nothing by default. Not called when the focus
  /// moves between its windows.
  virtual void app_activated(bool active);
  /// The user asks for the about box; nothing by default until alerts exist
  /// (W6).
  virtual void about_requested();
  /// Asks the windows in the order they were made, as Haiku's: each that agrees
  /// quits at once, the first that refuses ends the asking with false. True if
  /// all agreed. A window that never ran (Looper::run()) is not asked. Waits
  /// for each answer, so a window must not wait for the application meanwhile.
  /// The platform's work for the main thread goes on
  /// (platform::extension::Platform::run_queued_work()), so the window may make
  /// an alert or use the clipboard.
  bool quit_requested() override;
  /// The windows of the application.
  static std::int32_t count_windows();
  /// Messengers to its windows, in the order they were made; there are no
  /// pointers to them (CONVENTION.md, section N2.4).
  static std::vector<Messenger> windows();
  /// Window \a index of windows(), an invalid messenger if there is none (Haiku
  /// returns a Window*).
  static Messenger window_at(std::int32_t index);

  // Cursor control

  /// The cursor shown where no view has one of its own
  /// (View::set_view_cursor()); the arrow by default.
  static void set_cursor(const Cursor& cursor);
  /// Undoes one hide_cursor().
  static void show_cursor();
  /// Hides the cursor until as many show_cursor() calls.
  static void hide_cursor();
  /// Hides the cursor until the mouse moves.
  static void obscure_cursor();
  /// hide_cursor() was called more often than show_cursor().
  static bool is_cursor_hidden();

  /// The interval of pulse(); 0 stops it.
  void set_pulse_rate(Clock::Time rate);
  /// NewGUI: who draws the frames of the windows made from now on; System by
  /// default, Look with the environment variable NGUI_WINDOW_FRAMES=look. With
  /// Look, each window's frame is its own look's.
  static void set_window_frames(WindowFrames frames);
  /// NewGUI: as set_window_frames(frames), but with Look the frames of the look
  /// \a frameLook (its id in LookRegistry::get_default()), whatever look the
  /// windows draw their controls in, as Haiku chooses its decorator apart from
  /// its control look; also NGUI_WINDOW_FRAMES=look:haiku for "haiku". An empty
  /// id, or a look that is not registered, does not fit the backend (L9) or has
  /// no frame, leaves each window its own look's frame. A window keeps this
  /// frame when the looks change.
  static void set_window_frames(WindowFrames frames,
                                std::string_view frame_look);
  /// Who draws the frames of new windows.
  static WindowFrames window_frames();
  /// The id of the look whose frames new windows get with Look; empty for each
  /// window's own look.
  static std::string window_frames_look();
  /// NewGUI: which colors the application shows (Palette::current()); System by
  /// default, or as the environment variable NGUI_COLOR_SCHEME=light, dark or
  /// system says. With System the colors follow the user's choice while the
  /// application runs, with the system's accent color (Palette::with_accent()).
  /// From any thread, at any time; without a running application System shows
  /// the light colors.
  static void set_color_scheme(ColorScheme scheme);
  /// Which colors the application shows.
  static ColorScheme color_scheme();
  /// NewGUI: whose accent color the application shows while it follows the
  /// system's colors: System by default, or as the environment variable
  /// NGUI_ACCENT_COLOR=system or look says; Custom with the color of
  /// set_accent_color(const gfx::Color&). The colors change at once. From any
  /// thread, at any time.
  static void set_accent_color(AccentColor accent);
  /// NewGUI: \a color as the application's own accent color
  /// (AccentColor::custom), light and dark, in every color scheme; a change of
  /// the system's accent or scheme keeps it. As the environment variable
  /// NGUI_ACCENT_COLOR=\#rrggbb. The colors change at once. From any thread, at
  /// any time.
  static void set_accent_color(const gfx::Color& color);
  /// Whose accent color the application shows.
  static AccentColor accent_color();
  /// The color of the last set_accent_color() with a color, or of
  /// NGUI_ACCENT_COLOR=\#rrggbb; what accent_color() Custom shows. Transparent
  /// black before any.
  static gfx::Color custom_accent_color();
  /// NewGUI: how the windows blend colors and interpolate gradients
  /// (specification 24.1): Encoded (gamma-naive, as Haiku's app_server) by
  /// default, or as the environment variable NGUI_BLENDING=encoded or linear
  /// says. Every window draws anew; a backend without
  /// gfx::Caps::linear_blending stays encoded. Icons always blend in linear
  /// light, as Haiku's.
  static void set_blending(gfx::extension::Blending blending);
  /// How the windows blend.
  static gfx::extension::Blending blending();
  /// NewGUI: which key of a PC keyboard is Command, for the keys pressed from
  /// now on: Alt by default (as Haiku), or as the environment variable
  /// NGUI_COMMAND_KEY=alt or ctrl says. With Control, Ctrl and Alt swap their
  /// roles: Ctrl+C copies and Alt is Control. Menus show the key's symbol
  /// beside their shortcuts. Without effect on macOS, whose keyboards have
  /// their own Command key (Cmd, ⌘ in menus).
  static void set_command_key(CommandKey key);
  /// Which key of a PC keyboard is Command.
  static CommandKey command_key();
  /// The interval of pulse(), 0 if stopped.
  Clock::Time pulse_rate() const;
  /// True until ready_to_run() has returned.
  bool is_launching() const;
  /// The MIME type given to the constructor.
  const std::string& signature() const;
  /// What identifies the running application (Haiku's get_app_info() into an
  /// app_info).
  AppInfo get_app_info() const;
  /// NewGUI: what the desktop knows the application by: its name for people
  /// ("Beezer"), its version and its ID in reverse DNS
  /// ("io.github.example.App"), the name of its desktop file without
  /// ".desktop". With SDL under Linux the ID names its windows (Wayland's
  /// app_id, X11's WM_CLASS), so that the desktop shows them with the desktop
  /// file's name and icon, and its notifications (desktop-entry). Before run(),
  /// best before use_platform(); the platform gets it either way. Empty values
  /// leave the platform's defaults. invalid_argument for an ID that is not
  /// reverse DNS (at least two parts of letters, digits, "_" and "-" joined by
  /// ".", none starting with a digit, at most 255 characters), or while the
  /// application runs.
  std::expected<void, Error> set_app_metadata(std::string_view name,
                                              std::string_view version,
                                              std::string_view id);
  /// NewGUI: as set_app_metadata() set it; empty values before.
  const platform::extension::AppMetadata& app_metadata() const;

  /// The system commands of AppDefs.h, then as Looper's.
  void dispatch_message(Message* message, Handler* handler) override;

  // Scripting (specification 20.7)

  /// Answers "Name" (its signature) and the count of "Window"; otherwise as
  /// Looper's.
  void message_received(Message* message) override;
  /// "Window" by index, reverse index or title passes the message on to that
  /// window (Haiku forwards it so); otherwise as Looper's.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-application" and Looper's.
  std::expected<void, Error> get_supported_suites(Message* data) override;

  // Remote control (specification 20.7, rule T4)

  /// Lets other processes of the user send scripting messages
  /// (ngui/RemoteControl.h): listens at remote::endpoint_path() in \a directory
  /// (remote::default_directory() if empty) and returns the socket. Off until
  /// this is called or the application starts with NGUI_REMOTE_CONTROL=1. Again
  /// moves it.
  std::expected<std::filesystem::path, Error> enable_remote_control(
      const std::filesystem::path& directory = {});
  /// Stops listening and removes the socket.
  void disable_remote_control();
  /// The socket, empty while remote control is off.
  std::filesystem::path remote_control_path() const;

  // Record & Replay (specification 20.8, rule T5)

  /// Records the events of the platform into \a file (ngui/Recording.h), only
  /// the user may read it, until stop_recording(): what they type is in it.
  /// Call it only after the user agreed (rule T5); starting with
  /// NGUI_RECORD=\<file\> is that agreement. Typing into password fields and
  /// views marked private (View::set_input_private()) is masked.
  /// invalid_argument while a recording runs, io_error if \a file cannot be
  /// written. Test::Driver::replay() plays it back.
  std::expected<void, Error> start_recording(const std::filesystem::path& file);
  /// Ends the recording and closes its file (also when the application goes,
  /// which writes the error to stderr). io_error if writing the file failed:
  /// the recording ends with the last event written whole before it. Nothing to
  /// do without a recording.
  std::expected<void, Error> stop_recording();
  /// Whether a recording runs.
  bool is_recording() const;

 private:
  class PlatformEvents;

  std::string signature_;
  platform::extension::AppMetadata app_metadata_;
  std::unique_ptr<platform::extension::Platform> platform_;
  std::vector<std::string> arguments_;
  Clock::Time pulse_rate_ = default_pulse_rate;
  std::unique_ptr<MessageRunner> pulse_runner_;
  bool launching_ = true;
  bool registered_ = false;
  bool valid_signature_;
  std::unique_ptr<remote::details::RemoteServer> remote_;
  bool recording_ = false;
  std::vector<std::string> dropped_paths_;
  // the files of a drop without a window, until it
  // completes (msg_refs_received)
};

/// The messenger of the application, from any thread: Haiku's be_app_messenger.
/// Invalid when there is no application or it has quit.
LIBNGUI_EXPORT
Messenger app_messenger();

}  // namespace ngui
