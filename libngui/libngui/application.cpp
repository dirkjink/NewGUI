/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/application.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/environment.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/process_info.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/remote/private/remote_server.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/remote/remote_control.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// Whether \a id is an application ID of the desktop: reverse DNS, as the
// Desktop Entry Specification asks of the names of desktop files (those of
// D-Bus: at least two parts joined by ".", each of letters, digits, "_" and
// "-" and not starting with a digit; at most 255 characters).
bool is_app_id(std::string_view id) {
  if (id.empty() || id.size() > 255) {
    return false;
  }
  int parts = 0;
  std::size_t start = 0;
  while (start <= id.size()) {
    const std::size_t end = std::min(id.find('.', start), id.size());
    const std::string_view part = id.substr(start, end - start);
    if (part.empty() || (part.front() >= '0' && part.front() <= '9')) {
      return false;
    }
    for (const char c : part) {
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-')) {
        return false;
      }
    }
    parts++;
    start = end + 1;
  }
  return parts >= 2;
}

// The one application of the process, as its messenger; the object itself
// is not reachable from other threads.
std::mutex& application_lock() {
  static std::mutex value;
  return value;
}
bool& exists() {
  static bool value = false;
  return value;
}
Messenger& application_messenger() {
  static Messenger value;
  return value;
}
std::string& application_signature() {
  static std::string value;
  return value;
}
platform::extension::Platform*& running_platform() {
  static platform::extension::Platform* value = nullptr;
  return value;
}
// the calls of other threads that hold running_platform (detail::PlatformUse);
// signaled as the last one ends
int& platform_uses() {
  static int value = 0;
  return value;
}
std::condition_variable& platform_released() {
  static std::condition_variable value;
  return value;
}
// whether the application is active (msg_app_activated); floating windows
// follow it
std::atomic<bool>& app_active() {
  static std::atomic<bool> value = true;
  return value;
}
// who draws the frames of new windows (from any thread)
std::atomic<WindowFrames>& window_frames_setting() {
  static std::atomic<WindowFrames> value = WindowFrames::system;
  return value;
}
// the look whose frames the windows get (empty: their own look's); a lock of
// its own, as windows read it from their threads
std::mutex& window_frames_look_lock() {
  static std::mutex value;
  return value;
}
std::string& window_frames_look_setting() {
  static std::string value;
  return value;
}
// which colors the application shows (from any thread)
std::atomic<ColorScheme>& color_scheme_setting() {
  static std::atomic<ColorScheme> value = ColorScheme::system;
  return value;
}
std::atomic<AccentColor>& accent_color_setting() {
  static std::atomic<AccentColor> value = AccentColor::system;
  return value;
}
// The applications of the colors, numbered as they start: each takes its
// number before it reads the settings, so a higher number has read newer
// ones. Two may run at once (the application's thread for a change of the
// system's colors, another for a setter); the palette takes the colors of
// the highest number that finished, not of the one that finished last.
// The lock covers only the comparison and the setting: the computation
// asks the platform, which may wait for the main thread.
std::atomic<std::uint64_t>& colors_started() {
  static std::atomic<std::uint64_t> value = 0;
  return value;
}
std::mutex& colors_set_lock() {
  static std::mutex value;
  return value;
}
std::uint64_t& colors_set() {
  static std::uint64_t value = 0;
  return value;
}

// The application's own accent color (AccentColor::custom); a lock of its
// own, as apply_color_scheme() reads it from any thread
std::mutex& custom_accent_lock() {
  static std::mutex value;
  return value;
}
gfx::Color& custom_accent() {
  static gfx::Color value{};
  return value;
}
std::atomic<gfx::extension::Blending>& blending_setting() {
  static std::atomic<gfx::extension::Blending> value =
      gfx::extension::Blending::encoded;
  return value;
}
// which key of a PC keyboard is Command (from any thread: the platform's
// events, the menus' symbols)
std::atomic<CommandKey>& command_key_setting() {
  static std::atomic<CommandKey> value = CommandKey::alt;
  return value;
}

// How long the end of run() waits for the loopers and for the platform's
// callers before it says so (details::set_ending_patience()).
std::atomic<std::chrono::microseconds>& ending_patience() {
  static std::atomic<std::chrono::microseconds> value =
      details::default_ending_patience;
  return value;
}

bool is_application_signature(std::string_view signature) {
  constexpr std::string_view prefix = "application/";
  return signature.size() > prefix.size() && signature.starts_with(prefix);
}

// Loads the look plugins from the directories in NGUI_LOOK_PATH.
void load_look_plugins_from_environment() {
  // Look plugins from the directories in NGUI_LOOK_PATH (specification
  // 18.6), before the look is chosen, so that the setting may name one;
  // separated as PATH is (";" under Windows, ":" elsewhere).
  if (const std::optional<std::string> path =
          details::environment_variable("NGUI_LOOK_PATH");
      path.has_value() && !path->empty()) {
#if defined(_WIN32)
    constexpr char separator = ';';
#else
    constexpr char separator = ':';
#endif
    std::size_t start = 0;
    while (start <= path->size()) {
      const std::size_t end =
          std::min(path->find(separator, start), path->size());
      if (end > start) {
        const look::LookPluginReport report =
            look::LookRegistry::get_default().load_plugins(
                std::filesystem::path(path->substr(start, end - start)));
        for (const std::string& warning : report.warnings) {
          std::fputs(std::format("ngui: look plugin: {}\n", warning).c_str(),
                     stderr);
        }
      }
      start = end + 1;
    }
  }
}

// Selects the look that NGUI_CONTROL_LOOK names.
void select_look_from_environment() {
  // The look of the user's setting ngui.controlLook (specification 18.4),
  // until there are settings the environment variable NGUI_CONTROL_LOOK;
  // a look that does not fit the backend falls back to "be" (L9).
  if (const std::optional<std::string> look =
          details::environment_variable("NGUI_CONTROL_LOOK");
      look.has_value() && !look->empty()) {
    const auto selection =
        look::LookRegistry::get_default().select_at_start(*look);
    if (selection.has_value() && !selection->warning.empty()) {
      std::fputs(std::format("ngui: {}\n", selection->warning).c_str(), stderr);
    }
  }
}

// Takes the frames of the windows from NGUI_WINDOW_FRAMES.
void window_frames_from_environment() {
  // the frames of the windows (WindowFrames)
  // the words without regard to case, the look's name as given (API
  // consistency finding 76)
  if (const std::optional<std::string> frames =
          details::environment_variable("NGUI_WINDOW_FRAMES");
      frames.has_value() && !frames->empty()) {
    const std::string_view prefix = std::string_view(*frames).substr(0, 5);
    if (details::equals_ignoring_case(*frames, "look")) {
      window_frames_setting() = WindowFrames::look;
    } else if (details::equals_ignoring_case(prefix, "look:") &&
               frames->size() > 5) {
      window_frames_setting() = WindowFrames::look;
      const std::scoped_lock lock(window_frames_look_lock());
      window_frames_look_setting() = frames->substr(5);
    } else if (details::equals_ignoring_case(*frames, "system")) {
      window_frames_setting() = WindowFrames::system;
    } else {
      details::warn_unknown_value("NGUI_WINDOW_FRAMES", *frames,
                                  "look, look:<name> or system");
    }
  }
}

// Takes the colors from NGUI_COLOR_SCHEME.
void color_scheme_from_environment() {
  // the colors (ColorScheme)
  static constexpr std::array<std::string_view, 3> names = {"light", "dark",
                                                            "system"};
  static constexpr std::array<ColorScheme, 3> schemes = {
      ColorScheme::light, ColorScheme::dark, ColorScheme::system};
  if (const std::optional<std::size_t> scheme =
          details::environment_choice("NGUI_COLOR_SCHEME", names)) {
    color_scheme_setting() = schemes.at(*scheme);
  }
}

// Takes the accent color from NGUI_ACCENT_COLOR.
void accent_color_from_environment() {
  // whose accent color (AccentColor)
  if (const std::optional<std::string> accent =
          details::environment_variable("NGUI_ACCENT_COLOR");
      accent.has_value() && !accent->empty()) {
    if (details::equals_ignoring_case(*accent, "system")) {
      accent_color_setting() = AccentColor::system;
    } else if (details::equals_ignoring_case(*accent, "look")) {
      accent_color_setting() = AccentColor::look;
    } else if (const std::optional<gfx::Color> color =
                   details::parse_hex_color(*accent)) {
      const std::scoped_lock lock(custom_accent_lock());
      custom_accent() = *color;
      accent_color_setting() = AccentColor::custom;
    } else {
      details::warn_unknown_value("NGUI_ACCENT_COLOR", *accent,
                                  "system, look or #rrggbb");
    }
  }
}

// Takes the way the windows blend from NGUI_BLENDING.
void blending_from_environment() {
  // how the windows blend (specification 24.1)
  static constexpr std::array<std::string_view, 2> names = {"linear",
                                                            "encoded"};
  if (const std::optional<std::size_t> blending =
          details::environment_choice("NGUI_BLENDING", names)) {
    blending_setting() = *blending == 0 ? gfx::extension::Blending::linear
                                        : gfx::extension::Blending::encoded;
  }
}

// Takes the key that is Command from NGUI_COMMAND_KEY.
void command_key_from_environment() {
  // which key is Command (CommandKey)
  static constexpr std::array<std::string_view, 2> names = {"ctrl", "alt"};
  if (const std::optional<std::size_t> key =
          details::environment_choice("NGUI_COMMAND_KEY", names)) {
    command_key_setting() = *key == 0 ? CommandKey::control : CommandKey::alt;
  }
}

}  // namespace

// The platform as event source of the application's loop.
class Application::PlatformEvents : public Looper::EventSource {
 public:
  explicit PlatformEvents(platform::extension::Platform& platform)
      : platform_(platform) {}

  void process_events() override { platform_.process_events(); }

  void wait_for_events() override { platform_.wait_for_events(); }

  void wake() override { platform_.wake(); }

 private:
  platform::extension::Platform& platform_;
};

Application::Application(std::string_view signature, int argc, char** argv)
    : Looper("application"),
      signature_(signature),
      valid_signature_(is_application_signature(signature)) {
  if (argv != nullptr && argc > 1) {
    for (const char* argument :
         std::span(argv, static_cast<std::size_t>(argc)).subspan(1)) {
      if (argument != nullptr) {
        arguments_.emplace_back(argument);
      }
    }
  }
  {
    const std::scoped_lock lock(application_lock());
    if (!exists()) {
      exists() = true;
      application_messenger() = Messenger(this);
      // active until told otherwise (floating windows show)
      app_active() = true;
      application_signature() = signature_;
      registered_ = true;
    }
  }
  load_look_plugins_from_environment();
  select_look_from_environment();
  window_frames_from_environment();
  color_scheme_from_environment();
  accent_color_from_environment();
  blending_from_environment();
  command_key_from_environment();
  // Remote control only when asked (rule T4): here by the environment.
  if (details::environment_switch("NGUI_REMOTE_CONTROL")) {
    if (const auto path = enable_remote_control(); !path.has_value()) {
      std::fputs(std::format("ngui: remote control: {}\n", path.error().message)
                     .c_str(),
                 stderr);
    }
  }
  // Recording only when asked (rule T5): here by the environment, which
  // whoever sets it agrees to.
  if (const std::optional<std::string> file =
          details::environment_variable("NGUI_RECORD");
      file.has_value() && !file->empty()) {
    if (const auto started = start_recording(*file); !started.has_value()) {
      std::fputs(
          std::format("ngui: recording: {}\n", started.error().message).c_str(),
          stderr);
    }
  }
}

Application::~Application() {
  // no requests any more, before the looper goes
  remote_.reset();
  if (const auto stopped = stop_recording(); !stopped.has_value()) {
    std::fputs(
        std::format("ngui: recording: {}\n", stopped.error().message).c_str(),
        stderr);
  }
  pulse_runner_.reset();
  const std::scoped_lock lock(application_lock());
  if (registered_) {
    exists() = false;
    application_messenger() = Messenger();
    application_signature().clear();
  }
}

std::expected<void, Error> Application::use_platform(
    std::unique_ptr<platform::extension::Platform> platform) {
  if (platform == nullptr) {
    return failure(ErrorCode::invalid_argument, "no platform");
  }
  if (thread() != std::thread::id()) {
    return failure(ErrorCode::invalid_argument, "the application runs already");
  }
  platform_ = std::move(platform);
  platform_->set_app_metadata(app_metadata_);
  return {};
}

std::expected<void, Error> Application::use_platform(std::string_view name) {
  auto platform =
      platform::PlatformRegistry::get_default().create_preferred(name);
  if (!platform.has_value()) {
    return std::unexpected(platform.error());
  }
  return use_platform(std::move(*platform));
}

std::expected<void, Error> Application::set_app_metadata(
    std::string_view name, std::string_view version, std::string_view id) {
  if (thread() != std::thread::id()) {
    return failure(ErrorCode::invalid_argument, "the application runs already");
  }
  if (!id.empty() && !is_app_id(id)) {
    return failure(
        ErrorCode::invalid_argument,
        "not an application ID in reverse DNS: \"" + std::string(id) + "\"");
  }
  app_metadata_ = {.name = std::string(name),
                   .version = std::string(version),
                   .id = std::string(id)};
  if (platform_ != nullptr) {
    platform_->set_app_metadata(app_metadata_);
  }
  return {};
}

const platform::extension::AppMetadata& Application::app_metadata() const {
  return app_metadata_;
}

platform::extension::Platform* Application::platform() const {
  return platform_.get();
}

std::expected<void, Error> Application::init_check() const {
  if (!valid_signature_) {
    return failure(ErrorCode::invalid_argument,
                   "not an application signature: \"" + signature_ + "\"");
  }
  if (!registered_) {
    return failure(ErrorCode::invalid_argument, "there is another application");
  }
  return {};
}

int Application::run() {
  if (!init_check().has_value()) {
    return 1;
  }
  // Started from here, before the messages below are posted: the test
  // kit's wait_for_idle() waits only for loopers that run.
  if (const std::shared_ptr<details::LooperPort> port =
          Messenger(this).port_.lock()) {
    port->set_started(true);
  }
  if (!arguments_.empty()) {
    Message arguments(msg_argv_received);
    (void)arguments.add_int32("argc",
                              static_cast<std::int32_t>(arguments_.size() + 1));
    for (const std::string& argument : arguments_) {
      (void)arguments.add_string("argv", argument);
    }
    (void)post_message(arguments, this);
  }
  (void)post_message(Message(msg_ready_to_run), this);
  // NewGUI: while this thread waits for a window (its quit_requested(), the
  // end below, a synchronous send), the platform's work for the main
  // thread goes on: the window may be waiting for it, e.g. for the
  // platform window of an alert it makes in its quit_requested().
  std::optional<details::WaitingWork> waiting_work;
  if (platform_ == nullptr) {
    run_on_this_thread();
  } else {
    waiting_work.emplace(
        [platform = platform_.get()] { platform->run_queued_work(); });
    {
      const std::scoped_lock lock(application_lock());
      running_platform() = platform_.get();
    }
    // the process's cursor on the new platform
    details::CursorState::get_default().platform_changed();
    // the colors of the system's choice
    details::apply_color_scheme();
    PlatformEvents events(*platform_);
    run_on_this_thread(&events);
  }
  // One patience for the end of all looper threads, the windows' and the
  // others' (ADR-004); what is left of it, never negative.
  const std::chrono::microseconds patience = ending_patience();
  const auto end_of_patience = std::chrono::steady_clock::now() + patience;
  const auto patience_left = [end_of_patience] {
    return std::max(std::chrono::duration_cast<std::chrono::microseconds>(
                        end_of_patience - std::chrono::steady_clock::now()),
                    std::chrono::microseconds::zero());
  };
  // The windows go before the application, and before its platform:
  // quit without asking, one after the other, as Haiku's
  // _QuitAllWindows(true). NewGUI: not one that never ran, which has no
  // thread to end it (its owner destroys it); and one that does not end,
  // blocked in a hook say, holds the application only for the patience
  // left: quit_all() below names it with the other threads.
  for (const Messenger& window : windows()) {
    const std::shared_ptr<details::LooperPort> port = window.port_.lock();
    if (port == nullptr || !port->has_started()) {
      continue;
    }
    if (window.send_message(details::quit_now).has_value()) {
      (void)window.wait_for_looper_quit(patience_left());
    }
  }
  // NewGUI: so do the other loopers, which in Haiku end with the team,
  // after the windows, which may need them as they quit. run() returns
  // once their threads have ended, thread_local objects destroyed, so
  // that nothing of theirs runs on while main() returns (static
  // destruction, look plugins unloaded); the platform stays meanwhile,
  // for a looper that needs it as it quits. A thread, a window's too,
  // that has not ended when the patience is over is named and left
  // running (ADR-004).
  const std::vector<std::string> left =
      details::LooperThreads::quit_all(patience_left());
  if (!left.empty()) {
    std::string names;
    for (const std::string& name : left) {
      names += (names.empty() ? "\"" : ", \"") + name + "\"";
    }
    std::fputs(std::format("ngui: the application ends while {} looper threads "
                           "still run ({})\n",
                           left.size(), names)
                   .c_str(),
               stderr);
  }
  {
    // NewGUI: no new calls of other threads get the platform; those
    // that have it end first, served with the work they queue for
    // the main thread (waiting_work), since the platform goes with the
    // application.
    std::unique_lock lock(application_lock());
    running_platform() = nullptr;
    const auto released = [] { return platform_uses() == 0; };
    if (!details::wait_serving_work(platform_released(), lock, patience,
                                    released)) {
      std::fputs(std::format("ngui: the application waits for {} platform "
                             "calls of other threads\n",
                             platform_uses())
                     .c_str(),
                 stderr);
      (void)details::wait_serving_work(platform_released(), lock,
                                       infinite_timeout, released);
    }
  }
  details::CursorState::get_default().platform_changed();
  pulse_runner_.reset();
  return 0;
}

void Application::dispatch_message(Message* message, Handler* handler) {
  if (handler != this) {
    Looper::dispatch_message(message, handler);
    return;
  }
  switch (message->what) {
    case msg_argv_received: {
      std::vector<std::string> arguments;
      for (std::int32_t i = 0; message->has_string("argv", i); i++) {
        arguments.emplace_back(*message->find_string("argv", i));
      }
      argv_received(arguments);
      break;
    }
    case msg_ready_to_run:
      ready_to_run();
      launching_ = false;
      // The pulse starts once the application has launched.
      set_pulse_rate(pulse_rate_);
      break;
    case msg_pulse:
      pulse();
      break;
    case msg_about_requested:
      about_requested();
      break;
    case msg_refs_received:
      refs_received(message);
      break;
    // a drop without a window: files the system gives the application
    // to open (macOS: the Finder, the Dock icon), as Haiku's Tracker
    // sends B_REFS_RECEIVED
    case msg_drop_begin:
      dropped_paths_.clear();
      break;
    case msg_drop_file:
      if (const auto path = message->find_string("path"); path.has_value()) {
        dropped_paths_.emplace_back(*path);
      }
      break;
    case msg_drop_complete:
      if (!dropped_paths_.empty()) {
        Message refs(msg_refs_received);
        (void)refs.add_strings("paths", dropped_paths_);
        dropped_paths_.clear();
        (void)post_message(refs);
      }
      break;
    case msg_app_activated: {
      const bool active = message->get_bool("active", false);
      app_active() = active;
      app_activated(active);
      // the windows show or hide their floating ones (floating_app)
      for (const Messenger& window : windows()) {
        (void)window.send_message(details::app_active_changed);
      }
      break;
    }
    case platform::extension::system_colors_changed:
      // the user switched the system's colors
      details::apply_color_scheme();
      break;
    default:
      Looper::dispatch_message(message, handler);
  }
}

void Application::argv_received(std::span<const std::string> /*unused*/) {}

void Application::ready_to_run() {}

void Application::pulse() {}

void Application::app_activated(bool /*unused*/) {}

void Application::about_requested() {}

void Application::refs_received(Message* /*unused*/) {}

bool Application::quit_requested() {
  // As Haiku's _WindowQuitLoop(): a window that agrees quits on its own
  // (Looper::dispatch_message()), so the answer is all that is needed.
  for (const Messenger& window : windows()) {
    // NewGUI: a window that never ran has no thread to answer; it is
    // not asked (Haiku asks it on the calling thread, but here it
    // belongs to its owner).
    const std::shared_ptr<details::LooperPort> port = window.port_.lock();
    if (port == nullptr || !port->has_started()) {
      continue;
    }
    Message reply;
    if (!window.send_message(Message(msg_quit_requested), &reply).has_value()) {
      continue;
    }
    if (reply.what == msg_reply && !reply.get_bool("result", true)) {
      return false;
    }
  }
  return true;
}

std::int32_t Application::count_windows() {
  return static_cast<std::int32_t>(windows().size());
}

std::vector<Messenger> Application::windows() { return Window::windows(); }

Messenger Application::window_at(std::int32_t index) {
  const std::vector<Messenger> windows = ngui::Application::windows();
  if (index < 0 || static_cast<std::size_t>(index) >= windows.size()) {
    return {};
  }
  return windows[static_cast<std::size_t>(index)];
}

AppInfo Application::get_app_info() const {
  return AppInfo{.signature = signature_,
                 .process = details::process_id(),
                 .thread = thread(),
                 .executable = details::executable_path()};
}

void Application::set_pulse_rate(Clock::Time rate) {
  assert(rate >= Clock::Time::zero() &&
         "Application::set_pulse_rate(): negative");
  if (rate < Clock::Time::zero()) {
    return;
  }
  pulse_rate_ = rate;
  pulse_runner_.reset();
  if (pulse_rate_ > Clock::Time::zero() && !is_launching()) {
    pulse_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(msg_pulse), pulse_rate_);
  }
}

Clock::Time Application::pulse_rate() const { return pulse_rate_; }

bool Application::is_launching() const { return launching_; }

const std::string& Application::signature() const { return signature_; }

bool details::app_is_active() { return app_active(); }

Messenger app_messenger() {
  const std::scoped_lock lock(application_lock());
  return application_messenger();
}

void Application::set_color_scheme(ColorScheme scheme) {
  // NewGUI: only a change recomputes the colors (ADR-140, API consistency
  // finding 53)
  if (color_scheme_setting().exchange(scheme) == scheme) {
    return;
  }
  details::apply_color_scheme();
}

ColorScheme Application::color_scheme() { return color_scheme_setting(); }

void Application::set_accent_color(AccentColor accent) {
  if (accent_color_setting().exchange(accent) == accent) {
    return;
  }
  details::apply_color_scheme();
}

void Application::set_accent_color(const gfx::Color& color) {
  bool same_color = false;
  {
    const std::scoped_lock lock(custom_accent_lock());
    same_color = custom_accent() == color;
    custom_accent() = color;
  }
  if (accent_color_setting().exchange(AccentColor::custom) ==
          AccentColor::custom &&
      same_color) {
    return;
  }
  details::apply_color_scheme();
}

AccentColor Application::accent_color() { return accent_color_setting(); }

gfx::Color Application::custom_accent_color() {
  const std::scoped_lock lock(custom_accent_lock());
  return custom_accent();
}

void Application::set_blending(gfx::extension::Blending blending) {
  if (blending_setting().exchange(blending) == blending) {
    return;
  }
  details::post_to_windows(msg_blending_changed);
}

gfx::extension::Blending Application::blending() { return blending_setting(); }

void Application::set_command_key(CommandKey key) {
  // NewGUI: the windows hear a change, as the menus show the key's symbol
  // (API consistency finding 53; it told nobody)
  if (command_key_setting().exchange(key) == key) {
    return;
  }
  details::post_to_windows(msg_command_key_changed);
}

CommandKey Application::command_key() { return command_key_setting(); }

void details::apply_color_scheme() {
  // Haiku's light or dark ui colors, by the application's choice or the
  // system's; following the system, with its accent color too, unless the
  // application keeps the look's (AccentColor::look) or has its own
  // (AccentColor::custom, in every scheme). NewGUI: the current look's
  // colors instead, if it has its own.
  const std::uint64_t number = ++colors_started();
  bool dark = color_scheme_setting() == ColorScheme::dark;
  std::optional<gfx::Color> accent;
  if (color_scheme_setting() == ColorScheme::system) {
    const details::PlatformUse use;
    if (platform::extension::Platform* platform = use.get()) {
      dark = platform->color_scheme() ==
             platform::extension::SystemColorScheme::dark;
      if (accent_color_setting() == AccentColor::system) {
        accent = platform->accent_color();
      }
    }
  }
  if (accent_color_setting() == AccentColor::custom) {
    accent = Application::custom_accent_color();
  }
  // NewGUI: the current look's colors, if it has its own (18.10)
  std::optional<look::Palette> colors;
  if (const std::shared_ptr<const look::ControlLook> look =
          look::LookRegistry::get_default().current()) {
    colors = look->colors(dark, accent);
  }
  if (!colors.has_value()) {
    const look::Palette& base =
        dark ? look::Palette::dark() : look::Palette::light();
    colors = accent.has_value() ? base.with_accent(*accent) : base;
  }
  const std::scoped_lock lock(colors_set_lock());
  if (number < colors_set()) {
    return;  // a later application has set newer colors
  }
  colors_set() = number;
  look::Palette::set_current(*colors);
}

void Application::set_window_frames(WindowFrames frames) {
  set_window_frames(frames, {});
}

void Application::set_window_frames(WindowFrames frames,
                                    std::string_view frame_look) {
  {
    const std::scoped_lock lock(window_frames_look_lock());
    window_frames_look_setting() = frame_look;
  }
  window_frames_setting() = frames;
}

std::string Application::window_frames_look() {
  const std::scoped_lock lock(window_frames_look_lock());
  return window_frames_look_setting();
}

WindowFrames Application::window_frames() { return window_frames_setting(); }

void details::set_ending_patience(std::chrono::microseconds patience) {
  assert(patience >= std::chrono::microseconds::zero() &&
         "set_ending_patience(): negative");
  ending_patience() = std::max(patience, std::chrono::microseconds::zero());
}

std::string details::app_signature() {
  const std::scoped_lock lock(application_lock());
  return application_signature();
}

void platform::extension::PlatformWindow::activate() {}

void platform::extension::PlatformWindow::set_always_on_top(bool /* on_top*/) {}

std::optional<gfx::Rect> platform::extension::PlatformWindow::outer_frame()
    const {
  return std::nullopt;
}

void platform::extension::PlatformWindow::set_decorated(bool /* decorated*/) {}

void platform::extension::PlatformWindow::minimize(bool /* minimize*/) {}

std::expected<void, Error> platform::extension::PlatformWindow::send_behind(
    platform::extension::PlatformWindow* /* other*/) {
  return failure(ErrorCode::not_supported,
                 "the window system does not restack windows");
}

void platform::extension::PlatformWindow::set_text_input_area(
    gfx::Rect /* rect*/, std::int32_t /* cursor*/) {}

void platform::extension::PlatformWindow::clear_composition() {}

bool platform::extension::PlatformWindow::is_accessibility_active() const {
  return false;
}

bool platform::extension::PlatformWindow::draws_lists() const { return false; }

std::expected<void, Error> platform::extension::PlatformWindow::present_list(
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    gfx::DisplayListRef /* frame*/, const gfx::Color& /* clear*/) {
  return failure(ErrorCode::not_supported,
                 "the platform does not render lists");
}

std::expected<platform::extension::ShownFrame, Error>
platform::extension::PlatformWindow::read_shown_frame() {
  return failure(ErrorCode::not_supported,
                 "the platform does not render lists");
}

bool platform::extension::PlatformWindow::can_drag_to_system() const {
  return false;
}

std::expected<void, Error>
platform::extension::PlatformWindow::start_system_drag(
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::vector<platform::extension::DragItem> /* items*/) {
  return failure(ErrorCode::not_supported,
                 "the platform has no drags to other applications");
}

bool platform::extension::PlatformWindow::has_system_menu_bar() const {
  return false;
}

void
// The virtual's signature in platform.hpp.
// NOLINTBEGIN(performance-unnecessary-value-param)
platform::extension::PlatformWindow::set_system_menu_bar(
    std::vector<platform::extension::SystemMenuItem> /* menus*/) {}
// NOLINTEND(performance-unnecessary-value-param)

void platform::extension::PlatformWindow::set_frame_layout(
    const platform::extension::WindowFrameLayout& /* layout*/) {}

void platform::extension::PlatformWindow::set_materials(
    const std::vector<platform::extension::MaterialArea>& /* areas*/) {}

bool platform::extension::Platform::has_transparent_windows() const {
  return false;
}

bool platform::extension::Platform::has_materials() const { return false; }

platform::extension::SystemColorScheme
platform::extension::Platform::color_scheme() const {
  return platform::extension::SystemColorScheme::unknown;
}

std::optional<gfx::Color> platform::extension::Platform::accent_color() const {
  return std::nullopt;
}

void platform::extension::PlatformWindow::update_accessibility(
    const accessibility::AccessibleTree& /* tree*/) {}

std::expected<void, Error> Application::set_cursor(const Cursor& cursor) {
  if (!cursor.init_check().has_value()) {
    return failure(ErrorCode::invalid_argument, "the cursor is not valid");
  }
  details::CursorState::get_default().set_app_cursor(cursor.shape());
  return {};
}

void Application::show_cursor() { details::CursorState::get_default().show(); }

void Application::hide_cursor() { details::CursorState::get_default().hide(); }

void Application::obscure_cursor() {
  details::CursorState::get_default().obscure();
}

bool Application::is_cursor_hidden() {
  return details::CursorState::get_default().is_hidden();
}

bool platform::extension::CursorSpec::operator==(
    const platform::extension::CursorSpec& other) const {
  if (image != nullptr || other.image != nullptr) {
    return image != nullptr && other.image != nullptr &&
           (image == other.image || *image == *other.image);
  }
  return system == other.system;
}

void platform::extension::Platform::run_queued_work() {}

void platform::extension::Platform::set_cursor(
    const platform::extension::CursorSpec& /* cursor*/) {}

void platform::extension::Platform::set_cursor_visible(bool /* visible*/) {}

std::expected<void, Error> platform::extension::Platform::show_file_dialog(
    const platform::extension::FileDialogSpec& /* spec*/,
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::function<void(platform::extension::FileDialogResult)> /* done*/) {
  return failure(ErrorCode::not_supported, "no file dialogs");
}

std::expected<void, Error> platform::extension::Platform::show_notification(
    const platform::extension::NotificationSpec& /* spec*/) {
  return failure(ErrorCode::not_supported, "no notifications");
}

void platform::extension::Platform::set_app_metadata(
    const platform::extension::AppMetadata& /* metadata*/) {}

std::expected<void, Error> platform::extension::Platform::set_clipboard(
    const platform::extension::ClipboardData& /* data*/) {
  return failure(ErrorCode::not_supported, "no clipboard");
}

std::expected<platform::extension::ClipboardData, Error>
platform::extension::Platform::clipboard() const {
  return failure(ErrorCode::not_supported, "no clipboard");
}

platform::extension::Platform* platform::extension::current() {
  const std::scoped_lock lock(application_lock());
  return running_platform();
}

details::PlatformUse::PlatformUse() {
  const std::scoped_lock lock(application_lock());
  // Read under the application's lock.
  // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
  platform_ = running_platform();
  if (platform_ != nullptr) {
    platform_uses()++;
  }
}

details::PlatformUse::~PlatformUse() {
  if (platform_ == nullptr) {
    return;
  }
  // signaled under the lock: the application may go on as soon as it
  // has the lock again
  const std::scoped_lock lock(application_lock());
  if (--platform_uses() == 0) {
    platform_released().notify_all();
  }
}

platform::extension::Platform* details::PlatformUse::get() const {
  return platform_;
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/app/Application.cpp (commit b1d497bb69),
// sPropertyInfo without the loopers and the messenger lists, which cannot
// be flattened for remote control.
enum : std::uint32_t {
  window_by_index = 1,
  window_by_name,
  application_itself
};

const std::vector<PropertyInfoEntry> application_properties = {
    {.name = "Window",
     .commands = {},
     .specifiers = {index_specifier, reverse_index_specifier},
     .usage = "A window by index; leads on to its properties.",
     .extra_data = window_by_index,
     .types = {}},
    {.name = "Window",
     .commands = {},
     .specifiers = {name_specifier},
     .usage = "A window by title; leads on to its properties.",
     .extra_data = window_by_name,
     .types = {}},
    {.name = "Name",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "The application's signature.",
     .extra_data = application_itself,
     .types = {TypeCode::string}},
    {.name = "Window",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many windows it has.",
     .extra_data = application_itself,
     .types = {TypeCode::int32}},
};

}  // namespace

void Application::message_received(Message* message) {
  if (message->has_specifiers()) {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value()) {
      const std::int32_t match =
          PropertyInfo(application_properties)
              .find_match(*message, specifier->index, specifier->form,
                          specifier->property);
      Message reply(msg_reply);
      // the result first: the reply is passed by value, and compilers
      // evaluate arguments in different orders
      if (match == 2) {
        const auto added = reply.add_string("result", signature_);
        details::send_scripting_reply(*message, std::move(reply), added);
        return;
      }
      if (match == 3) {
        const auto added = reply.add_int32("result", count_windows());
        details::send_scripting_reply(*message, std::move(reply), added);
        return;
      }
    }
  }
  Looper::message_received(message);
}

Handler* Application::resolve_specifier(Message* message, std::int32_t index,
                                        const Message& specifier,
                                        std::uint32_t form,
                                        std::string_view property) {
  std::uint32_t data = 0;
  // Index 0, not \a index, as Haiku's BApplication::ResolveSpecifier()
  // (Application.cpp): the commands of an entry ("get Name", "count Window")
  // are always compared, so the application answers them for itself wherever
  // the specifier stands; Looper passes \a index (API consistency finding
  // 73, confirmed against Haiku and kept).
  if (PropertyInfo(application_properties)
          .find_match(*message, 0, form, property, &data) < 0) {
    return Looper::resolve_specifier(message, index, specifier, form, property);
  }
  if (data == application_itself) {
    return this;
  }

  // The window is another looper: the message goes there itself, with
  // its reply still owed to the sender.
  const std::vector<details::WindowEntry> windows = details::window_entries();
  std::optional<Messenger> window;
  if (data == window_by_index) {
    const std::int32_t at = details::specified_index(
        specifier, form, static_cast<std::int32_t>(windows.size()));
    if (at >= 0 && static_cast<std::size_t>(at) < windows.size()) {
      window = windows[static_cast<std::size_t>(at)].messenger;
    }
  } else {
    const std::string_view title = specifier.get_string("name", "");
    for (const details::WindowEntry& entry : windows) {
      if (entry.title == title) {
        window = entry.messenger;
        break;
      }
    }
  }
  if (!window.has_value()) {
    reply_scripting_error(
        *message,
        data == window_by_index
            ? Error{.code = ErrorCode::out_of_range,
                    .message = "window index out of range"}
            : Error{.code = ErrorCode::not_found,
                    .message = "no window \"" +
                               std::string(specifier.get_string("name", "")) +
                               "\""});
    return nullptr;
  }
  (void)message->pop_specifier();
  std::unique_ptr<Message> forwarded = detach_current_message();
  if (forwarded != nullptr) {
    (void)window->forward_message(std::move(forwarded));
  }
  return nullptr;
}

std::expected<void, Error> Application::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-application");
      !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(application_properties).to_message());
      !added) {
    return added;
  }
  return Looper::get_supported_suites(data);
}

// #pragma mark - Remote control

std::expected<std::filesystem::path, Error> Application::enable_remote_control(
    const std::filesystem::path& directory) {
  std::filesystem::path where = directory;
  if (where.empty()) {
    auto found = remote::default_directory();
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    where = std::move(*found);
  }
  const std::filesystem::path endpoint =
      remote::endpoint_path(where, signature_, details::process_id());
  // The same endpoint again starts anew, with a new token; the old server
  // has to go first, since the new one listens at its path. NewGUI: another
  // endpoint is started before the old one goes, so that a failure there
  // leaves remote control as it was instead of off.
  if (remote_ != nullptr && remote_->path() == endpoint) {
    remote_.reset();
  }
  auto server = remote::details::RemoteServer::start(endpoint, Messenger(this));
  if (!server.has_value()) {
    return std::unexpected(server.error());
  }
  remote_ = std::move(*server);
  return remote_->path();
}

void Application::disable_remote_control() { remote_.reset(); }

std::filesystem::path Application::remote_control_path() const {
  return remote_ != nullptr ? remote_->path() : std::filesystem::path();
}

std::expected<void, Error> Application::start_recording(
    const std::filesystem::path& file) {
  remote::RecordingStart start;
  start.signature = signature_;
  if (const auto look = look::LookRegistry::default_look()) {
    start.look = std::string(look->info().id);
  }
  start.languages = locale::LocaleRoster::get_default().preferred_languages();
  for (const details::WindowEntry& window : details::window_entries()) {
    start.windows.push_back({window.title});
  }
  if (auto started = remote::details::start_recorder(file, start);
      !started.has_value()) {
    return started;
  }
  recording_ = true;
  return {};
}

std::expected<void, Error> Application::stop_recording() {
  if (!recording_) {
    return {};
  }
  recording_ = false;
  return remote::details::stop_recorder();
}

bool Application::is_recording() const { return recording_; }

}  // namespace ngui
