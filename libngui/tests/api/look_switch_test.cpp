/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <expected>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Makes "be" current again at the end of a test, whatever happened.
class BackToBe {
 public:
  BackToBe() = default;

  ~BackToBe() { (void)look::LookRegistry::get_default().set_current("be"); }

  BackToBe(const BackToBe&) = delete;
  BackToBe& operator=(const BackToBe&) = delete;
  BackToBe(BackToBe&&) = delete;
  BackToBe& operator=(BackToBe&&) = delete;
};

// A window of 120 × 60 with a button "ok", on the pixel backend; its
// backend in \a backend, if given, to count the frames it renders.
Messenger open_window(std::string_view title,
                      PixelBackend** backend = nullptr) {
  auto window = std::make_unique<Window>(gfx::Rect{0, 0, 120, 60}, title,
                                         WindowLook::titled);
  auto pixels = std::make_unique<PixelBackend>();
  if (backend != nullptr) {
    *backend = pixels.get();
  }
  (void)window->use_backend(std::move(pixels));
  window->add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 10, 90, 35},
                                                      "ok", "OK", nullptr));
  window->show();
  return *Looper::run(std::move(window));
}

// The id of the look \a window draws with now.
std::string look_of(const WindowRef& window) {
  std::string id;
  (void)window.find("ok").run(
      [&](View& view) { id = std::string(view.window()->look().info().id); });
  return id;
}

// set_control_look(\a id) on \a window's thread.
std::expected<void, Error> set_own_look(const WindowRef& window,
                                        std::string_view id) {
  std::expected<void, Error> result;
  (void)window.find("ok").run(
      [&](View& view) { result = view.window()->set_control_look(id); });
  return result;
}

void close(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(LookSwitchTest, TheLookChangesInRunningWindows) {
  // What is tested: Two running windows A and B while the current look
  // changes from "be" to "haiku" and back, and while A has a look of its
  // own (set_control_look("be"), then "" again, then an unknown id).
  // Success criteria: After SetCurrent("haiku") both windows draw with
  // "haiku" and B has drawn a new frame. A's own look "be"
  // stays through SetCurrent("be") and SetCurrent("haiku") while B
  // follows; set_control_look("") makes A follow again. An unknown id is
  // not_found and changes nothing.
  // Why it matters: Haiku cannot change its look at run time; the toolkit
  // does it by message (LOOK_CHANGED, 18.5), and a window of its own look
  // is a live preview in a settings dialog.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const BackToBe back_to_be;
  Application app("application/x-vnd.ngui-look-switch-test");
  Driver driver(app);
  const Messenger window_a = open_window("A");
  PixelBackend* backend_b = nullptr;
  const Messenger window_b = open_window("B", &backend_b);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef a = driver.window("A");
  const WindowRef b = driver.window("B");
  const int be_renders = backend_b->renders;

  // When
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("haiku").has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string both_a = look_of(a);
  const std::string both_b = look_of(b);
  const int haiku_renders = backend_b->renders;

  const auto own = set_own_look(a, "be");
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  ASSERT_TRUE(
      look::LookRegistry::get_default().set_current("haiku").has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string own_a = look_of(a);
  const std::string following_b = look_of(b);

  const auto back = set_own_look(a, "");
  const std::string following_a = look_of(a);
  const auto unknown = set_own_look(a, "nonexistent");
  const std::string kept_a = look_of(a);

  close(window_a);
  close(window_b);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(both_a, "haiku");
  EXPECT_EQ(both_b, "haiku");
  EXPECT_GT(haiku_renders, be_renders);
  EXPECT_TRUE(own.has_value());
  EXPECT_EQ(own_a, "be");
  EXPECT_EQ(following_b, "haiku");
  EXPECT_TRUE(back.has_value());
  EXPECT_EQ(following_a, "haiku");
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
  EXPECT_EQ(kept_a, "haiku");
}

TEST(LookSwitchTest, ALookMustFitTheBackend) {
  // What is tested: A look that needs radial gradients (level Extended),
  // registered in the registry of the process, set as the current look
  // and as the own look of a window on a backend with the core profile.
  // Success criteria: Both are refused with not_supported; the window keeps
  // drawing with "be".
  // Why it matters: Rule L9: a look is only activated where the backend
  // can draw it; a window has its own backend, so its own look is checked
  // against that.
  //
  // Given
  class RadialLook : public StubLook {
   public:
    look::LookInfo info() const override {
      gfx::extension::Caps needs;
      needs.radial_gradient = true;
      return {.id = "test-radial",
              .display_name = "Radial",
              .version = 1,
              .required = look::ConformanceLevel::extended,
              .extended_caps = needs};
    }
  };
  (void)look::LookRegistry::get_default().add(
      "test-radial", [] { return std::make_shared<const RadialLook>(); });
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const BackToBe back_to_be;
  Application app("application/x-vnd.ngui-look-fit-test");
  Driver driver(app);
  const Messenger window = open_window("Fit");
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef fit = driver.window("Fit");

  // When
  const auto current =
      look::LookRegistry::get_default().set_current("test-radial");
  const auto own = set_own_look(fit, "test-radial");
  const std::string look = look_of(fit);
  close(window);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(current.has_value());
  EXPECT_EQ(current.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(own.has_value());
  EXPECT_EQ(own.error().code, ErrorCode::not_supported);
  EXPECT_EQ(look, "be");
}

TEST(LookSwitchTest, SwitchingWhileWindowsDrawIsSafe) {
  // What is tested: The current look switched 200 times between "be" and
  // "haiku" from the test thread while three windows lay out and draw for
  // each change, then "be" once more.
  // Success criteria: Nothing crashes or hangs; afterwards every window
  // draws with "be". A data race would show only under a race detector
  // such as ThreadSanitizer, which no preset runs.
  // Why it matters: Specification 18.7 asks for this stress test: each
  // window takes its look at the start of a cycle (L10) while another
  // thread replaces it; the old look lives on while a cycle holds it.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const BackToBe back_to_be;
  Application app("application/x-vnd.ngui-look-stress-test");
  Driver driver(app);
  std::vector<Messenger> windows;
  for (const char* title : {"One", "Two", "Three"}) {
    windows.push_back(open_window(title));
  }
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  for (int i = 0; i < 200; i++) {
    (void)look::LookRegistry::get_default().set_current(i % 2 == 0 ? "haiku"
                                                                   : "be");
  }
  ASSERT_TRUE(look::LookRegistry::get_default().set_current("be").has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::vector<std::string> looks;
  for (const char* title : {"One", "Two", "Three"}) {
    looks.push_back(look_of(driver.window(title)));
  }
  for (const Messenger& window : windows) {
    close(window);
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(looks, (std::vector<std::string>{"be", "be", "be"}));
}

}  // namespace
