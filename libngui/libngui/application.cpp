/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/application.hpp>
#include <libngui/look/palette.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/app_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/recording.hpp>
#include <libngui/remote/remote_control.hpp>
#include <libngui/window.hpp>

#include <libngui/private/application_private.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/environment.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/process_info.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/remote/private/remote_server.hpp>

namespace ngui {

namespace {

// Whether \a id is an application ID of the desktop: reverse DNS, as the
// Desktop Entry Specification asks of the names of desktop files (those of
// D-Bus: at least two parts joined by ".", each of letters, digits, "_" and
// "-" and not starting with a digit; at most 255 characters).
bool IsAppId(std::string_view id) {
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
std::mutex sLock;
bool sExists = false;
BMessenger sMessenger;
std::string sSignature;
platform::extension::Platform* sPlatform = nullptr;
// the calls of other threads that hold sPlatform (detail::PlatformUse);
// signaled as the last one ends
int sPlatformUses = 0;
std::condition_variable sPlatformReleased;
// whether the application is active (kAppActivated); floating windows
// follow it
std::atomic<bool> sAppActive = true;
// who draws the frames of new windows (from any thread)
std::atomic<BWindowFrames> sWindowFrames = BWindowFrames::System;
// the look whose frames the windows get (empty: their own look's); a lock of
// its own, as windows read it from their threads
std::mutex sWindowFramesLookLock;
std::string sWindowFramesLook;
// which colors the application shows (from any thread)
std::atomic<BColorScheme> sColorScheme = BColorScheme::System;
std::atomic<BAccentColor> sAccentColor = BAccentColor::System;
// The application's own accent color (BAccentColor::Custom); a lock of its
// own, as ApplyColorScheme() reads it from any thread
std::mutex sCustomAccentLock;
gfx::Color sCustomAccent{};
std::atomic<gfx::extension::Blending> sBlending =
    gfx::extension::Blending::encoded;
// which key of a PC keyboard is Command (from any thread: the platform's
// events, the menus' symbols)
std::atomic<BCommandKey> sCommandKey = BCommandKey::Alt;

// How long the end of Run() waits for the loopers and for the platform's
// callers before it says so.
constexpr std::chrono::seconds kEndingPatience{10};

bool IsApplicationSignature(std::string_view signature) {
  constexpr std::string_view kPrefix = "application/";
  return signature.size() > kPrefix.size() && signature.starts_with(kPrefix);
}

}  // namespace

// The platform as event source of the application's loop.
class BApplication::PlatformEvents : public BLooper::EventSource {
 public:
  explicit PlatformEvents(platform::extension::Platform& platform)
      : fPlatform(platform) {}

  void ProcessEvents() override { fPlatform.process_events(); }

  void WaitForEvents() override { fPlatform.wait_for_events(); }

  void Wake() override { fPlatform.wake(); }

 private:
  platform::extension::Platform& fPlatform;
};

BApplication::BApplication(std::string_view signature, int argc, char** argv)
    : BLooper("application"),
      fSignature(signature),
      fValidSignature(IsApplicationSignature(signature)) {
  for (int i = 1; i < argc && argv != nullptr; i++) {
    if (argv[i] != nullptr) {
      fArguments.emplace_back(argv[i]);
    }
  }
  {
    std::scoped_lock lock(sLock);
    if (!sExists) {
      sExists = true;
      sMessenger = BMessenger(this);
      // active until told otherwise (floating windows show)
      sAppActive = true;
      sSignature = fSignature;
      fRegistered = true;
    }
  }
  // Look plugins from the directories in NGUI_LOOK_PATH (specification
  // 18.6), before the look is chosen, so that the setting may name one;
  // separated as PATH is (";" under Windows, ":" elsewhere).
  if (const std::optional<std::string> path =
          detail::EnvironmentVariable("NGUI_LOOK_PATH");
      path.has_value() && !path->empty()) {
#if defined(_WIN32)
    constexpr char kSeparator = ';';
#else
    constexpr char kSeparator = ':';
#endif
    std::size_t start = 0;
    while (start <= path->size()) {
      const std::size_t end =
          std::min(path->find(kSeparator, start), path->size());
      if (end > start) {
        const look::LookPluginReport report =
            look::LookRegistry::get_default().load_plugins(
                std::filesystem::path(path->substr(start, end - start)));
        for (const std::string& warning : report.warnings) {
          std::fprintf(stderr, "ngui: look plugin: %s\n", warning.c_str());
        }
      }
      start = end + 1;
    }
  }
  // The look of the user's setting ngui.controlLook (specification 18.4),
  // until there are settings the environment variable NGUI_CONTROL_LOOK;
  // a look that does not fit the backend falls back to "be" (L9).
  if (const std::optional<std::string> look =
          detail::EnvironmentVariable("NGUI_CONTROL_LOOK");
      look.has_value() && !look->empty()) {
    const auto selection =
        look::LookRegistry::get_default().select_at_start(*look);
    if (selection.has_value() && !selection->warning.empty()) {
      std::fprintf(stderr, "ngui: %s\n", selection->warning.c_str());
    }
  }
  // the frames of the windows (BWindowFrames)
  if (const std::optional<std::string> frames =
          detail::EnvironmentVariable("NGUI_WINDOW_FRAMES")) {
    if (*frames == "look") {
      sWindowFrames = BWindowFrames::Look;
    } else if (frames->starts_with("look:") && frames->size() > 5) {
      sWindowFrames = BWindowFrames::Look;
      std::scoped_lock lock(sWindowFramesLookLock);
      sWindowFramesLook = frames->substr(5);
    } else if (*frames == "system") {
      sWindowFrames = BWindowFrames::System;
    }
  }
  // the colors (BColorScheme)
  if (const std::optional<std::string> scheme =
          detail::EnvironmentVariable("NGUI_COLOR_SCHEME")) {
    if (*scheme == "light") {
      sColorScheme = BColorScheme::Light;
    } else if (*scheme == "dark") {
      sColorScheme = BColorScheme::Dark;
    } else if (*scheme == "system") {
      sColorScheme = BColorScheme::System;
    }
  }
  // whose accent color (BAccentColor)
  if (const std::optional<std::string> accent =
          detail::EnvironmentVariable("NGUI_ACCENT_COLOR")) {
    if (*accent == "system") {
      sAccentColor = BAccentColor::System;
    } else if (*accent == "look") {
      sAccentColor = BAccentColor::Look;
    } else if (const std::optional<gfx::Color> color =
                   detail::ParseHexColor(*accent)) {
      std::scoped_lock lock(sCustomAccentLock);
      sCustomAccent = *color;
      sAccentColor = BAccentColor::Custom;
    }
  }
  // how the windows blend (specification 24.1)
  if (const std::optional<std::string> blending =
          detail::EnvironmentVariable("NGUI_BLENDING")) {
    if (*blending == "linear") {
      sBlending = gfx::extension::Blending::linear;
    } else if (*blending == "encoded") {
      sBlending = gfx::extension::Blending::encoded;
    }
  }
  // which key is Command (BCommandKey)
  if (const std::optional<std::string> key =
          detail::EnvironmentVariable("NGUI_COMMAND_KEY")) {
    if (*key == "ctrl") {
      sCommandKey = BCommandKey::Control;
    } else if (*key == "alt") {
      sCommandKey = BCommandKey::Alt;
    }
  }
  // Remote control only when asked (rule T4): here by the environment.
  if (detail::EnvironmentVariable("NGUI_REMOTE_CONTROL").value_or("") == "1") {
    if (const auto path = EnableRemoteControl(); !path.has_value()) {
      std::fprintf(stderr, "ngui: remote control: %s\n",
                   path.error().message.c_str());
    }
  }
  // Recording only when asked (rule T5): here by the environment, which
  // whoever sets it agrees to.
  if (const std::optional<std::string> file =
          detail::EnvironmentVariable("NGUI_RECORD");
      file.has_value() && !file->empty()) {
    if (const auto started = StartRecording(*file); !started.has_value()) {
      std::fprintf(stderr, "ngui: recording: %s\n",
                   started.error().message.c_str());
    }
  }
}

BApplication::~BApplication() {
  // no requests any more, before the looper goes
  fRemote.reset();
  if (const auto stopped = StopRecording(); !stopped.has_value()) {
    std::fprintf(stderr, "ngui: recording: %s\n",
                 stopped.error().message.c_str());
  }
  fPulseRunner.reset();
  std::scoped_lock lock(sLock);
  if (fRegistered) {
    sExists = false;
    sMessenger = BMessenger();
    sSignature.clear();
  }
}

std::expected<void, Error> BApplication::UsePlatform(
    std::unique_ptr<platform::extension::Platform> platform) {
  if (platform == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no platform");
  }
  if (Thread() != std::thread::id()) {
    return Failure(ErrorCode::InvalidArgument, "the application runs already");
  }
  fPlatform = std::move(platform);
  fPlatform->set_app_metadata(fAppMetadata);
  return {};
}

std::expected<void, Error> BApplication::UsePlatform(std::string_view name) {
  auto platform =
      platform::PlatformRegistry::get_default().create_preferred(name);
  if (!platform.has_value()) {
    return std::unexpected(platform.error());
  }
  return UsePlatform(std::move(*platform));
}

std::expected<void, Error> BApplication::SetAppMetadata(
    std::string_view name, std::string_view version, std::string_view id) {
  if (Thread() != std::thread::id()) {
    return Failure(ErrorCode::InvalidArgument, "the application runs already");
  }
  if (!id.empty() && !IsAppId(id)) {
    return Failure(
        ErrorCode::InvalidArgument,
        "not an application ID in reverse DNS: \"" + std::string(id) + "\"");
  }
  fAppMetadata = {std::string(name), std::string(version), std::string(id)};
  if (fPlatform != nullptr) {
    fPlatform->set_app_metadata(fAppMetadata);
  }
  return {};
}

const platform::extension::AppMetadata& BApplication::AppMetadata() const {
  return fAppMetadata;
}

platform::extension::Platform* BApplication::Platform() const {
  return fPlatform.get();
}

std::expected<void, Error> BApplication::InitCheck() const {
  if (!fValidSignature) {
    return Failure(ErrorCode::InvalidArgument,
                   "not an application signature: \"" + fSignature + "\"");
  }
  if (!fRegistered) {
    return Failure(ErrorCode::InvalidArgument, "there is another application");
  }
  return {};
}

int BApplication::Run() {
  if (!InitCheck().has_value()) {
    return 1;
  }
  if (!fArguments.empty()) {
    BMessage arguments(kArgvReceived);
    (void)arguments.AddInt32("argc",
                             static_cast<std::int32_t>(fArguments.size() + 1));
    for (const std::string& argument : fArguments) {
      (void)arguments.AddString("argv", argument);
    }
    (void)PostMessage(arguments, this);
  }
  (void)PostMessage(BMessage(kReadyToRun), this);
  // NewGUI: while this thread waits for a window (its QuitRequested(), the
  // end below, a synchronous send), the platform's work for the main
  // thread goes on: the window may be waiting for it, e.g. for the
  // platform window of an alert it makes in its QuitRequested().
  std::optional<WaitingWork> waitingWork;
  if (fPlatform == nullptr) {
    _RunOnThisThread();
  } else {
    waitingWork.emplace(
        [platform = fPlatform.get()] { platform->run_queued_work(); });
    {
      std::scoped_lock lock(sLock);
      sPlatform = fPlatform.get();
    }
    // the process's cursor on the new platform
    detail::CursorState::Default().PlatformChanged();
    // the colors of the system's choice
    detail::ApplyColorScheme();
    PlatformEvents events(*fPlatform);
    _RunOnThisThread(&events);
  }
  // The windows go before the application, and before its platform:
  // quit without asking, as Haiku's _QuitAllWindows(true). NewGUI: not
  // one that never ran, which has no thread to end it (its owner
  // destroys it).
  for (const BMessenger& window : Windows()) {
    const std::shared_ptr<LooperPort> port = window.fPort.lock();
    if (port == nullptr || !port->HasStarted()) {
      continue;
    }
    if (window.SendMessage(kQuitNow).has_value()) {
      (void)window.WaitForLooperQuit();
    }
  }
  // NewGUI: so do the other loopers, which in Haiku end with the team.
  // Run() returns once their threads have ended, thread_local objects
  // destroyed, so that nothing of theirs runs on while main() returns
  // (static destruction, look plugins unloaded); the platform stays
  // meanwhile, for a looper that needs it as it quits.
  const std::vector<std::string> left = LooperThreads::QuitAll(kEndingPatience);
  if (!left.empty()) {
    std::string names;
    for (const std::string& name : left) {
      names += (names.empty() ? "\"" : ", \"") + name + "\"";
    }
    std::fprintf(
        stderr,
        "ngui: the application ends while %zu looper threads still run "
        "(%s)\n",
        left.size(), names.c_str());
  }
  {
    // NewGUI: no new calls of other threads get the platform; those
    // that have it end first, served with the work they queue for
    // the main thread (waitingWork), since the platform goes with the
    // application.
    std::unique_lock lock(sLock);
    sPlatform = nullptr;
    const auto released = [] { return sPlatformUses == 0; };
    if (!WaitServingWork(sPlatformReleased, lock, kEndingPatience, released)) {
      std::fprintf(stderr,
                   "ngui: the application waits for %d platform calls of other "
                   "threads\n",
                   sPlatformUses);
      (void)WaitServingWork(sPlatformReleased, lock,
                            BMessenger::kInfiniteTimeout, released);
    }
  }
  detail::CursorState::Default().PlatformChanged();
  fPulseRunner.reset();
  return 0;
}

void BApplication::DispatchMessage(BMessage* message, BHandler* handler) {
  if (handler != this) {
    BLooper::DispatchMessage(message, handler);
    return;
  }
  switch (message->what) {
    case kArgvReceived: {
      std::vector<std::string> arguments;
      for (std::int32_t i = 0; message->HasString("argv", i); i++) {
        arguments.emplace_back(*message->FindString("argv", i));
      }
      ArgvReceived(arguments);
      break;
    }
    case kReadyToRun:
      ReadyToRun();
      fLaunching = false;
      // The pulse starts once the application has launched.
      SetPulseRate(fPulseRate);
      break;
    case kPulse:
      Pulse();
      break;
    case kAboutRequested:
      AboutRequested();
      break;
    case kRefsReceived:
      RefsReceived(message);
      break;
    // a drop without a window: files the system gives the application
    // to open (macOS: the Finder, the Dock icon), as Haiku's Tracker
    // sends B_REFS_RECEIVED
    case kDropBegin:
      fDroppedPaths.clear();
      break;
    case kDropFile:
      if (const auto path = message->FindString("path"); path.has_value()) {
        fDroppedPaths.emplace_back(*path);
      }
      break;
    case kDropComplete:
      if (!fDroppedPaths.empty()) {
        BMessage refs(kRefsReceived);
        (void)refs.AddStrings("paths", fDroppedPaths);
        fDroppedPaths.clear();
        (void)PostMessage(refs);
      }
      break;
    case kAppActivated: {
      const bool active = message->GetBool("active", false);
      sAppActive = active;
      AppActivated(active);
      // the windows show or hide their floating ones (FloatingApp)
      for (const BMessenger& window : Windows()) {
        (void)window.SendMessage(detail::kAppActiveChanged);
      }
      break;
    }
    case platform::extension::system_colors_changed:
      // the user switched the system's colors
      detail::ApplyColorScheme();
      break;
    default:
      BLooper::DispatchMessage(message, handler);
  }
}

void BApplication::ArgvReceived(std::span<const std::string>) {}

void BApplication::ReadyToRun() {}

void BApplication::Pulse() {}

void BApplication::AppActivated(bool) {}

void BApplication::AboutRequested() {}

void BApplication::RefsReceived(BMessage*) {}

bool BApplication::QuitRequested() {
  // As Haiku's _WindowQuitLoop(): a window that agrees quits on its own
  // (BLooper::DispatchMessage()), so the answer is all that is needed.
  for (const BMessenger& window : Windows()) {
    // NewGUI: a window that never ran has no thread to answer; it is
    // not asked (Haiku asks it on the calling thread, but here it
    // belongs to its owner).
    const std::shared_ptr<LooperPort> port = window.fPort.lock();
    if (port == nullptr || !port->HasStarted()) {
      continue;
    }
    BMessage reply;
    if (!window.SendMessage(BMessage(kQuitRequested), &reply).has_value()) {
      continue;
    }
    if (reply.what == kReply && !reply.GetBool("result", true)) {
      return false;
    }
  }
  return true;
}

std::int32_t BApplication::CountWindows() const {
  return static_cast<std::int32_t>(Windows().size());
}

std::vector<BMessenger> BApplication::Windows() const {
  return BWindow::_Windows();
}

BMessenger BApplication::WindowAt(std::int32_t index) const {
  const std::vector<BMessenger> windows = Windows();
  if (index < 0 || static_cast<std::size_t>(index) >= windows.size()) {
    return {};
  }
  return windows[static_cast<std::size_t>(index)];
}

BAppInfo BApplication::GetAppInfo() const {
  return BAppInfo{fSignature, detail::ProcessId(), Thread(),
                  detail::ExecutablePath()};
}

void BApplication::SetPulseRate(Clock::Time rate) {
  fPulseRate = rate > Clock::Time::zero() ? rate : Clock::Time::zero();
  fPulseRunner.reset();
  if (fPulseRate > Clock::Time::zero() && !IsLaunching()) {
    fPulseRunner = std::make_unique<BMessageRunner>(
        BMessenger(this), BMessage(kPulse), fPulseRate);
  }
}

Clock::Time BApplication::PulseRate() const { return fPulseRate; }

bool BApplication::IsLaunching() const { return fLaunching; }

const std::string& BApplication::Signature() const { return fSignature; }

bool detail::AppIsActive() { return sAppActive; }

BMessenger AppMessenger() {
  std::scoped_lock lock(sLock);
  return sMessenger;
}

void BApplication::SetColorScheme(BColorScheme scheme) {
  sColorScheme = scheme;
  detail::ApplyColorScheme();
}

BColorScheme BApplication::ColorScheme() { return sColorScheme; }

void BApplication::SetAccentColor(BAccentColor accent) {
  sAccentColor = accent;
  detail::ApplyColorScheme();
}

void BApplication::SetAccentColor(const gfx::Color& color) {
  {
    std::scoped_lock lock(sCustomAccentLock);
    sCustomAccent = color;
  }
  sAccentColor = BAccentColor::Custom;
  detail::ApplyColorScheme();
}

BAccentColor BApplication::AccentColor() { return sAccentColor; }

gfx::Color BApplication::CustomAccentColor() {
  std::scoped_lock lock(sCustomAccentLock);
  return sCustomAccent;
}

void BApplication::SetBlending(gfx::extension::Blending blending) {
  if (sBlending.exchange(blending) == blending) {
    return;
  }
  detail::PostToWindows(kBlendingChanged);
}

gfx::extension::Blending BApplication::Blending() { return sBlending; }

void BApplication::SetCommandKey(BCommandKey key) { sCommandKey = key; }

BCommandKey BApplication::CommandKey() { return sCommandKey; }

void detail::ApplyColorScheme() {
  // Haiku's light or dark ui colors, by the application's choice or the
  // system's; following the system, with its accent color too, unless the
  // application keeps the look's (BAccentColor::Look) or has its own
  // (BAccentColor::Custom, in every scheme). NewGUI: the current look's
  // colors instead, if it has its own.
  bool dark = sColorScheme == BColorScheme::Dark;
  std::optional<gfx::Color> accent;
  if (sColorScheme == BColorScheme::System) {
    const PlatformUse use;
    if (platform::extension::Platform* platform = use.Get()) {
      dark = platform->color_scheme() ==
             platform::extension::SystemColorScheme::dark;
      if (sAccentColor == BAccentColor::System) {
        accent = platform->accent_color();
      }
    }
  }
  if (sAccentColor == BAccentColor::Custom) {
    accent = BApplication::CustomAccentColor();
  }
  // NewGUI: the current look's colors, if it has its own (18.10)
  if (const std::shared_ptr<const look::ControlLook> look =
          look::LookRegistry::get_default().current()) {
    if (std::optional<look::Palette> colors = look->colors(dark, accent)) {
      look::Palette::set_current(*colors);
      return;
    }
  }
  const look::Palette& base =
      dark ? look::Palette::dark() : look::Palette::get_default();
  look::Palette::set_current(accent.has_value() ? base.with_accent(*accent)
                                                : base);
}

void BApplication::SetWindowFrames(BWindowFrames frames) {
  SetWindowFrames(frames, {});
}

void BApplication::SetWindowFrames(BWindowFrames frames,
                                   std::string_view frameLook) {
  {
    std::scoped_lock lock(sWindowFramesLookLock);
    sWindowFramesLook = frameLook;
  }
  sWindowFrames = frames;
}

std::string BApplication::WindowFramesLook() {
  std::scoped_lock lock(sWindowFramesLookLock);
  return sWindowFramesLook;
}

BWindowFrames BApplication::WindowFrames() { return sWindowFrames; }

std::string detail::AppSignature() {
  std::scoped_lock lock(sLock);
  return sSignature;
}

void platform::extension::PlatformWindow::activate() {}

void platform::extension::PlatformWindow::set_always_on_top(bool /* onTop*/) {}

std::optional<gfx::Rect> platform::extension::PlatformWindow::outer_frame()
    const {
  return std::nullopt;
}

void platform::extension::PlatformWindow::set_decorated(bool /* decorated*/) {}

void platform::extension::PlatformWindow::minimize(bool /* minimize*/) {}

std::expected<void, Error> platform::extension::PlatformWindow::send_behind(
    platform::extension::PlatformWindow* /* other*/) {
  return Failure(ErrorCode::NotSupported,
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
  return Failure(ErrorCode::NotSupported, "the platform does not render lists");
}

std::expected<platform::extension::ShownFrame, Error>
platform::extension::PlatformWindow::read_shown_frame() {
  return Failure(ErrorCode::NotSupported, "the platform does not render lists");
}

bool platform::extension::PlatformWindow::can_drag_to_system() const {
  return false;
}

std::expected<void, Error>
platform::extension::PlatformWindow::start_system_drag(
    // The virtual's signature in platform.hpp.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    std::vector<platform::extension::DragItem> /* items*/) {
  return Failure(ErrorCode::NotSupported,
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

void BApplication::SetCursor(const BCursor& cursor) {
  if (cursor.InitCheck().has_value()) {
    detail::CursorState::Default().SetAppCursor(cursor.Shape());
  }
}

void BApplication::ShowCursor() { detail::CursorState::Default().Show(); }

void BApplication::HideCursor() { detail::CursorState::Default().Hide(); }

void BApplication::ObscureCursor() { detail::CursorState::Default().Obscure(); }

bool BApplication::IsCursorHidden() {
  return detail::CursorState::Default().IsHidden();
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
  return Failure(ErrorCode::NotSupported, "no file dialogs");
}

std::expected<void, Error> platform::extension::Platform::show_notification(
    const platform::extension::NotificationSpec& /* spec*/) {
  return Failure(ErrorCode::NotSupported, "no notifications");
}

void platform::extension::Platform::set_app_metadata(
    const platform::extension::AppMetadata& /* metadata*/) {}

std::expected<void, Error> platform::extension::Platform::set_clipboard(
    const platform::extension::ClipboardData& /* data*/) {
  return Failure(ErrorCode::NotSupported, "no clipboard");
}

std::expected<platform::extension::ClipboardData, Error>
platform::extension::Platform::clipboard() const {
  return Failure(ErrorCode::NotSupported, "no clipboard");
}

platform::extension::Platform* platform::extension::current() {
  std::scoped_lock lock(sLock);
  return sPlatform;
}

detail::PlatformUse::PlatformUse() {
  std::scoped_lock lock(sLock);
  fPlatform = sPlatform;
  if (fPlatform != nullptr) {
    sPlatformUses++;
  }
}

detail::PlatformUse::~PlatformUse() {
  if (fPlatform == nullptr) {
    return;
  }
  // signaled under the lock: the application may go on as soon as it
  // has the lock again
  std::scoped_lock lock(sLock);
  if (--sPlatformUses == 0) {
    sPlatformReleased.notify_all();
  }
}

platform::extension::Platform* detail::PlatformUse::Get() const {
  return fPlatform;
}

// #pragma mark - Scripting

namespace {

// Ported from Haiku: src/kits/app/Application.cpp (commit b1d497bb69),
// sPropertyInfo without the loopers and the messenger lists, which cannot
// be flattened for remote control.
enum : std::uint32_t { kWindowByIndex = 1, kWindowByName, kApplicationItself };

const std::vector<BPropertyInfoEntry> kApplicationProperties = {
    {"Window",
     {},
     {kIndexSpecifier, kReverseIndexSpecifier},
     "A window by index; leads on to its properties.",
     kWindowByIndex,
     {}},
    {"Window",
     {},
     {kNameSpecifier},
     "A window by title; leads on to its properties.",
     kWindowByName,
     {}},
    {"Name",
     {kGetProperty},
     {kDirectSpecifier},
     "The application's signature.",
     kApplicationItself,
     {BTypeCode::String}},
    {"Window",
     {kCountProperties},
     {kDirectSpecifier},
     "How many windows it has.",
     kApplicationItself,
     {BTypeCode::Int32}},
};

}  // namespace

void BApplication::MessageReceived(BMessage* message) {
  if (message->HasSpecifiers()) {
    const auto specifier = message->GetCurrentSpecifier();
    if (specifier.has_value()) {
      const std::int32_t match =
          BPropertyInfo(kApplicationProperties)
              .FindMatch(*message, specifier->index, specifier->form,
                         specifier->property);
      BMessage reply(kReply);
      // the result first: the reply is passed by value, and compilers
      // evaluate arguments in different orders
      if (match == 2) {
        const auto added = reply.AddString("result", fSignature);
        detail::SendScriptingReply(*message, std::move(reply), added);
        return;
      }
      if (match == 3) {
        const auto added = reply.AddInt32("result", CountWindows());
        detail::SendScriptingReply(*message, std::move(reply), added);
        return;
      }
    }
  }
  BLooper::MessageReceived(message);
}

BHandler* BApplication::ResolveSpecifier(BMessage* message, std::int32_t index,
                                         const BMessage& specifier,
                                         std::uint32_t form,
                                         std::string_view property) {
  std::uint32_t data = 0;
  if (BPropertyInfo(kApplicationProperties)
          .FindMatch(*message, 0, form, property, &data) < 0) {
    return BLooper::ResolveSpecifier(message, index, specifier, form, property);
  }
  if (data == kApplicationItself) {
    return this;
  }

  // The window is another looper: the message goes there itself, with
  // its reply still owed to the sender.
  const std::vector<detail::WindowEntry> windows = detail::WindowEntries();
  std::optional<BMessenger> window;
  if (data == kWindowByIndex) {
    const std::int32_t at = detail::SpecifiedIndex(
        specifier, form, static_cast<std::int32_t>(windows.size()));
    if (at >= 0 && static_cast<std::size_t>(at) < windows.size()) {
      window = windows[static_cast<std::size_t>(at)].messenger;
    }
  } else {
    const std::string_view title = specifier.GetString("name", "");
    for (const detail::WindowEntry& entry : windows) {
      if (entry.title == title) {
        window = entry.messenger;
        break;
      }
    }
  }
  if (!window.has_value()) {
    ReplyScriptingError(
        *message,
        data == kWindowByIndex
            ? Error{ErrorCode::OutOfRange, "window index out of range"}
            : Error{ErrorCode::NotFound,
                    "no window \"" +
                        std::string(specifier.GetString("name", "")) + "\""});
    return nullptr;
  }
  (void)message->PopSpecifier();
  std::unique_ptr<BMessage> forwarded = DetachCurrentMessage();
  if (forwarded != nullptr) {
    (void)window->ForwardMessage(std::move(forwarded));
  }
  return nullptr;
}

std::expected<void, Error> BApplication::GetSupportedSuites(BMessage* data) {
  if (data == nullptr) {
    return Failure(ErrorCode::InvalidArgument, "no message for the suites");
  }
  if (auto added = data->AddString("suites", "suite/vnd.Be-application");
      !added) {
    return added;
  }
  if (auto added = data->AddMessage(
          "messages", BPropertyInfo(kApplicationProperties).ToMessage());
      !added) {
    return added;
  }
  return BLooper::GetSupportedSuites(data);
}

// #pragma mark - Remote control

std::expected<std::filesystem::path, Error> BApplication::EnableRemoteControl(
    const std::filesystem::path& directory) {
  std::filesystem::path where = directory;
  if (where.empty()) {
    auto found = remote::default_directory();
    if (!found.has_value()) {
      return std::unexpected(found.error());
    }
    where = std::move(*found);
  }
  fRemote.reset();
  const std::int64_t process = detail::ProcessId();
  auto server = remote::details::RemoteServer::start(
      remote::endpoint_path(where, fSignature, process), BMessenger(this));
  if (!server.has_value()) {
    return std::unexpected(server.error());
  }
  fRemote = std::move(*server);
  return fRemote->path();
}

void BApplication::DisableRemoteControl() { fRemote.reset(); }

std::filesystem::path BApplication::RemoteControlPath() const {
  return fRemote != nullptr ? fRemote->path() : std::filesystem::path();
}

std::expected<void, Error> BApplication::StartRecording(
    const std::filesystem::path& file) {
  remote::RecordingStart start;
  start.signature = fSignature;
  if (const auto look = look::LookRegistry::default_look()) {
    start.look = std::string(look->info().id);
  }
  start.languages = locale::LocaleRoster::get_default()->preferred_languages();
  for (const detail::WindowEntry& window : detail::WindowEntries()) {
    start.windows.push_back({window.title});
  }
  if (auto started = remote::details::start_recorder(file, start);
      !started.has_value()) {
    return started;
  }
  fRecording = true;
  return {};
}

std::expected<void, Error> BApplication::StopRecording() {
  if (!fRecording) {
    return {};
  }
  fRecording = false;
  return remote::details::stop_recorder();
}

bool BApplication::IsRecording() const { return fRecording; }

}  // namespace ngui
