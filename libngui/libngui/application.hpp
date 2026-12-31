// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief The application: its looper, its windows, its color scheme and the
/// platform it runs on.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>  // IWYU pragma: export
#include <libngui/looper.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ngui {

class Cursor;

namespace details {
class RemoteListener;
}  // namespace details

/// Which colors the application shows (Haiku's light or dark ui colors).
enum class ColorScheme : std::uint8_t {
  system,  ///< As the user chose for the system (light without a choice).
  light,   ///< Haiku's light colors (Palette::light()).
  dark     ///< Haiku's dark colors (Palette::dark()), or as DarkColors says.
};

/// NewGUI: where the dark colors come from when the application shows them.
enum class DarkColors : std::uint8_t {
  /// The dark colors made by hand: the look's own (ControlLook::colors()), or
  /// Haiku's (Palette::dark()).
  designed,
  /// Computed from the light colors, the look's own or Haiku's
  /// (Palette::with_inverted_brightness()).
  inverted
};

/// NewGUI: whether the application shows its text in the interface font of the
/// desktop (platform::extension::Platform::system_fonts()).
enum class SystemFonts : std::uint8_t {
  /// As the current look wants it (look::LookInfo::system_fonts).
  look,
  /// In every look.
  on,
  /// In none: always the look's own fonts.
  off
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

/// The application, as Haiku's BApplication: a looper whose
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
/// - Windows are reached through messengers (windows()). Windows left when
///   run() ends are quit without being asked, and so are the other loopers
///   that run on threads of their own, which in Haiku end with the team;
///   run() waits for their threads, with a limit.
///   \ref ngui::Application::run "run()" says what holds when it returns.
/// - The cursor functions are static (there is no be_app to call them on):
///   any thread may call them, and they act on the process's cursor.
///
/// Threads (\ref threads): every static member is from any thread: the
/// windows (windows(), count_windows(), window_at()), the process-wide
/// settings and what reads them, and the cursor functions. The other members
/// follow Looper; the application's thread is the main thread. Those that
/// change the application (set_pulse_rate(), use_platform(),
/// set_app_metadata(), enable_remote_control(), disable_remote_control(),
/// start_recording() and stop_recording()) check it: from another thread they
/// assert in a debug build and change nothing (ADR-138), and those with a
/// result return ErrorCode::invalid_argument.
class LIBNGUI_EXPORT Application : public Looper {
 public:
  /// The default pulse rate of Haiku: 0.5 s.
  static constexpr Clock::Time default_pulse_rate = Clock::Time(500000);

  /// The application with MIME type \a signature; \a argc and \a argv as main
  /// got them. init_check() tells whether it can run.
  /// \param signature The application's MIME type, "application/..."; otherwise
  /// init_check() fails.
  /// \param argc The number of entries in \a argv.
  /// \param argv The program name, then the arguments, which go to
  /// argv_received(); may be nullptr. Copied; null entries are skipped.
  explicit Application(std::string_view signature, int argc = 0,
                       char** argv = nullptr);
  /// Ends app_messenger() and the application's place as the one of the
  /// process, stops remote control and ends a recording.
  ///
  /// The process-wide settings outlive it: who draws the window frames, the
  /// color scheme, the accent color, the system's fonts, the blending, the
  /// interface's scale and the Command key (set_window_frames(),
  /// set_color_scheme(), set_accent_color(), set_system_fonts(),
  /// set_blending(), set_ui_scale(), set_command_key()) and the process's
  /// cursor (set_cursor(), hide_cursor()) keep what was last set, by these
  /// functions or by the environment variables a constructor read. They belong
  /// to the process, not to this object (ADR-016): their setters are static and
  /// work before an application exists, and windows read them from their
  /// threads at any time. A program, or a test, that makes another application
  /// later sets again what it needs different.
  ~Application() override;
  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;
  Application(Application&&) = delete;
  Application& operator=(Application&&) = delete;

  /// The window system for this application, before run(); its loop then waits
  /// for the platform's events and the messages together, and
  /// platform::extension::current() gives it to other threads. invalid_argument
  /// for nullptr or once run() was called, also after it returned.
  /// A second call before run() replaces the platform and destroys the one
  /// given before: a pointer kept from platform() is dangling then.
  /// \param platform The window system, taken over by the application.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a platform is
  /// nullptr or run() was called already.
  [[nodiscard]] std::expected<void, Error> use_platform(
      std::unique_ptr<platform::extension::Platform> platform);
  /// The platform \a name of platform::PlatformRegistry::get_default(), or with
  /// an empty name the one it prefers (NGUI_PLATFORM, e.g. "headless" for
  /// tests, else the first that can run); its error otherwise.
  /// \param name The platform's name in
  /// platform::PlatformRegistry::get_default(); empty for the preferred one.
  /// \return Nothing on success; the registry's error if no such platform can
  /// be made, or ErrorCode::invalid_argument if run() was called already.
  [[nodiscard]] std::expected<void, Error> use_platform(std::string_view name);
  /// The platform, nullptr without one.
  /// \return The platform, owned by the application until use_platform()
  /// replaces it; nullptr if use_platform() was not called.
  [[nodiscard]] platform::extension::Platform* platform() const;

  /// invalid_argument for a signature that is not an application MIME type
  /// ("application/..."), or if another application exists in the process.
  /// \return Nothing if the application can run; ErrorCode::invalid_argument
  /// for an invalid signature or if another application exists.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// Runs the loop on the calling thread until the application quits; first
  /// argv_received() (if there are arguments) and ready_to_run(). 0, or 1 if
  /// init_check() fails.
  ///
  /// **The end of run()** (ADR-004). When the loop has ended, run() ends what
  /// would otherwise run on while main() returns, in this order:
  /// -# The windows that ran are quit without being asked (quit(), not
  ///    quit_requested()), one after the other, and run() waits for each. A
  ///    window that never ran (made, but not handed to Looper::run()) is
  ///    neither asked nor quit: it has no thread to answer, its owner
  ///    destroys it.
  /// -# The other loopers that run on threads of their own are quit the same
  ///    way, those started meanwhile too, and run() waits until every looper
  ///    thread has ended, its thread_local objects destroyed, so that nothing
  ///    of theirs runs while the process destroys its static objects and
  ///    unloads look plugins. That reaches as far as one order of
  ///    thread_local destruction does: on Linux and macOS over every module;
  ///    with a shared libngui built with MSVC, where each module destroys its
  ///    own thread_local objects, only over libngui's, and those of the
  ///    program and of a look plugin may still be destroyed after run()
  ///    returned (ADR-004; no test covers that configuration).
  /// -# run() waits for the calls of other threads that use the platform
  ///    (platform::extension::current()), which goes with the application.
  ///
  /// Steps 1 and 2 share one limit: 10 s from the end of the loop. A looper
  /// thread that has not ended by then, a window's as any other's, blocked in
  /// a hook say, is reported (set_diagnostic_handler()), and run() goes on and
  /// returns while that thread still runs; what the thread uses must then
  /// outlive it, which is the program's business. A window that takes all of
  /// the time leaves none for the threads after it: they are quit, and named
  /// too unless they ended at once. Step 3 has no limit; after 10 s it is
  /// reported there and the wait goes on.
  ///
  /// During all three waits the main thread goes on with the platform's work
  /// (platform::extension::Platform::run_queued_work()), which a looper may
  /// need as it quits.
  ///
  /// Not ended by run(): the timer thread of SystemClock. It belongs to
  /// SystemClock::instance(), which joins it when the static objects of the
  /// process are destroyed, after main() returned; a timer that fires until
  /// then sends to loopers that are gone, which fails with not_found.
  /// \return 0 after the application quit, or 1 if init_check() fails.
  int run();

  /// The arguments after the program name.
  /// \param arguments The arguments of the constructor's \a argv without the
  /// program name; not empty.
  virtual void argv_received(std::span<const std::string> arguments);
  /// Files to open (msg_refs_received, their paths in "paths"): from a
  /// FilePanel whose target is the application, or from the system, such as
  /// documents opened with it in the Finder or dropped on its Dock icon (macOS;
  /// SDL reports them as a drop without a window). Nothing by default.
  /// \param message The msg_refs_received message, the files in its "paths"
  /// field; owned by the caller.
  virtual void refs_received(Message* message);
  /// The application is about to process messages.
  virtual void ready_to_run();
  /// Called at the pulse rate.
  virtual void pulse();
  /// The application became active (one of its windows has the input focus) or
  /// inactive (none has it); nothing by default. Not called when the focus
  /// moves between its windows.
  /// \param active true if the application became active, false if it became
  /// inactive.
  virtual void app_activated(bool active);
  /// The user asks for the about box (msg_about_requested); nothing by
  /// default.
  virtual void about_requested();
  /// Asks the windows in the order they were made, as Haiku's: each that agrees
  /// quits at once, the first that refuses ends the asking with false. True if
  /// all agreed. A window that never ran (Looper::run()) is not asked. Waits
  /// for each answer, so a window must not wait for the application meanwhile.
  /// The platform's work for the main thread goes on
  /// (platform::extension::Platform::run_queued_work()), so the window may make
  /// an alert or use the clipboard.
  /// \return true if all windows asked agreed to quit, false if one refused.
  bool quit_requested() override;
  /// The windows of the application.
  /// \return The number of windows, as windows() has them.
  [[nodiscard]] static std::int32_t count_windows();
  /// Messengers to its windows, in the order they were made; there are no
  /// pointers to them (CONVENTION.md, section N2.4).
  /// \return A messenger per window, in the order they were made; empty if
  /// there are none.
  [[nodiscard]] static std::vector<Messenger> windows();
  /// Window \a index of windows(), an invalid messenger if there is none (Haiku
  /// returns a Window*).
  /// \param index The window's index in windows(), from 0.
  /// \return A messenger to the window; an invalid messenger if \a index is
  /// negative or not less than count_windows().
  [[nodiscard]] static Messenger window_at(std::int32_t index);

  // Cursor control

  /// The cursor shown where no view has one of its own
  /// (View::set_view_cursor()); the arrow by default.
  /// \param cursor The cursor to show; copied.
  /// \return Nothing on success; ErrorCode::invalid_argument for a cursor
  /// that is not valid (Cursor::init_check()), which changes nothing
  /// (NewGUI: Haiku's SetCursor() ignores it; ADR-138).
  [[nodiscard]] static std::expected<void, Error> set_cursor(
      const Cursor& cursor);
  /// Undoes one hide_cursor().
  static void show_cursor();
  /// Hides the cursor until as many show_cursor() calls.
  static void hide_cursor();
  /// Hides the cursor until the mouse moves.
  static void obscure_cursor();
  /// hide_cursor() was called more often than show_cursor().
  /// \return Whether hide_cursor() was called more often than show_cursor().
  [[nodiscard]] static bool is_cursor_hidden();

  /// The interval of pulse(); 0 stops it.
  /// \param rate The interval between two pulse() calls; 0 stops the pulse. A
  /// negative one is a programming error: asserted, then ignored, as by
  /// Window::set_pulse_rate() (NewGUI: Haiku's SetPulseRate() takes it as 0,
  /// which stops the pulse; API consistency analysis 2026-12-16T15-02-14,
  /// finding 61).
  void set_pulse_rate(Clock::Time rate);
  /// NewGUI: who draws the frames of the windows made from now on;
  /// WindowFrames::system by default, WindowFrames::look with the environment
  /// variable NGUI_WINDOW_FRAMES=look. With WindowFrames::look, each window's
  /// frame is its own look's. From any thread, at any
  /// time; windows already open keep their frames.
  /// \param frames Who draws the frames: the system or the look.
  static void set_window_frames(WindowFrames frames);
  /// NewGUI: as set_window_frames(frames), but with WindowFrames::look the
  /// frames of the look
  /// \a frame_look (its id in LookRegistry::get_default()), whatever look the
  /// windows draw their controls in, as Haiku chooses its decorator apart from
  /// its control look; also NGUI_WINDOW_FRAMES=look:haiku for "haiku". An empty
  /// id, or a look that is not registered, does not fit the backend (L9) or has
  /// no frame, leaves each window its own look's frame. A window keeps this
  /// frame when the looks change.
  /// \param frames Who draws the frames: the system or the look.
  /// \param frame_look The id of the look whose frames windows get with
  /// WindowFrames::look; empty for each window's own look.
  static void set_window_frames(WindowFrames frames,
                                std::string_view frame_look);
  /// Who draws the frames of new windows.
  /// \return Who draws the frames of new windows: WindowFrames::system unless
  /// set otherwise.
  [[nodiscard]] static WindowFrames window_frames();
  /// The id of the look whose frames new windows get with WindowFrames::look;
  /// empty for each window's own look.
  /// \return The look's id; empty for each window's own look.
  [[nodiscard]] static std::string window_frames_look();
  /// NewGUI: which colors the application shows (Palette::current());
  /// ColorScheme::system by default, or as the environment variable
  /// NGUI_COLOR_SCHEME=light, dark or system says. With ColorScheme::system the
  /// colors follow the user's choice while the
  /// application runs, with the system's accent color (Palette::with_accent()).
  /// From any thread, at any time; without a running application
  /// ColorScheme::system shows the light colors. Setting the scheme it has
  /// changes nothing. A change to ColorScheme::system, while an application
  /// runs, asks the platform for the system's colors, which may wait for the
  /// main thread: the caller must not hold a lock that the main thread waits
  /// for (a Locker is fine, its waits go on with the platform's work).
  /// \param scheme Light, dark, or following the system.
  static void set_color_scheme(ColorScheme scheme);
  /// Which colors the application shows.
  /// \return The color scheme last set; ColorScheme::system by default.
  [[nodiscard]] static ColorScheme color_scheme();
  /// NewGUI: where the dark colors come from, in every look:
  /// DarkColors::designed by default, or as the environment variable
  /// NGUI_DARK_COLORS=designed or inverted says. Dark colors that are shown
  /// change at once; the light ones stay as they are. From any thread, at any
  /// time; setting the value it has changes nothing. While the colors follow
  /// the system (ColorScheme::system) and an application runs, a change asks
  /// the platform, which may wait for the main thread, as set_color_scheme()
  /// says.
  /// \param colors Made by hand, or computed from the light colors.
  static void set_dark_colors(DarkColors colors);
  /// Where the dark colors come from.
  /// \return The value last set; DarkColors::designed by default.
  [[nodiscard]] static DarkColors dark_colors();
  /// NewGUI: whether the text is shown in the desktop's interface font, for
  /// the font roles (text::FontRole) that views and looks draw in:
  /// SystemFonts::look by default, or as the environment variable
  /// NGUI_SYSTEM_FONTS=look, on or off says. Bold is the family's bold style.
  /// A font the system does not name, or that is not installed, stays the
  /// look's; the size is the text system's in any case. The windows lay out
  /// anew at once. The system is asked when the application gets its platform
  /// and starts, and when this setting or the look changes, not when the user
  /// chooses another font. From any thread, at any time; without a running
  /// application SystemFonts::on takes effect with the next one.
  /// \param fonts Whether to use the desktop's fonts.
  static void set_system_fonts(SystemFonts fonts);
  /// Whether the desktop's fonts are used.
  /// \return The value last set; SystemFonts::look by default.
  [[nodiscard]] static SystemFonts system_fonts();
  /// NewGUI: whose accent color the application shows while it follows the
  /// system's colors: AccentColor::system by default, or as the environment
  /// variable NGUI_ACCENT_COLOR=system or look says; AccentColor::custom with
  /// the color of set_accent_color(const gfx::Color&). The colors change at
  /// once. From any thread, at any time; setting the accent it has changes
  /// nothing. While the colors follow the system (ColorScheme::system) and an
  /// application runs, a change asks the platform, which may wait for the main
  /// thread, as set_color_scheme() says.
  /// \param accent Whose accent color: the system's, the look's, or the custom
  /// one.
  static void set_accent_color(AccentColor accent);
  /// NewGUI: \a color as the application's own accent color
  /// (AccentColor::custom), light and dark, in every color scheme; a change of
  /// the system's accent or scheme keeps it. As the environment variable
  /// NGUI_ACCENT_COLOR=\#rrggbb. The colors change at once. From any thread, at
  /// any time; the custom color it has already changes nothing. While the
  /// colors follow the system and an application runs, a change asks the
  /// platform, which may wait for the main thread, as set_color_scheme() says.
  /// \param color The accent color; also selects AccentColor::custom.
  static void set_accent_color(const gfx::Color& color);
  /// Whose accent color the application shows.
  /// \return Whose accent color the application shows; AccentColor::system by
  /// default.
  [[nodiscard]] static AccentColor accent_color();
  /// The color of the last set_accent_color() with a color, or of
  /// NGUI_ACCENT_COLOR=\#rrggbb; what AccentColor::custom shows. Transparent
  /// black before any.
  /// \return The custom accent color; transparent black if none was set.
  [[nodiscard]] static gfx::Color custom_accent_color();
  /// NewGUI: how the windows blend colors and interpolate gradients
  /// (specification 24.1): gfx::extension::Blending::encoded (gamma-naive, as
  /// Haiku's app_server) by default, or as the environment variable
  /// NGUI_BLENDING=encoded or linear says. Every window draws anew, on a change
  /// only; a backend without gfx::Caps::linear_blending stays encoded. Icons
  /// always blend in linear light, as Haiku's. From any thread, at any time.
  /// \param blending Encoded or linear blending.
  static void set_blending(gfx::extension::Blending blending);
  /// How the windows blend.
  /// \return The blending last set; gfx::extension::Blending::encoded by
  /// default.
  [[nodiscard]] static gfx::extension::Blending blending();
  /// NewGUI: how large the user wants the interface, on top of the scaling of
  /// the display (ADR-165): 1 by default, or as the environment variable
  /// NGUI_UI_SCALE says. Text, icons, borders and distances grow alike and stay
  /// sharp. Applies at once: the windows keep their logical size and so grow or
  /// shrink on the screen, at most to its usable area; a maximized window keeps
  /// its place and shows less or more. From any thread, at any time.
  /// \param scale The scale, limited to min_ui_scale to max_ui_scale; a value
  /// that is no finite number changes nothing.
  static void set_ui_scale(float scale);
  /// How large the user wants the interface.
  /// \return The scale last set; 1 by default.
  [[nodiscard]] static float ui_scale();
  static constexpr float min_ui_scale = 0.5F;  ///< The smallest ui_scale().
  static constexpr float max_ui_scale = 4.0F;  ///< The largest ui_scale().
  /// NewGUI: which key of a PC keyboard is Command, for the keys pressed from
  /// now on: CommandKey::alt by default (as Haiku), or as the environment
  /// variable NGUI_COMMAND_KEY=alt or ctrl says. With CommandKey::control, Ctrl
  /// and Alt swap their
  /// roles: Ctrl+C copies and Alt is Control. Menus show the key's symbol
  /// beside their shortcuts; on a change every window measures and draws its
  /// views anew (NewGUI). Without effect on macOS, whose keyboards have
  /// their own Command key (Cmd, ⌘ in menus). From any thread, at any time.
  /// \param key The key that acts as Command: CommandKey::alt or
  /// CommandKey::control.
  static void set_command_key(CommandKey key);
  /// Which key of a PC keyboard is Command.
  /// \return The key that acts as Command; CommandKey::alt by default.
  [[nodiscard]] static CommandKey command_key();
  /// The interval of pulse(), 0 if stopped.
  /// \return The interval of pulse(); 0 if the pulse is stopped.
  [[nodiscard]] Clock::Time pulse_rate() const;
  /// True until ready_to_run() has returned.
  /// \return true until ready_to_run() has returned, false afterwards.
  [[nodiscard]] bool is_launching() const;
  /// The MIME type given to the constructor.
  /// \return The MIME type, as given to the constructor even if it is invalid.
  [[nodiscard]] const std::string& signature() const;
  /// What identifies the running application (Haiku's GetAppInfo() into an
  /// app_info).
  /// \return The application's signature, process id, thread and executable
  /// path.
  [[nodiscard]] AppInfo get_app_info() const;
  /// NewGUI: what the desktop knows the application by: its name for people
  /// ("Beezer"), its version and its ID in reverse DNS
  /// ("io.github.example.App"), the name of its desktop file without
  /// ".desktop". With SDL under Linux the ID names its windows (Wayland's
  /// app_id, X11's WM_CLASS), so that the desktop shows them with the desktop
  /// file's name and icon, and its notifications (desktop-entry). Before run(),
  /// best before use_platform(); the platform gets it either way. Empty values
  /// leave the platform's defaults. invalid_argument for an ID that is not
  /// reverse DNS (at least two parts of letters, digits, "_" and "-" joined by
  /// ".", none starting with a digit, at most 255 characters), or once run()
  /// was called, also after it returned.
  /// \param name The name people know the application by; empty for the
  /// platform's default.
  /// \param version The application's version; empty for the platform's
  /// default.
  /// \param id The ID in reverse DNS, e.g. "io.github.example.App"; empty for
  /// the platform's default.
  /// \return Nothing on success; ErrorCode::invalid_argument for an \a id that
  /// is not reverse DNS, or once run() was called.
  [[nodiscard]] std::expected<void, Error> set_app_metadata(
      std::string_view name, std::string_view version, std::string_view id);
  /// NewGUI: as set_app_metadata() set it; empty values before.
  /// \return The metadata; empty values if set_app_metadata() was not called.
  [[nodiscard]] const platform::extension::AppMetadata& app_metadata() const;

  /// The system commands (the msg_ constants of app_defs.hpp), then as
  /// Looper's.
  /// \param message The message to dispatch; owned by the looper.
  /// \param handler The handler it is addressed to.
  void dispatch_message(Message* message, Handler* handler) override;

  // Scripting (specification 20.7)

  /// Answers "Name" (its signature) and the count of "Window"; otherwise as
  /// Looper's.
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// "Window" by index, reverse index or title passes the message on to that
  /// window (Haiku forwards it so); otherwise as Looper's.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This application for its own properties; nullptr after forwarding
  /// the message to the window, or after replying ErrorCode::out_of_range or
  /// ErrorCode::not_found if there is no such window; otherwise Looper's
  /// result.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-application" and Looper's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  // Remote control (specification 20.7, rule T4) and recording are in the
  // library ngui::remote; without it, or before remote::install()
  // (libngui/remote/install.hpp), they are ErrorCode::not_supported.

  /// Lets other processes of the user send scripting messages
  /// (libngui/remote/remote_control.hpp): listens at remote::endpoint_path() in
  /// \a directory (remote::default_directory() if empty) and returns the
  /// socket. Off until this is called or the application starts with
  /// NGUI_REMOTE_CONTROL=1. Again it starts anew with a new token, in the same
  /// directory or another one; a failure with another directory leaves the
  /// previous socket listening.
  /// \param directory The directory of the socket; empty for
  /// remote::default_directory().
  /// \return The path of the socket; ErrorCode::not_supported before
  /// remote::install(); the error of remote::default_directory() or of starting
  /// to listen otherwise.
  [[nodiscard]] std::expected<std::filesystem::path, Error>
  enable_remote_control(const std::filesystem::path& directory = {});
  /// Stops listening and removes the socket.
  void disable_remote_control();
  /// The socket, empty while remote control is off.
  /// \return The path of the socket; empty while remote control is off.
  [[nodiscard]] std::filesystem::path remote_control_path() const;

  // Record & Replay (specification 20.8, rule T5)

  /// Records the events of the platform into \a file
  /// (libngui/remote/recording.hpp), only the user may read it (how each
  /// system sees to that, remote::Recording::save() says), until
  /// stop_recording(): what they type is in it. The file is a new one, as
  /// save() makes it: a file or a link of that name is removed first, so that
  /// nothing of it, its owner, its mode or its access list, carries over, and
  /// one that cannot be removed is not written. Call it only after the user
  /// agreed (rule T5); starting with NGUI_RECORD=\<file\> is that agreement.
  /// Typing into password fields and views marked private
  /// (View::set_input_private()) is masked. invalid_argument while a recording
  /// runs, io_error if \a file cannot be removed or written.
  /// test::Driver::replay() plays it back.
  /// \param file The file to record into; replaced if it exists, readable only
  /// by the user.
  /// \return Nothing once the recording runs; ErrorCode::not_supported before
  /// remote::install(), ErrorCode::invalid_argument while a recording runs,
  /// ErrorCode::io_error if \a file cannot be removed or written.
  [[nodiscard]] std::expected<void, Error> start_recording(
      const std::filesystem::path& file);
  /// Ends the recording and closes its file (also when the application goes,
  /// which reports the error, set_diagnostic_handler()). io_error if writing
  /// the file failed: the recording ends with the last event written whole
  /// before it. Nothing to do without a recording.
  /// \return Nothing on success or without a recording; ErrorCode::io_error if
  /// writing the file failed.
  [[nodiscard]] std::expected<void, Error> stop_recording();
  /// Whether a recording runs.
  /// \return Whether a recording runs.
  [[nodiscard]] bool is_recording() const;

 private:
  class PlatformEvents;

  // stop_recording() for the destructor, which ends the recording on any
  // thread
  [[nodiscard]] std::expected<void, Error> end_recording();

  std::string signature_;
  platform::extension::AppMetadata app_metadata_;
  std::unique_ptr<platform::extension::Platform> platform_;
  std::vector<std::string> arguments_;
  Clock::Time pulse_rate_ = default_pulse_rate;
  std::unique_ptr<MessageRunner> pulse_runner_;
  bool launching_ = true;
  bool registered_ = false;
  bool valid_signature_;
  std::unique_ptr<details::RemoteListener> remote_;
  bool recording_ = false;
  // the files of a drop without a window, until it completes
  // (msg_refs_received)
  std::vector<std::string> dropped_paths_;
};

/// The messenger of the application, from any thread: Haiku's be_app_messenger.
/// Invalid when there is no application or it has quit.
/// \return The application's messenger; an invalid messenger when there is no
/// application or it has quit.
[[nodiscard]] LIBNGUI_EXPORT Messenger app_messenger();

}  // namespace ngui
