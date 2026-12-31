// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The settings an application takes from the environment, its default
// hooks, files dropped on it and the defaults of a platform that implements
// only what it must.

#include "support/recording_looper.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

constexpr std::uint32_t msg_stop_app = four_char_code("QUIT");
constexpr std::uint32_t msg_marker = four_char_code("MARK");

// An application that records the paths dropped on it.
class DropApp : public Application {
 public:
  explicit DropApp(std::shared_ptr<LooperRecord> record)
      : Application("application/x-vnd.ngui-drop-test"),
        record_(std::move(record)) {}

  void refs_received(Message* message) override {
    std::string joined;
    for (const std::string& path :
         message->find_strings("paths").value_or(std::vector<std::string>{})) {
      joined += path + ",";
    }
    record_->add("refs:" + joined);
  }

  void message_received(Message* message) override {
    if (message->what == msg_marker) {
      record_->add("marker");
      return;
    }
    if (message->what == msg_stop_app) {
      record_->add("stop");
      quit();
      return;
    }
    Application::message_received(message);
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A message \a what with the string "path" \a path, if not empty.
Message drop_message(std::uint32_t what, std::string_view path = {}) {
  Message message(what);
  if (!path.empty()) {
    (void)message.add_string("path", path);
  }
  return message;
}

TEST(ApplicationSettingsTest, TheEnvironmentChoosesFramesColorsAndBlending) {
  // What is tested: Applications made with NGUI_WINDOW_FRAMES (look,
  // look:haiku, "look:", system, unknown), NGUI_COLOR_SCHEME (light, dark,
  // system, unknown), NGUI_DARK_COLORS (inverted, unknown, designed),
  // NGUI_ACCENT_COLOR=system, NGUI_SYSTEM_FONTS (on, off, unknown, look),
  // NGUI_BLENDING (linear, encoded, unknown) and
  // NGUI_COMMAND_KEY (alt, unknown); window_frames(), window_frames_look(),
  // color_scheme(), dark_colors(), accent_color(), blending() and command_key()
  // after each. Success criteria: Each known value sets its setting,
  // "look:<id>" also the frame look; "look:" without an id and unknown values
  // leave the setting as it was. Values differ only in case are the same
  // ("Dark", "LOOK:flat", "Linear"; API consistency analysis
  // 2026-12-16T15-02-14, finding 76). Why it matters: These variables let a
  // user choose the frames, colors, blending and the Command key of any NewGUI
  // program without a change to it (specifications 18.9, 24.1); a typo must not
  // change anything.
  //
  // Given
  const auto with = [](const char* name, const char* value) {
    const ScopedEnvironment variable(name, value);
    const Application app("application/x-vnd.ngui-settings-test");
  };
  Application::set_window_frames(WindowFrames::system);
  Application::set_color_scheme(ColorScheme::system);
  Application::set_accent_color(AccentColor::look);
  Application::set_blending(gfx::extension::Blending::encoded);
  Application::set_command_key(CommandKey::control);

  // When / Then: the frames
  with("NGUI_WINDOW_FRAMES", "look");
  EXPECT_EQ(Application::window_frames(), WindowFrames::look);
  with("NGUI_WINDOW_FRAMES", "system");
  EXPECT_EQ(Application::window_frames(), WindowFrames::system);
  with("NGUI_WINDOW_FRAMES", "look:");
  EXPECT_EQ(Application::window_frames(), WindowFrames::system);
  with("NGUI_WINDOW_FRAMES", "look:haiku");
  EXPECT_EQ(Application::window_frames(), WindowFrames::look);
  EXPECT_EQ(Application::window_frames_look(), "haiku");
  with("NGUI_WINDOW_FRAMES", "sideways");
  EXPECT_EQ(Application::window_frames(), WindowFrames::look);
  with("NGUI_WINDOW_FRAMES", "System");
  EXPECT_EQ(Application::window_frames(), WindowFrames::system);
  with("NGUI_WINDOW_FRAMES", "LOOK:flat");
  EXPECT_EQ(Application::window_frames(), WindowFrames::look);
  EXPECT_EQ(Application::window_frames_look(), "flat");

  // When / Then: the colors
  with("NGUI_COLOR_SCHEME", "dark");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::dark);
  with("NGUI_COLOR_SCHEME", "light");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::light);
  with("NGUI_COLOR_SCHEME", "purple");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::light);
  with("NGUI_COLOR_SCHEME", "system");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::system);
  with("NGUI_COLOR_SCHEME", "Dark");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::dark);
  with("NGUI_COLOR_SCHEME", "SYSTEM");
  EXPECT_EQ(Application::color_scheme(), ColorScheme::system);
  with("NGUI_DARK_COLORS", "Inverted");
  EXPECT_EQ(Application::dark_colors(), DarkColors::inverted);
  with("NGUI_DARK_COLORS", "negative");
  EXPECT_EQ(Application::dark_colors(), DarkColors::inverted);
  with("NGUI_DARK_COLORS", "designed");
  EXPECT_EQ(Application::dark_colors(), DarkColors::designed);
  with("NGUI_ACCENT_COLOR", "system");
  EXPECT_EQ(Application::accent_color(), AccentColor::system);

  // When / Then: the fonts
  with("NGUI_SYSTEM_FONTS", "On");
  EXPECT_EQ(Application::system_fonts(), SystemFonts::on);
  with("NGUI_SYSTEM_FONTS", "off");
  EXPECT_EQ(Application::system_fonts(), SystemFonts::off);
  with("NGUI_SYSTEM_FONTS", "maybe");
  EXPECT_EQ(Application::system_fonts(), SystemFonts::off);
  with("NGUI_SYSTEM_FONTS", "look");
  EXPECT_EQ(Application::system_fonts(), SystemFonts::look);

  // When / Then: the blending
  with("NGUI_BLENDING", "linear");
  EXPECT_EQ(Application::blending(), gfx::extension::Blending::linear);
  with("NGUI_BLENDING", "gamma");
  EXPECT_EQ(Application::blending(), gfx::extension::Blending::linear);
  with("NGUI_BLENDING", "encoded");
  EXPECT_EQ(Application::blending(), gfx::extension::Blending::encoded);
  with("NGUI_BLENDING", "Linear");
  EXPECT_EQ(Application::blending(), gfx::extension::Blending::linear);
  with("NGUI_BLENDING", "encoded");

  // When / Then: the Command key
  with("NGUI_COMMAND_KEY", "alt");
  EXPECT_EQ(Application::command_key(), CommandKey::alt);
  with("NGUI_COMMAND_KEY", "meta");
  EXPECT_EQ(Application::command_key(), CommandKey::alt);
  with("NGUI_COMMAND_KEY", "Ctrl");
  EXPECT_EQ(Application::command_key(), CommandKey::control);

  Application::set_window_frames(WindowFrames::system, "");
  Application::set_color_scheme(ColorScheme::system);
  Application::set_accent_color(AccentColor::system);
}

TEST(ApplicationSettingsTest, TheInterfacesScaleStaysInItsLimits) {
  // What is tested: Applications made with NGUI_UI_SCALE of 1.25, "large",
  // 9, 0.1, "1,5", an empty value and 2; then set_ui_scale() of 100, 0, -1,
  // NaN, infinity and 1; ui_scale() after each.
  // Success criteria: 1.25 and 2 are taken; text, values out of 0.5 to 4 and
  // the empty value leave the scale as it was. set_ui_scale() limits 100 to
  // 4 and 0 and -1 to 0.5; NaN and infinity change nothing.
  // Why it matters: A typo in the variable, or a program that counts the
  // scale down step by step, must not leave an interface too small or too
  // large to get back from (ADR-165, ADR-138).
  //
  // Given
  const auto with = [](const char* value) {
    const ScopedEnvironment variable("NGUI_UI_SCALE", value);
    const Application app("application/x-vnd.ngui-settings-test");
    return Application::ui_scale();
  };
  const auto set = [](float scale) {
    Application::set_ui_scale(scale);
    return Application::ui_scale();
  };
  Application::set_ui_scale(1);

  // When / Then: the environment
  EXPECT_EQ(with("1.25"), 1.25F);
  EXPECT_EQ(with("large"), 1.25F);
  EXPECT_EQ(with("9"), 1.25F);
  EXPECT_EQ(with("0.1"), 1.25F);
  EXPECT_EQ(with("1,5"), 1.25F);
  EXPECT_EQ(with(""), 1.25F);
  EXPECT_EQ(with("2"), 2.0F);

  // When / Then: the program
  EXPECT_EQ(set(100), Application::max_ui_scale);
  EXPECT_EQ(set(std::numeric_limits<float>::quiet_NaN()),
            Application::max_ui_scale);
  EXPECT_EQ(set(std::numeric_limits<float>::infinity()),
            Application::max_ui_scale);
  EXPECT_EQ(set(0), Application::min_ui_scale);
  EXPECT_EQ(set(-1), Application::min_ui_scale);
  EXPECT_EQ(set(1), 1.0F);
}

TEST(ApplicationSettingsTest, DroppedFilesArriveAsOneRefsReceived) {
  // What is tested: An application without windows gets a drop: begin,
  // two files, an item without a path, complete; then an empty drop (begin
  // and complete only); then msg_about_requested and msg_argv_received,
  // which it does not override.
  // Success criteria: refs_received() gets one message with the two paths
  // in order; the empty drop sends nothing; the default hooks ignore their
  // messages, and the application goes on to answer the next message.
  // Why it matters: macOS gives an application files to open (the Finder,
  // the Dock icon) without a window; Haiku's applications get them as
  // B_REFS_RECEIVED, and a program ported from Haiku expects that.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  DropApp app(record);
  app.set_pulse_rate(Clock::Time::zero());
  std::thread runner([&app] { (void)app.run(); });
  const Messenger target = app_messenger();
  Message argv(msg_argv_received);
  (void)argv.add_string("argv", "--late");

  // When
  for (const Message& message :
       {drop_message(msg_drop_begin), drop_message(msg_drop_file, "/tmp/a"),
        drop_message(msg_drop_file, "/tmp/b"), drop_message(msg_drop_file),
        drop_message(msg_drop_complete)}) {
    ASSERT_TRUE(target.send_message(message).has_value());
  }
  ASSERT_TRUE(record->wait_for_entry("refs:/tmp/a,/tmp/b,", 1));
  // a refs_received() of the empty drop would come before the marker's
  // entry is followed by "stop"
  for (const Message& message :
       {drop_message(msg_drop_begin), drop_message(msg_drop_complete),
        Message(msg_about_requested), argv, Message(msg_marker)}) {
    ASSERT_TRUE(target.send_message(message).has_value());
  }
  ASSERT_TRUE(record->wait_for_entry("marker", 1));
  ASSERT_TRUE(target.send_message(msg_stop_app).has_value());
  ASSERT_TRUE(record->wait_for_entry("stop", 1));
  runner.join();

  // Then
  EXPECT_EQ(
      record->all_received(),
      (std::vector<std::string>{"refs:/tmp/a,/tmp/b,", "marker", "stop"}));
}

// An application that records its arguments, the marker and the end.
class ArgumentsApp : public Application {
 public:
  ArgumentsApp(std::shared_ptr<LooperRecord> record, int argc, char** argv)
      : Application("application/x-vnd.ngui-arguments-test", argc, argv),
        record_(std::move(record)) {}

  void argv_received(std::span<const std::string> arguments) override {
    std::string joined;
    for (const std::string& argument : arguments) {
      joined += argument + ",";
    }
    record_->add("argv:" + joined);
  }

  void message_received(Message* message) override {
    if (message->what == msg_marker) {
      record_->add("marker");
      return;
    }
    if (message->what == msg_stop_app) {
      record_->add("stop");
      quit();
      return;
    }
    Application::message_received(message);
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

TEST(ApplicationSettingsTest, ArgumentsArriveAndMetadataWaitsForTheStart) {
  // What is tested: An application made with argc 1; then one made with
  // the arguments "prog", nullptr and "file.txt" that runs: its metadata
  // set before and while it runs; msg_refs_received, which it does not
  // override, sent while it runs.
  // Success criteria: The first gets no arguments; the second gets
  // "file.txt" alone in argv_received(), the program's name and the null
  // argument left out; the metadata is taken before the start and refused
  // with invalid_argument while it runs, keeping the first; the default
  // refs_received() ignores its message and the application goes on.
  // Why it matters: main() passes its arguments as it got them; the
  // window system reads the metadata when the application starts, so a
  // change later would never show.
  //
  // Given
  {
    std::string name = "prog";
    std::array<char*, 2> just_the_name = {name.data(), nullptr};
    const Application alone("application/x-vnd.ngui-arguments-test", 1,
                            just_the_name.data());
    EXPECT_TRUE(alone.init_check().has_value());
  }
  const auto record = std::make_shared<LooperRecord>();
  std::string name = "prog";
  std::string file = "file.txt";
  std::array<char*, 4> argv = {name.data(), nullptr, file.data(), nullptr};
  ArgumentsApp app(record, 3, argv.data());
  const auto before =
      app.set_app_metadata("Arguments", "1.0", "org.example.Arguments");
  app.set_pulse_rate(Clock::Time::zero());
  std::thread runner([&app] { (void)app.run(); });
  const Messenger target = app_messenger();
  // run() posts the arguments; messages sent before it could come first
  ASSERT_TRUE(record->wait_for_entry("argv:file.txt,", 1));
  ASSERT_TRUE(target.send_message(msg_refs_received).has_value());
  ASSERT_TRUE(target.send_message(msg_marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("marker", 1));

  // When
  const auto running = app.set_app_metadata("Later", "2.0", {});
  ASSERT_TRUE(target.send_message(msg_stop_app).has_value());
  ASSERT_TRUE(record->wait_for_entry("stop", 1));
  runner.join();

  // Then
  EXPECT_TRUE(before.has_value());
  ASSERT_FALSE(running.has_value());
  EXPECT_EQ(running.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(app.app_metadata().name, "Arguments");
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"argv:file.txt,", "marker", "stop"}));
}

// A platform window and a platform with only what they must implement.
class MinimalWindow : public platform::extension::PlatformWindow {
 public:
  void set_title(std::string_view /*title*/) override {}
  void show() override {}
  void hide() override {}
  void move_to(gfx::Point /*where*/) override {}
  void resize_to(gfx::Size /*size*/) override {}
  void set_size_limits(gfx::Size /*min*/, gfx::Size /*max*/) override {}
  [[nodiscard]] gfx::Rect frame() const override { return {0, 0, 10, 10}; }
  [[nodiscard]] float scale() const override { return 1; }
  [[nodiscard]] gfx::extension::NativeWindow native() const override {
    return {};
  }
  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& /*pixels*/,
      std::span<const gfx::IntRect> /*dirty*/) override {
    return {};
  }
};

class MinimalPlatform : public platform::extension::Platform {
 public:
  [[nodiscard]] std::string_view name() const override { return "minimal"; }
  std::expected<std::unique_ptr<platform::extension::PlatformWindow>, Error>
  create_platform_window(
      const platform::extension::WindowSpec& /*spec*/) override {
    return std::make_unique<MinimalWindow>();
  }
  [[nodiscard]] std::vector<platform::extension::DisplayInfo> displays()
      const override {
    return {};
  }
  void process_events() override {}
  void wait_for_events() override {}
  void wake() override {}
};

TEST(ApplicationSettingsTest, APlatformGetsHarmlessDefaults) {
  // What is tested: The default implementations of PlatformWindow and
  // Platform, called on a platform that overrides only the required
  // methods: activate(), set_always_on_top(), set_decorated(), minimize(),
  // send_behind(), clear_composition(), present_list(),
  // read_shown_frame(), can_drag_to_system(), start_system_drag(),
  // set_system_menu_bar(), set_frame_layout(), set_materials(),
  // update_accessibility(), has_materials(), set_cursor(),
  // set_cursor_visible(), show_file_dialog(), show_notification(),
  // set_clipboard() and clipboard().
  // Success criteria: What may be ignored is ignored; what answers says
  // "no" (false, nullopt) and what has to do something returns
  // not_supported, without calling the file dialog's callback.
  // Why it matters: A platform for a new window system starts with the
  // required methods only (specification 10); NewGUI must run on it and
  // learn from the defaults what it cannot do, instead of failing.
  //
  // Given
  MinimalPlatform platform;
  MinimalWindow window;
  MinimalWindow other;
  bool answered = false;

  // When
  window.activate();
  window.set_always_on_top(true);
  window.set_decorated(false);
  window.minimize(true);
  window.clear_composition();
  window.set_system_menu_bar({});
  window.set_frame_layout({});
  window.set_materials({});
  window.update_accessibility(accessibility::AccessibleTree{});
  platform.set_cursor({});
  platform.set_cursor_visible(false);
  const auto behind = window.send_behind(&other);
  const auto list = window.present_list(nullptr, gfx::Color{0, 0, 0, 1});
  const auto shown = window.read_shown_frame();
  const auto drag = window.start_system_drag({});
  const auto dialog = platform.show_file_dialog(
      {}, [&answered](const platform::extension::FileDialogResult&) {
        answered = true;
      });
  const auto notification = platform.show_notification({});
  const auto copied = platform.set_clipboard({});
  const auto pasted = platform.clipboard();

  // Then
  EXPECT_EQ(behind.error().code, ErrorCode::not_supported);
  EXPECT_EQ(list.error().code, ErrorCode::not_supported);
  EXPECT_EQ(shown.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(window.can_drag_to_system());
  EXPECT_EQ(drag.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(window.has_system_menu_bar());
  EXPECT_FALSE(window.outer_frame().has_value());
  EXPECT_FALSE(platform.has_materials());
  EXPECT_FALSE(platform.has_transparent_windows());
  EXPECT_EQ(dialog.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(answered);
  EXPECT_EQ(notification.error().code, ErrorCode::not_supported);
  EXPECT_EQ(copied.error().code, ErrorCode::not_supported);
  EXPECT_EQ(pasted.error().code, ErrorCode::not_supported);
}

}  // namespace
