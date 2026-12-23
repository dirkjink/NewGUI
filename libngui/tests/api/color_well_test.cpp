/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/color_well.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_changed = four_char_code("CHGD");
constexpr std::uint32_t msg_default = four_char_code("DFLT");
constexpr std::uint32_t msg_modified = four_char_code("MODI");
constexpr std::int32_t red_color = static_cast<std::int32_t>(0xFF000000U);
constexpr std::int32_t white = static_cast<std::int32_t>(0xFFFFFF00U);

// How often the window heard the well's message, and the default
// button's.
std::atomic<int>& changed_count() {
  static std::atomic<int> value{0};
  return value;
}
std::atomic<int>& default_count() {
  static std::atomic<int> value{0};
  return value;
}
// How often the window heard the well's modification message.
std::atomic<int>& modified_count() {
  static std::atomic<int> value{0};
  return value;
}

// A color well whose tracking a test can ask for.
class TrackedWell : public widgets::ColorWell {
 public:
  using ColorWell::ColorWell;
  using ColorWell::is_tracking;
};

// A window "Wells" of 300 x 200 with the color well "well" at (10, 10),
// red, sending msg_changed to the window, which counts it into changed_count,
// and as modification message msg_modified, counted into modified_count;
// \a with_default_button, also a default button "ok" at (10, 160) sending
// msg_default, counted into default_count.
class WellWindow : public Window {
 public:
  explicit WellWindow(bool with_default_button)
      : Window({100, 100, 400, 300}, "Wells") {
    auto well =
        std::make_unique<TrackedWell>(gfx::Rect{10, 10, 60, 34}, "well",
                                      std::make_unique<Message>(msg_changed));
    well->set_value(red_color);
    well->set_modification_message(std::make_unique<Message>(msg_modified));
    (void)add_child(std::move(well));
    if (with_default_button) {
      auto* ok = dynamic_cast<widgets::Button*>(
          add_child(std::make_unique<widgets::Button>(
              gfx::Rect{10, 160, 90, 190}, "ok", "OK",
              std::make_unique<Message>(msg_default))));
      ok->make_default(true);
    }
  }

  void message_received(Message* message) override {
    if (message->what == msg_changed) {
      changed_count()++;
      return;
    }
    if (message->what == msg_default) {
      default_count()++;
      return;
    }
    if (message->what == msg_modified) {
      modified_count()++;
      return;
    }
    Window::message_received(message);
  }
};

// A running WellWindow on the headless platform, with the fixed text
// system, driven.
class WellApp {
 public:
  explicit WellApp(bool with_default_button = false)
      : app_("application/x-vnd.ngui-color-well-test") {
    changed_count() = 0;
    default_count() = 0;
    modified_count() = 0;
    text::TextSystem::set_default(&text_);
    (void)app_.use_platform(std::make_unique<HeadlessPlatform>());
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<WellWindow>(with_default_button);
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~WellApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  WellApp(const WellApp&) = delete;
  WellApp& operator=(const WellApp&) = delete;
  WellApp(WellApp&&) = delete;
  WellApp& operator=(WellApp&&) = delete;

  Driver& drive() { return *driver_; }

  WindowRef window() { return driver_->window("Wells"); }

  ViewRef well() { return window().find<widgets::ColorWell>("well"); }

  // The popups open now.
  std::vector<WindowRef> popups() {
    (void)driver_->wait_for_idle();
    std::vector<WindowRef> popups;
    for (const WindowRef& window : driver_->windows()) {
      if (window.platform_window() != nullptr &&
          window.platform_window()->is_popup()) {
        popups.push_back(window);
      }
    }
    return popups;
  }

  // \a work with the well on the window's thread.
  template <typename Work>
  void with(Work work) {
    ASSERT_TRUE(well()
                    .run([&work](View& view) {
                      work(dynamic_cast<widgets::ColorWell&>(view));
                    })
                    .has_value());
    (void)driver_->wait_for_idle();
  }

  bool open() {
    bool open = false;
    with([&open](widgets::ColorWell& well) { open = well.is_picker_open(); });
    return open;
  }

  [[nodiscard]] Messenger messenger() const { return window_; }

 private:
  FixedTextSystem text_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
};

TEST(ColorWellTest, AClickOpensThePickerAndItsColorBecomesTheWells) {
  // What is tested: A red color well at (10, 10, 60, 34) in a window at
  //   (100, 100) on the headless platform: a click on the well; a click on
  //   the right end of the gray ramp of the picker's color control; a
  //   click into the window beside the well.
  // Success criteria: The first click opens one popup, its picker 4 below
  //   the well's left bottom corner on the screen, its color control red;
  //   the well is Activated for the look (is_picker_open()). The click in the
  //   picker makes the well white and sends its modification message once,
  //   not its message. The click beside the well closes the picker, the
  //   well stays white and its message is invoked once.
  // Why it matters: macOS's color well shows a color and opens a picker;
  //   NewGUI has no system color panel, so Haiku's BColorControl picks in
  //   a popup, and the application hears each color as it is chosen (the
  //   modification message) and the choice when the picker closes
  //   (ADR-140; it invoked on every change).
  //
  // Given
  WellApp app;
  const gfx::Rect window = app.window().frame();

  // When
  ASSERT_TRUE(app.drive().click(app.well()).has_value());
  const std::vector<WindowRef> popups = app.popups();
  ASSERT_EQ(popups.size(), 1U);
  const gfx::Rect picker_frame = popups[0].frame();
  std::int32_t picker_value = -1;
  app.with([&picker_value](widgets::ColorWell& well) {
    if (well.picker() != nullptr) {
      picker_value = well.picker()->value();
    }
  });
  const bool opened_by_click = app.open();
  // the color control 7 in (border and inset), its ramps 2 further; the
  // gray ramp's right end
  ASSERT_TRUE(
      app.drive().click_at(popups[0], {7 + 2 + 256, 7 + 2 + 8}).has_value());
  (void)app.drive().wait_for_idle();
  std::int32_t chosen = -1;
  app.with([&chosen](widgets::ColorWell& well) { chosen = well.value(); });
  const int changed_in_picker = changed_count();
  const int modified_in_picker = modified_count();
  ASSERT_TRUE(app.drive().click_at(app.window(), {200, 150}).has_value());
  const std::size_t popups_after = app.popups().size();
  std::int32_t after = -1;
  app.with([&after](widgets::ColorWell& well) { after = well.value(); });

  // Then
  EXPECT_TRUE(opened_by_click);
  EXPECT_EQ(picker_frame.x0, window.x0 + 10);
  EXPECT_EQ(picker_frame.y0, window.y0 + 34 + 4);
  EXPECT_EQ(picker_value, red_color);
  EXPECT_EQ(chosen, white);
  EXPECT_EQ(changed_in_picker, 0);
  EXPECT_EQ(modified_in_picker, 1);
  EXPECT_EQ(popups_after, 0U);
  EXPECT_FALSE(app.open());
  EXPECT_EQ(after, white);
  EXPECT_EQ(changed_count(), 1);
}

TEST(ColorWellTest, TheKeyboardAndTheWellItselfOpenAndCloseThePicker) {
  // What is tested: The focused color well: space, Escape, Enter, then a
  //   click on the well; Escape without a picker.
  // Success criteria: Space opens the picker, Escape closes it, Enter
  //   opens it again; the click on the open well closes it and does not
  //   open it again; Escape without a picker leaves it closed. Nothing is
  //   invoked.
  // Why it matters: A color well is a button: the keyboard opens it, and
  //   the press that closes its picker must not reopen it.
  //
  // Given
  WellApp app;
  app.with([](widgets::ColorWell& well) { well.make_focus(true); });
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  ASSERT_TRUE(app.messenger().send_message(activated).has_value());
  (void)app.drive().wait_for_idle();

  // When
  std::vector<bool> open;
  ASSERT_TRUE(app.drive().key(keys::space).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  ASSERT_TRUE(app.drive().key(keys::escape).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  ASSERT_TRUE(app.drive().key(keys::enter).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  ASSERT_TRUE(app.drive().click(app.well()).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  ASSERT_TRUE(app.drive().key(keys::escape).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());

  // Then
  EXPECT_EQ(open, (std::vector<bool>{true, false, true, false, false}));
  EXPECT_EQ(app.popups().size(), 0U);
  EXPECT_EQ(changed_count(), 0);
}

TEST(ColorWellTest, ThePickerClosesWithTheWindowsDeactivationAndWhenDisabled) {
  // What is tested: The color well's picker opened (open_picker()); the
  //   window deactivated; opened again, the well disabled; a click on the
  //   disabled well; the well removed from the window with its picker open.
  // Success criteria: Deactivation and disabling close the picker; the
  //   disabled well does not open it; removed, the well closes it and no
  //   popup is left.
  // Why it matters: A popup must not outlive what it belongs to: the
  //   window that is no longer active, a well that takes no input or is
  //   gone.
  //
  // Given
  WellApp app;

  // When
  std::vector<bool> open;
  app.with([](widgets::ColorWell& well) { well.open_picker(); });
  open.push_back(app.open());
  Message inactive(msg_window_activated);
  (void)inactive.add_bool("active", false);
  ASSERT_TRUE(app.messenger().send_message(inactive).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  app.with([](widgets::ColorWell& well) {
    well.open_picker();
    well.set_enabled(false);
  });
  open.push_back(app.open());
  ASSERT_TRUE(app.drive().click(app.well()).has_value());
  (void)app.drive().wait_for_idle();
  open.push_back(app.open());
  std::unique_ptr<View> removed;
  app.with([&removed](widgets::ColorWell& well) {
    well.set_enabled(true);
    well.open_picker();
    removed = well.parent() != nullptr ? well.parent()->remove_child(&well)
                                       : well.window()->remove_child(&well);
  });
  const std::size_t popups_left = app.popups().size();
  const bool open_when_removed =
      removed != nullptr &&
      dynamic_cast<widgets::ColorWell*>(removed.get())->is_picker_open();

  // Then
  EXPECT_EQ(open, (std::vector<bool>{true, false, false, false}));
  EXPECT_EQ(popups_left, 0U);
  EXPECT_FALSE(open_when_removed);
}

TEST(ColorWellTest, AssistiveTechnologyReadsSetsAndOpensIt) {
  // What is tested: The accessibility tree's node of the red color well;
  //   the action set_value with "#00ff00", then click; set_value with
  //   "#12345" (too short).
  // Success criteria: The node has the role color_well, the value
  //   "#ff0000" and set_value among its actions. set_value makes the well
  //   green and invokes its message once; Click opens the picker and the
  //   node is then Expanded; the short value is refused and changes
  //   nothing.
  // Why it matters: A screen reader reads the color as macOS's does and
  //   can set it or open the picker.
  //
  // Given
  WellApp app;
  const auto node = [&app] {
    const accessibility::AccessibleTree tree = app.window().accessible_tree();
    for (const accessibility::AccessibleNode& candidate : tree.nodes) {
      if (candidate.info.role == accessibility::AccessibleRole::color_well) {
        return candidate;
      }
    }
    return accessibility::AccessibleNode{};
  };

  // When
  const accessibility::AccessibleNode red = node();
  Message green;
  (void)green.add_string("value", "#00ff00");
  const auto set = app.drive().perform_accessible_action(
      app.window(), red.id, accessibility::AccessibleAction::set_value, green);
  const accessibility::AccessibleNode green_node = node();
  const auto clicked = app.drive().perform_accessible_action(
      app.window(), red.id, accessibility::AccessibleAction::click);
  const accessibility::AccessibleNode expanded = node();
  Message short_value;
  (void)short_value.add_string("value", "#12345");
  const auto refused = app.drive().perform_accessible_action(
      app.window(), red.id, accessibility::AccessibleAction::set_value,
      short_value);
  std::int32_t value = -1;
  app.with([&value](widgets::ColorWell& well) { value = well.value(); });

  // Then
  EXPECT_EQ(red.info.value, "#ff0000");
  EXPECT_TRUE(red.info.actions.has(accessibility::AccessibleAction::set_value));
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(green_node.info.value, "#00ff00");
  EXPECT_TRUE(clicked.has_value());
  EXPECT_TRUE(
      expanded.info.states.has(accessibility::AccessibleState::expanded));
  EXPECT_EQ(value, static_cast<std::int32_t>(0x00FF0000U));
  EXPECT_EQ(changed_count(), 1);
  EXPECT_FALSE(refused.has_value());
}

// A color well whose detached_from_window() does not call ColorWell's.
class ForgetfulWell : public widgets::ColorWell {
 public:
  ForgetfulWell()
      : widgets::ColorWell(gfx::Rect{10, 50, 60, 74}, "forgetful", nullptr) {}

  void detached_from_window() override {}
};

TEST(ColorWellTest, AWellGoneWithItsPickerOpenIsNotToldWhenThePickerCloses) {
  // What is tested: A subclass of the color well whose detached_from_window()
  //   does not call the base class's, added to the window; its picker
  //   opened; the well removed from the window and destroyed; then the
  //   picker's popup closed by the window.
  // Success criteria: The picker stays open while the window has it (one
  //   popup), and closing it does not touch the destroyed well (no invalid
  //   access under valgrind or ASan); no popup is left.
  // Why it matters: Open question Q6 of the defect analysis of 2026-12-06:
  //   the picker told its well when it closed; a well destroyed without
  //   closing it was written to after it was freed.
  //
  // Given
  WellApp app;
  bool open_before = false;
  app.with([&open_before](widgets::ColorWell& well) {
    Window* window = well.window();
    auto* forgetful = dynamic_cast<widgets::ColorWell*>(
        window->add_child(std::make_unique<ForgetfulWell>()));
    forgetful->open_picker();
    open_before = forgetful->is_picker_open();
  });

  // When
  app.with([](widgets::ColorWell& well) {
    Window* window = well.window();
    std::unique_ptr<View> removed =
        window->remove_child(window->find_view("forgetful"));
    removed.reset();
  });
  const std::size_t popups_after_removal = app.popups().size();
  app.with([](widgets::ColorWell& well) {
    Window* window = well.window();
    if (window->count_popups() > 0) {
      (void)window->close_popup(window->popup_at(0));
    }
  });
  const std::size_t popups_left = app.popups().size();

  // Then
  EXPECT_TRUE(open_before);
  EXPECT_EQ(popups_after_removal, 1U);
  EXPECT_EQ(popups_left, 0U);
}

TEST(ColorWellTest, ThePickersFieldsTakeTypedNumbers) {
  // What is tested: The red color well's picker opened by a click, in a
  //   window with a default button; a click into the picker's green field,
  //   its text selected, "128" typed and Enter.
  // Success criteria: The well becomes #ff8000 and its modification
  //   message is sent; the default button is not invoked; the picker stays
  //   open.
  // Why it matters: The popup gets no keyboard focus of the window
  //   system; the window passes the keys to the focused view in it, so
  //   Haiku's fields for red, green and blue work as in a window of their
  //   own, which has no default button to take Enter (desktop test on
  //   macOS, 2026-12-05: Enter took no typed value).
  //
  // Given
  WellApp app(true);
  ASSERT_TRUE(app.drive().click(app.well()).has_value());
  (void)app.drive().wait_for_idle();

  // When
  gfx::Rect field{};
  app.with([&field](widgets::ColorWell& well) {
    View* green = well.picker()->find_view("_green");
    if (green != nullptr) {
      const gfx::Rect bounds = green->bounds();
      const gfx::Point screen = green->convert_to_screen(
          gfx::Point{bounds.x1 - 4, (bounds.y0 + bounds.y1) / 2});
      const gfx::Point origin =
          well.picker()->parent()->convert_to_screen(gfx::Point{0, 0});
      field = {screen.x - origin.x, screen.y - origin.y, 0, 0};
    }
  });
  const std::vector<WindowRef> popups = app.popups();
  ASSERT_EQ(popups.size(), 1U);
  ASSERT_TRUE(
      app.drive().click_at(popups[0], {field.x0, field.y0}).has_value());
  (void)app.drive().wait_for_idle();
  app.with([](widgets::ColorWell& well) {
    auto* green =
        dynamic_cast<widgets::TextField*>(well.picker()->find_view("_green"));
    green->text_view()->select_all();
  });
  ASSERT_TRUE(app.drive().type("128").has_value());
  ASSERT_TRUE(app.drive().key(keys::enter).has_value());
  (void)app.drive().wait_for_idle();
  std::int32_t value = -1;
  app.with([&value](widgets::ColorWell& well) { value = well.value(); });

  // Then
  EXPECT_EQ(value, static_cast<std::int32_t>(0xFF800000U));
  EXPECT_GE(modified_count(), 1);
  EXPECT_EQ(default_count(), 0);
  EXPECT_TRUE(app.open());
}

// What a WellLook drew.
struct DrawnWell {
  gfx::Rect rect;
  gfx::Color color;
  look::ColorWellStyle style;
  look::ControlStateFlags flags;
};
std::vector<DrawnWell>& wells() {
  static std::vector<DrawnWell> value;
  return value;
}

// A look whose wells are 50 x 20 (the expanded one 70 x 20) and that
// records what it draws into wells.
class WellLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "wells",
            .display_name = "Wells",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  gfx::Size color_well_size(const text::TextSystem& /*text*/,
                            look::ColorWellStyle style) const override {
    return {style == look::ColorWellStyle::expanded ? 70.0F : 50.0F, 20};
  }

  void draw_color_well(look::DrawContext& /*context*/, gfx::Rect rect,
                       const gfx::Color& /*base*/, const gfx::Color& color,
                       look::ColorWellStyle style,
                       look::ControlStateFlags flags) const override {
    wells().push_back({rect, color, style, flags});
  }
};

TEST(ColorWellTest, TheLookSizesAndDrawsIt) {
  // What is tested: Color wells for a layout, Default and Expanded, red,
  //   in a window whose look makes them 50 x 20 (expanded 70 x 20) and
  //   records what it draws; the default well 40 high, recorded, then with
  //   its picker open and recorded; then closed and switched to Minimal.
  // Success criteria: Their preferred sizes are the look's; the look draws
  //   the well 50 x 20 in the middle of its height, red, in its style, not
  //   Activated; with the picker open Activated; switched, it measures
  //   and draws Minimal.
  // Why it matters: macOS's three styles differ in size and shape; the
  //   look decides both (specification 18.19).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  (void)look::LookRegistry::get_default().add(
      "wells", [] { return std::make_shared<const WellLook>(); });
  Window window({0, 0, 300, 200}, "wells");
  ASSERT_TRUE(window.set_control_look("wells").has_value());
  auto* plain = dynamic_cast<widgets::ColorWell*>(
      window.add_child(std::make_unique<widgets::ColorWell>("plain", nullptr)));
  auto* expanded = dynamic_cast<widgets::ColorWell*>(
      window.add_child(std::make_unique<widgets::ColorWell>(
          "expanded", nullptr, look::ColorWellStyle::expanded)));
  plain->set_color({1, 0, 0, 1});
  plain->resize_to(80, 40);
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const auto record = [&](View& view) {
    view.invalidate();
    wells().clear();
    (void)view.record_tree(
        {.caps = caps, .palette = palette, .text = text, .scale = 1});
    return wells();
  };

  // When
  const gfx::Size plain_size = plain->preferred_size();
  const gfx::Size expanded_size = expanded->preferred_size();
  const std::vector<DrawnWell> drawn = record(*plain);
  plain->open_picker();
  const bool opened = plain->is_picker_open();
  const std::vector<DrawnWell> open = record(*plain);
  plain->close_picker();
  plain->set_style(look::ColorWellStyle::minimal);
  const gfx::Size minimal_size = plain->preferred_size();
  const look::ColorWellStyle style = plain->style();
  const std::vector<DrawnWell> minimal = record(*plain);

  // Then
  EXPECT_EQ(plain_size, (gfx::Size{50, 20}));
  EXPECT_EQ(expanded_size, (gfx::Size{70, 20}));
  ASSERT_EQ(drawn.size(), 1U);
  EXPECT_EQ(drawn[0].rect, (gfx::Rect{0, 10, 50, 30}));
  EXPECT_EQ(drawn[0].color, (gfx::Color{1, 0, 0, 1}));
  EXPECT_EQ(drawn[0].style, look::ColorWellStyle::standard);
  EXPECT_FALSE(drawn[0].flags.has(look::ControlState::activated));
  EXPECT_TRUE(opened);
  ASSERT_EQ(open.size(), 1U);
  EXPECT_TRUE(open[0].flags.has(look::ControlState::activated));
  EXPECT_EQ(style, look::ColorWellStyle::minimal);
  EXPECT_EQ(minimal_size, (gfx::Size{50, 20}));
  ASSERT_EQ(minimal.size(), 1U);
  EXPECT_EQ(minimal[0].style, look::ColorWellStyle::minimal);
}

TEST(ColorWellTest, KeysActionsAndSettersAtTheEdges) {
  // What is tested: A red color well for a layout, 80 × 40, in a window
  //   whose look makes it 50 × 20: its sizes and alignment; its style set
  //   to the one it has; pressed and recorded; opened again; space and
  //   Enter; green set twice while the picker is open; the click action
  //   twice; the action focus; set_value with "#ABCDEF" and "#12g456"; a
  //   message that is not the picker's; its accessible info into nothing;
  //   disabled: click, set_value and open_picker().
  // Success criteria: Every size is the look's, aligned left in the
  //   middle. Pressed, the well opens its picker and is drawn clicked and
  //   activated; opening it again keeps the one picker. Space closes the
  //   open picker, Enter opens it. The green reaches the picker's control.
  //   Click toggles the picker; focus is Control's. Upper-case digits are
  //   read; other characters are invalid_argument. Disabled, click and
  //   set_value are not_supported and no picker opens.
  // Why it matters: Haiku has no color well; NewGUI's must answer the
  //   keyboard and assistive technology as reliably as the mouse.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  (void)look::LookRegistry::get_default().add(
      "wells", [] { return std::make_shared<const WellLook>(); });
  Window window({0, 0, 300, 200}, "wells");
  ASSERT_TRUE(window.set_control_look("wells").has_value());
  auto* well = dynamic_cast<widgets::ColorWell*>(
      window.add_child(std::make_unique<widgets::ColorWell>("well", nullptr)));
  well->set_color({1, 0, 0, 1});
  well->resize_to(80, 40);
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  using accessibility::AccessibleAction;
  const auto hex = [](std::string_view value) {
    Message data;
    (void)data.add_string("value", value);
    return data;
  };

  // When
  well->set_style(look::ColorWellStyle::standard);
  const gfx::Size min = well->min_size();
  const gfx::Size max = well->max_size();
  well->get_preferred_size(nullptr, nullptr);
  float width = 0;
  float height = 0;
  well->get_preferred_size(&width, &height);
  const layout::Alignment alignment = well->layout_alignment();
  well->mouse_down({5, 20});
  well->invalidate();
  wells().clear();
  (void)well->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  const std::vector<DrawnWell> pressed = wells();
  well->mouse_up({5, 20});
  const widgets::ColorControl* first_picker = well->picker();
  well->open_picker();
  const bool same_picker = well->picker() == first_picker;
  well->key_down(" ");
  const bool closed_by_space = !well->is_picker_open();
  well->key_down("\n");
  const bool opened_by_enter = well->is_picker_open();
  well->set_color({0, 1, 0, 1});
  well->set_color({0, 1, 0, 1});
  const std::int32_t picker_value = well->picker()->value();
  const auto click_closes =
      well->perform_accessible_action(AccessibleAction::click, Message());
  const bool closed_by_click = !well->is_picker_open();
  (void)well->perform_accessible_action(AccessibleAction::click, Message());
  const bool opened_by_click = well->is_picker_open();
  well->close_picker();
  (void)well->perform_accessible_action(AccessibleAction::focus, Message());
  const auto upper = well->perform_accessible_action(
      AccessibleAction::set_value, hex("#ABCDEF"));
  const gfx::Color read = well->color();
  const auto bad_digit = well->perform_accessible_action(
      AccessibleAction::set_value, hex("#12g456"));
  Message other(four_char_code("OTHR"));
  well->message_received(&other);
  well->get_accessible_info(nullptr);
  well->set_enabled(false);
  const auto disabled_click =
      well->perform_accessible_action(AccessibleAction::click, Message());
  const auto disabled_set = well->perform_accessible_action(
      AccessibleAction::set_value, hex("#000000"));
  well->open_picker();
  const bool disabled_open = well->is_picker_open();

  // Then
  EXPECT_EQ(min, (gfx::Size{50, 20}));
  EXPECT_EQ(max, (gfx::Size{50, 20}));
  EXPECT_EQ(width, 50);
  EXPECT_EQ(height, 20);
  EXPECT_EQ(alignment.horizontal, layout::HorizontalAlignment::left);
  EXPECT_EQ(alignment.vertical, layout::VerticalAlignment::middle);
  ASSERT_EQ(pressed.size(), 1U);
  EXPECT_TRUE(pressed[0].flags.has(look::ControlState::clicked));
  EXPECT_TRUE(pressed[0].flags.has(look::ControlState::activated));
  EXPECT_TRUE(same_picker);
  EXPECT_TRUE(closed_by_space);
  EXPECT_TRUE(opened_by_enter);
  EXPECT_EQ(picker_value, static_cast<std::int32_t>(0x00FF0000U));
  EXPECT_TRUE(click_closes.has_value());
  EXPECT_TRUE(closed_by_click);
  EXPECT_TRUE(opened_by_click);
  EXPECT_TRUE(upper.has_value());
  EXPECT_EQ(read, gfx::Color::from_rgba8(0xAB, 0xCD, 0xEF, 0xFF));
  EXPECT_EQ(bad_digit.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(disabled_click.error().code, ErrorCode::not_supported);
  EXPECT_EQ(disabled_set.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(disabled_open);
}

// A stub look that records whether each button frame it is asked for is
// pressed (ControlState::clicked) into pressed_states.
std::vector<bool>& pressed_states() {
  static std::vector<bool> value;
  return value;
}
class PressLook : public StubLook {
 public:
  void do_draw_button_frame(look::DrawContext& context, gfx::Rect& rect,
                            const std::optional<gfx::Radii>& radii,
                            const gfx::Color& base,
                            const gfx::Color& background,
                            look::ControlStateFlags flags,
                            look::BorderFlags borders) const override {
    pressed_states().push_back(flags.has(look::ControlState::clicked));
    StubLook::do_draw_button_frame(context, rect, radii, base, background,
                                   flags, borders);
  }
};

TEST(ColorWellTest, TheDefaultsAreHaikusButtons) {
  // What is tested: The base ControlLook's color_well_size() for each style
  //   with fixed metrics (ascent 9, descent 3), and draw_color_well() of a
  //   red well of 54 x 18 in each style, released, pressed (Clicked) and
  //   with its picker open (Activated).
  // Success criteria: Default and Minimal are 36 x 18 (the line and 6,
  //   twice as wide), Expanded 54 x 18. Each fills red. Default draws one
  //   button (frame and background), Expanded two and an arrow, Minimal
  //   none; pressed and activated the buttons are pressed.
  // Why it matters: In Haiku's looks a color well looks like a button
  //   with its color, as the other buttons do (L8: a look that knows no
  //   color well still draws one).
  //
  // Given
  const PressLook look;
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::light();
  const auto draw = [&](look::ColorWellStyle style,
                        look::ControlStateFlags flags) {
    gfx::Canvas canvas({0, 0, 100, 40});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = palette,
                              .text = text,
                              .scale = 1};
    const std::size_t before = look.calls().size();
    pressed_states().clear();
    look.draw_color_well(context, {0, 0, 54, 18}, {0.85F, 0.85F, 0.85F, 1},
                         {1, 0, 0, 1}, style, flags);
    const std::vector<std::string> calls = look.calls();
    std::string names;
    for (std::size_t i = before; i < calls.size(); i++) {
      names += calls[i] + " ";
    }
    return std::make_pair(names, gfx::dump_text(*canvas.finish()));
  };

  // When
  const gfx::Size plain =
      look.color_well_size(text, look::ColorWellStyle::standard);
  const gfx::Size minimal =
      look.color_well_size(text, look::ColorWellStyle::minimal);
  const gfx::Size expanded =
      look.color_well_size(text, look::ColorWellStyle::expanded);
  const auto drawn_default = draw(look::ColorWellStyle::standard, {});
  const std::vector<bool> released = pressed_states();
  const auto drawn_minimal = draw(look::ColorWellStyle::minimal, {});
  const auto drawn_expanded = draw(look::ColorWellStyle::expanded, {});
  (void)draw(look::ColorWellStyle::standard, look::ControlState::clicked);
  const std::vector<bool> pressed = pressed_states();
  (void)draw(look::ColorWellStyle::expanded, look::ControlState::activated);
  const std::vector<bool> active = pressed_states();

  // Then
  EXPECT_EQ(plain, (gfx::Size{36, 18}));
  EXPECT_EQ(minimal, (gfx::Size{36, 18}));
  EXPECT_EQ(expanded, (gfx::Size{54, 18}));
  for (const auto* drawn : {&drawn_default, &drawn_minimal, &drawn_expanded}) {
    EXPECT_NE(drawn->second.find("color=(1 0 0 1)"), std::string::npos)
        << drawn->second;
  }
  EXPECT_EQ(drawn_default.first, "DrawButtonFrame DrawButtonBackground ");
  EXPECT_EQ(drawn_minimal.first, "");
  EXPECT_EQ(drawn_expanded.first,
            "DrawButtonFrame DrawButtonBackground DrawArrowShape "
            "DrawButtonFrame DrawButtonBackground ");
  EXPECT_EQ(released, (std::vector<bool>{false}));
  EXPECT_EQ(pressed, (std::vector<bool>{true}));
  EXPECT_EQ(active, (std::vector<bool>{true, true}));
}

TEST(ColorWellTest, APressThatClosesThePickerEndsWithTheReleaseOutside) {
  // What is tested: The open color well pressed, which closes its picker; the
  //   mouse dragged off the well and released in the window; then a click on
  //   the well.
  // Success criteria: After the release the well does not track the mouse any
  //   more, and the click opens the picker.
  // Why it matters: Without the pointer events the release outside never
  //   arrived, and the well stayed pressed (defect analysis
  //   2026-12-23T20-33-14, finding 20).
  //
  // Given
  WellApp app;
  app.with([](widgets::ColorWell& well) { well.open_picker(); });
  const auto send = [&app](std::uint32_t what, gfx::Point where,
                           std::int32_t buttons) {
    Message event(what);
    (void)event.add_point("where", where);
    (void)event.add_int32("buttons", buttons);
    ASSERT_TRUE(app.messenger().send_message(event).has_value());
    (void)app.drive().wait_for_idle();
  };
  const auto tracking = [&app] {
    bool result = false;
    app.with([&result](widgets::ColorWell& well) {
      result = dynamic_cast<TrackedWell&>(well).is_tracking();
    });
    return result;
  };

  // When
  send(msg_mouse_down, {20, 20}, 1);
  const bool pressed = tracking();
  const bool closed = !app.open();
  send(msg_mouse_moved, {200, 150}, 1);
  send(msg_mouse_up, {200, 150}, 0);
  const bool released = !tracking();
  ASSERT_TRUE(app.drive().click(app.well()).has_value());

  // Then
  EXPECT_TRUE(pressed);
  EXPECT_TRUE(closed);
  EXPECT_TRUE(released);
  EXPECT_TRUE(app.open());
}

}  // namespace
