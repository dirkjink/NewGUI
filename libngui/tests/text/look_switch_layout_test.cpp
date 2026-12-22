/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A running window laid out anew when the current look changes, with the
// bundled fonts, whose families differ between the looks.

#include "support/pixel_backend.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// A window \a title with a column "form": two labels and a button.
Messenger open_form(std::string_view title) {
  auto window = std::make_unique<Window>(gfx::Rect{0, 0, 300, 200}, title,
                                         WindowLook::titled);
  (void)window->use_backend(std::make_unique<test::PixelBackend>());
  auto form = std::make_unique<layout::GroupView>(
      "form", layout::Orientation::vertical);
  form->add_child(std::make_unique<widgets::Label>(
      "first", "Preferences of the application"));
  form->add_child(std::make_unique<widgets::Label>(
      "second", "A second, somewhat longer label of the form"));
  form->add_child(
      std::make_unique<widgets::Button>("apply", "Apply changes", nullptr));
  window->add_child(std::move(form));
  window->show();
  return *Looper::run(std::move(window));
}

// The preferred size of the column "form" of \a window.
gfx::Size form_size(test::Driver& driver, std::string_view title) {
  gfx::Size size{};
  (void)driver.window(title).find("form").run(
      [&size](View& view) { size = view.preferred_size(); });
  return size;
}

void close(const Messenger& window) {
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(LookSwitchLayoutTest, ARunningWindowPrefersWhatANewOneDoes) {
  // What is tested: With the bundled text system, a window "Running" with
  // a column of two labels and a button opened under the BeOS look; the
  // Haiku look made current; then a window "New" with the same column
  // opened.
  // Success criteria: The column prefers another size under the BeOS look
  // (Liberation Sans) than under the Haiku look (Noto Sans); after the
  // switch the running window's column prefers the size of the new
  // window's.
  // Why it matters: Specification 18.7: after a look change at run time a
  // window must look as after a restart in the new look. A label kept the
  // width it measured in the old look's font: its text was cut off, or it
  // took more room than it needed.
  //
  // Given
  const test::TestEnvironment environment;
  const auto text = std::move(*text::FontTextSystem::create_bundled());
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  gfx::Size be_size{};
  gfx::Size switched_size{};
  gfx::Size new_size{};
  {
    const test::ScopedLook be("be");
    Application app("application/x-vnd.ngui-look-switch-layout-test");
    test::Driver driver(app);
    const Messenger running = open_form("Running");
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    be_size = form_size(driver, "Running");

    // When
    const test::ScopedLook haiku("haiku");
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    switched_size = form_size(driver, "Running");
    const Messenger fresh = open_form("New");
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    new_size = form_size(driver, "New");
    close(running);
    close(fresh);
  }

  // Then
  EXPECT_NE(be_size.w, new_size.w);
  EXPECT_EQ(switched_size.w, new_size.w);
  EXPECT_EQ(switched_size.h, new_size.h);
}

}  // namespace
