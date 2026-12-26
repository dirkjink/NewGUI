// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// ngui-showcase: NewGUI's functions, one topic per window. The overview
// opens the others; every window has the menus "Look" and "Colors", which
// switch the look (built in or loaded as a plugin) and the light or dark
// colors of the whole application independently of each other, and beside
// its topic a monitor of the messages its looper dispatches.
//
// Each window is a looper with a thread of its own (Looper::run()); the
// application reaches them only through messengers (Application::windows()),
// as NewGUI asks between windows (CONVENTION.md, N2.4).

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/locale/locale_roster.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/remote/install.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <cstdio>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#ifdef NGUI_SHOWCASE_WITH_SKIA
#  include <libngui/gfx/skia_backend.hpp>
#endif
#ifdef NGUI_SHOWCASE_WITH_BLEND2D
#  include <libngui/gfx/blend2d_backend.hpp>
#endif
#ifdef NGUI_SHOWCASE_WITH_SDL3
#  include <libngui/platform/sdl_platform.hpp>
#  include <libngui/platform/sdl_sound_player.hpp>
#endif

#include <ngui_showcase/commands.hpp>
#include <ngui_showcase/showcase_window.hpp>

namespace ngui_showcase_app {

namespace {

using namespace ngui;

// Where the window of \a topic opens: the overview first, the others
// cascading beside it.
gfx::Rect topic_frame(Topic topic) {
  if (topic == Topic::overview) {
    return {40, 40, 40 + 1000, 40 + 620};
  }
  const auto step = static_cast<float>(topic) * 28.0F;
  const float left = 120 + step;
  const float top = 70 + step;
  return {left, top, left + 1120, top + 680};
}

class ShowcaseApp : public Application {
 public:
  ShowcaseApp(int argc, char** argv)
      : Application("application/x-vnd.ngui-showcase", argc, argv) {}

  void ready_to_run() override { open(Topic::overview); }

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_open_topic:
        open(static_cast<Topic>(message->get_int32("topic", 0)));
        return;
      case msg_plugin_loaded:
        // every window makes its menu "Look" anew
        for (const Messenger& window : windows()) {
          (void)window.send_message(msg_looks_registered);
        }
        return;
      case msg_colors_chosen:
        // every window marks the color settings anew
        for (const Messenger& window : windows()) {
          (void)window.send_message(msg_mark_colors);
        }
        return;
      case msg_toggle_sounds:
        sound::set_enabled(!sound::is_enabled());
        for (const Messenger& window : windows()) {
          (void)window.send_message(msg_mark_sounds);
        }
        return;
      case msg_app_status:
        reply_status(*message);
        return;
      case msg_notification_clicked:
        // a click reaches the application; the window that sent it hears it
        if (const auto found = open_.find(Topic::messaging);
            found != open_.end()) {
          (void)found->second.send_message(*message);
        }
        return;
      default:
        Application::message_received(message);
    }
  }

 private:
  // Opens the window of \a topic, or brings it to the front if it is open.
  void open(Topic topic) {
    if (const auto found = open_.find(topic);
        found != open_.end() && found->second.is_valid()) {
      (void)found->second.send_message(msg_activate);
      return;
    }
    auto window = make_topic_window(topic, topic_frame(topic));
    window->show();
    if (auto running = Looper::run(std::move(window)); running.has_value()) {
      open_[topic] = *running;
    } else {
      std::fputs(std::format("{}\n", running.error().message).c_str(), stderr);
    }
  }

  // The answer to a synchronous question of a window: how many windows are
  // open and which looks are registered.
  static void reply_status(Message& question) {
    Message reply(msg_reply);
    (void)reply.add_int32("windows", count_windows());
    std::string looks;
    for (const std::string& id : look::LookRegistry::get_default().ids()) {
      looks += (looks.empty() ? "" : ", ") + id;
    }
    (void)reply.add_string("looks", looks);
    (void)question.send_reply(reply);
  }

  std::map<Topic, Messenger> open_;
};

// The directory of the program, from its first argument, as an absolute
// path: the icons lie beside the program.
std::filesystem::path program_directory(int argc, char* const* argv) {
  if (argc < 1) {
    return {};
  }
  const std::string executable(*argv);
  const std::filesystem::path directory =
      std::filesystem::path(std::u8string(executable.begin(), executable.end()))
          .parent_path();
  std::error_code error;
  const std::filesystem::path absolute =
      std::filesystem::absolute(directory, error);
  return error ? directory : absolute.lexically_normal();
}

int run(int argc, char** argv) {
#ifdef NGUI_SHOWCASE_WITH_SKIA
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
#endif
#ifdef NGUI_SHOWCASE_WITH_BLEND2D
  // NGUI_BACKEND=blend2d chooses it where both are there
  (void)gfx::Blend2DBackend::add_to_registry(
      gfx::BackendRegistry::get_default());
#endif
  // The text system of all windows, alive until the end of run(): the bundled
  // fonts, with the system's for what they lack.
  auto fonts = text::FontTextSystem::create(text::system_font_source());
  if (!fonts.has_value()) {
    std::fputs(std::format("{}\n", fonts.error().message).c_str(), stderr);
    return 1;
  }
  text::TextSystem::set_default(fonts->get());
  // locale/<language>/LC_MESSAGES/ngui-showcase.mo beside the program
  (void)locale::LocaleRoster::get_default().load_catalog("ngui-showcase");
  // Haiku's icons, drawn by lunasvg; those NewGUI does not build in from
  // icons/haiku beside the program
  const svg::LunaSvgRenderer icons;
  gfx::VectorIconRenderer::set_default(&icons);
  const std::filesystem::path directory = program_directory(argc, argv);
  gfx::IconUtils::set_system_icon_directory(directory / "icons" / "haiku");
#ifdef NGUI_SHOWCASE_WITH_SDL3
  // SDL3, or the platform NGUI_PLATFORM names (headless for tests)
  (void)platform::SdlPlatform::add_to_registry(
      platform::PlatformRegistry::get_default());
#endif
  // Remote control and recording, where the user asks for them
  // (NGUI_REMOTE_CONTROL, NGUI_RECORD): ngui-hey reaches the views by the
  // names of the .ngui files
  remote::install();
  ShowcaseApp app(argc, argv);
  if (auto used = app.use_platform(std::string_view()); !used.has_value()) {
    std::fputs(std::format("{}\n", used.error().message).c_str(), stderr);
    return 1;
  }
#ifdef NGUI_SHOWCASE_WITH_SDL3
  // The sounds of alerts and commands (ADR-163), on from the start; the menu
  // item "Sounds" switches them off. Not on a platform
  // without windows.
  std::optional<platform::SdlSoundPlayer> sounds;
  if (app.platform()->name() == "sdl3") {
    sound::Player::set_default(&sounds.emplace());
  }
#endif
  const int result = app.run();
  gfx::VectorIconRenderer::set_default(nullptr);
  text::TextSystem::set_default(nullptr);
  return result;
}

}  // namespace

}  // namespace ngui_showcase_app

int main(int argc, char** argv) { return ngui_showcase_app::run(argc, argv); }
