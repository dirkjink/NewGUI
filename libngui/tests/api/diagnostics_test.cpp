// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The library's messages about errors that no function can return
// (set_diagnostic_handler()), and the ones a window that cannot be drawn gives.

#include "support/application_runner.hpp"
#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/diagnostics.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Hears the diagnostics while it lives; stderr again afterwards.
class HeardDiagnostics {
 public:
  HeardDiagnostics() {
    set_diagnostic_handler([this](std::string_view message) {
      const std::scoped_lock lock(lock_);
      messages_.emplace_back(message);
    });
  }

  ~HeardDiagnostics() { set_diagnostic_handler({}); }

  HeardDiagnostics(const HeardDiagnostics&) = delete;
  HeardDiagnostics& operator=(const HeardDiagnostics&) = delete;
  HeardDiagnostics(HeardDiagnostics&&) = delete;
  HeardDiagnostics& operator=(HeardDiagnostics&&) = delete;

  std::vector<std::string> messages() const {
    const std::scoped_lock lock(lock_);
    return messages_;
  }

 private:
  mutable std::mutex lock_;
  std::vector<std::string> messages_;
};

// Makes an application that finds an unknown look in its environment, which
// it reports each time.
void start_with_unknown_look() {
  const ScopedEnvironment look("NGUI_CONTROL_LOOK", "no-such-look");
  const Application app("application/x-vnd.ngui-diagnostics-test");
}

TEST(DiagnosticsTest, AHandlerHearsWhatElseGoesToStderr) {
  // What is tested: An application started with an unknown look in
  //   NGUI_CONTROL_LOOK, with a diagnostic handler and, after an empty one
  //   was set, without.
  // Success criteria: The handler hears one message that names the look,
  //   without "ngui: " and without a line break, and stderr stays empty.
  //   Without a handler the same text is a line on stderr after "ngui: ",
  //   and the handler hears nothing more.
  // Why it matters: A program without a console, as most are on Windows,
  //   lost these messages; now it can write them to its log.
  //
  // Given
  std::vector<std::string> heard;
  std::string while_heard;
  {
    const HeardDiagnostics diagnostics;

    // When
    testing::internal::CaptureStderr();
    start_with_unknown_look();
    while_heard = testing::internal::GetCapturedStderr();
    heard = diagnostics.messages();
  }
  testing::internal::CaptureStderr();
  start_with_unknown_look();
  const std::string afterwards = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_EQ(while_heard, "");
  ASSERT_EQ(heard.size(), 1U);
  EXPECT_NE(heard.front().find("no-such-look"), std::string::npos);
  EXPECT_FALSE(heard.front().starts_with("ngui: "));
  EXPECT_FALSE(heard.front().ends_with('\n'));
  EXPECT_EQ(afterwards, "ngui: " + heard.front() + "\n");
}

TEST(DiagnosticsTest, AHandlerMaySetAnother) {
  // What is tested: A diagnostic handler that sets an empty handler when it
  //   is called; two applications that each report an unknown look.
  // Success criteria: The handler hears the first message only and returns;
  //   the second goes to stderr.
  // Why it matters: The handler is the application's code: called under the
  //   library's lock, this one would wait for itself forever.
  //
  // Given
  int heard = 0;
  set_diagnostic_handler([&heard](std::string_view /*message*/) {
    heard++;
    set_diagnostic_handler({});
  });

  // When
  start_with_unknown_look();
  testing::internal::CaptureStderr();
  start_with_unknown_look();
  const std::string second = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_EQ(heard, 1);
  EXPECT_NE(second, "");
}

// A backend that has no surface for a window.
class NoSurfaceBackend : public PixelBackend {
 public:
  [[nodiscard]] gfx::extension::SurfaceRef create_window_surface(
      const gfx::extension::NativeWindow& /*window*/,
      gfx::extension::SurfaceKind /*kind*/) override {
    return nullptr;
  }
};

// A backend that answers each font with \a code.
class FontRefusingBackend : public PixelBackend {
 public:
  explicit FontRefusingBackend(ErrorCode code) : code_(code) {}

  [[nodiscard]] std::expected<void, Error> add_font(
      gfx::FontId /*font*/, std::span<const std::byte> /*font_file*/,
      std::uint32_t /*face_index*/ = 0) override {
    return failure(code_, "not this font");
  }

 private:
  ErrorCode code_;
};

// A text system with one font for the backend.
class OneFontTextSystem : public FixedTextSystem {
 public:
  [[nodiscard]] std::vector<text::FontFile> fonts() const override {
    std::vector<text::FontFile> files(1);
    files.front().id = 1;
    return files;
  }
};

// What a window "Drawn" of a headless application reports while it draws
// two frames with \a backend, or with the preferred one if it is nullptr.
std::vector<std::string> messages_of_two_frames(
    std::unique_ptr<gfx::extension::Backend> backend) {
  const TestEnvironment environment;
  OneFontTextSystem text;
  text::TextSystem::set_default(&text);
  const HeardDiagnostics diagnostics;
  {
    Application app("application/x-vnd.ngui-diagnostics-test");
    EXPECT_TRUE(app.use_platform(std::make_unique<platform::HeadlessPlatform>())
                    .has_value());
    Driver driver(app);
    auto window = std::make_unique<Window>(gfx::Rect{10, 10, 110, 60}, "Drawn",
                                           WindowLook::titled);
    if (backend != nullptr) {
      EXPECT_TRUE(window->use_backend(std::move(backend)).has_value());
    }
    window->add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "content"));
    window->show();
    const Messenger messenger = *Looper::run(std::move(window));
    EXPECT_TRUE(driver.wait_for_idle().has_value());
    EXPECT_TRUE(driver.window("Drawn")
                    .find("content")
                    .run([](View& view) { view.invalidate(); })
                    .has_value());
    EXPECT_TRUE(driver.wait_for_idle().has_value());
    (void)messenger.send_message(msg_quit_requested);
    EXPECT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
  }
  text::TextSystem::set_default(nullptr);
  return diagnostics.messages();
}

TEST(DiagnosticsTest, AWindowThatCannotBeDrawnSaysWhyOnce) {
  // What is tested: A shown window that draws two frames: with NGUI_BACKEND
  //   naming no backend, with a backend that makes no surface, with one that
  //   cannot read the font, and with one that draws no text
  //   (not_supported).
  // Success criteria: One message each for the first three, although two
  //   frames failed: it names the window and the reason. The last reports
  //   nothing.
  // Why it matters: The window stayed empty and nothing said why; a mistyped
  //   NGUI_BACKEND could not be told from a defect. A message with every
  //   frame would bury the others.
  //
  // Given
  using Messages = std::vector<std::string>;

  // When
  Messages no_backend;
  {
    const ScopedEnvironment name("NGUI_BACKEND", "no-such-backend");
    no_backend = messages_of_two_frames(nullptr);
  }
  const Messages no_surface =
      messages_of_two_frames(std::make_unique<NoSurfaceBackend>());
  const Messages no_font = messages_of_two_frames(
      std::make_unique<FontRefusingBackend>(ErrorCode::bad_data));
  const Messages no_text = messages_of_two_frames(
      std::make_unique<FontRefusingBackend>(ErrorCode::not_supported));

  // Then
  ASSERT_EQ(no_backend.size(), 1U);
  EXPECT_TRUE(
      no_backend.front().starts_with("window \"Drawn\": no drawing backend: "));
  EXPECT_NE(no_backend.front().find("no-such-backend"), std::string::npos);
  EXPECT_EQ(no_surface, Messages{"window \"Drawn\": the backend made no "
                                 "surface to draw into"});
  EXPECT_EQ(no_font, Messages{"window \"Drawn\": a font cannot be drawn: not "
                              "this font"});
  EXPECT_EQ(no_text, Messages{});
}

// A window of the platform that shows no frame, for the reason \a code.
class NotShowingWindow : public FakeWindow {
 public:
  NotShowingWindow(const platform::extension::WindowSpec& spec, ErrorCode code)
      : FakeWindow(spec, 1), code_(code) {}

  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override {
    (void)FakeWindow::present(pixels, dirty);
    return failure(code_, "the display is gone");
  }

 private:
  ErrorCode code_;
};

class NotShowingPlatform : public FakePlatform {
 public:
  explicit NotShowingPlatform(ErrorCode code) : code_(code) {}

  std::expected<std::unique_ptr<platform::extension::PlatformWindow>, Error>
  create_platform_window(const platform::extension::WindowSpec& spec) override {
    auto made = std::make_unique<NotShowingWindow>(spec, code_);
    const std::scoped_lock lock(lock_);
    window_ = made.get();
    return made;
  }

  // The window made last; it belongs to its Window.
  FakeWindow* window() {
    const std::scoped_lock lock(lock_);
    return window_;
  }

 private:
  ErrorCode code_;
  std::mutex lock_;
  FakeWindow* window_ = nullptr;
};

constexpr std::uint32_t draw_again = 0x6167616e;  // "agan"

class RedrawnWindow : public Window {
 public:
  using Window::Window;

  void message_received(Message* message) override {
    if (message->what == draw_again) {
      child_at(0)->invalidate();
      return;
    }
    Window::message_received(message);
  }
};

// What a window reports whose platform refuses two frames with \a code.
std::vector<std::string> messages_of_refused_frames(ErrorCode code) {
  const HeardDiagnostics diagnostics;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  {
    Application app("application/x-vnd.ngui-diagnostics-test");
    app.set_pulse_rate(Clock::Time::zero());
    auto owned = std::make_unique<NotShowingPlatform>(code);
    NotShowingPlatform* const platform = owned.get();
    EXPECT_TRUE(app.use_platform(std::move(owned)).has_value());
    ApplicationRunner runner(app);
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    auto window =
        std::make_unique<RedrawnWindow>(gfx::Rect{0, 0, 100, 50}, "Refused");
    EXPECT_TRUE(
        window->use_backend(std::make_unique<PixelBackend>()).has_value());
    window->add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "content"));
    window->show();
    const Messenger messenger = *Looper::run(std::move(window));
    EXPECT_TRUE(platform->window()->wait_for_presents(1));
    EXPECT_TRUE(messenger.send_message(draw_again).has_value());
    EXPECT_TRUE(platform->window()->wait_for_presents(2));
    (void)messenger.send_message(msg_quit_requested);
    EXPECT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
    runner.finish();
  }
  text::TextSystem::set_default(nullptr);
  return diagnostics.messages();
}

TEST(DiagnosticsTest, AFrameThatCannotBeShownIsReportedOnce) {
  // What is tested: A window whose platform window refuses two frames
  //   (present()), with io_error and with not_found.
  // Success criteria: One message for io_error with the window's title and
  //   the platform's reason; none for not_found.
  // Why it matters: The platform's error was dropped. not_found says that
  //   the window was closed meanwhile, which happens to correct programs.
  //
  // Given / When
  const std::vector<std::string> refused =
      messages_of_refused_frames(ErrorCode::io_error);
  const std::vector<std::string> closed =
      messages_of_refused_frames(ErrorCode::not_found);

  // Then
  EXPECT_EQ(refused,
            std::vector<std::string>{"window \"Refused\": a frame cannot be "
                                     "shown: the display is gone"});
  EXPECT_EQ(closed, std::vector<std::string>{});
}

}  // namespace
