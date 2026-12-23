/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/status_bar.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_pressed = four_char_code("PRSS");
constexpr std::uint32_t msg_modified = four_char_code("MDFY");

// A looper that receives the controls' messages and keeps their what and
// "be:value".
class Target {
 public:
  Target() {
    auto looper = std::make_unique<RecordingLooper>(record_);
    looper->action = [this](Message& message) {
      {
        const std::scoped_lock guard(lock_);
        values_.push_back(message.get_int32("be:value", -1));
        has_source_.push_back(message.find_pointer("source").has_value());
      }
      changed_.notify_all();
    };
    messenger_ = *Looper::run(std::move(looper));
  }

  ~Target() {
    (void)messenger_.send_message(msg_quit_requested);
    EXPECT_TRUE(messenger_.wait_for_looper_quit(5s).has_value());
  }
  Target(const Target&) = delete;
  Target& operator=(const Target&) = delete;
  Target(Target&&) = delete;
  Target& operator=(Target&&) = delete;

  [[nodiscard]] const Messenger& messenger() const { return messenger_; }

  // The "be:value"s of the first \a count messages; empty if they do not
  // come. It waits for the values themselves: the record has an entry
  // before the action has stored the value.
  std::vector<std::int32_t> values(std::size_t count) {
    std::unique_lock guard(lock_);
    if (!changed_.wait_for(guard, 5s,
                           [&] { return values_.size() >= count; })) {
      return {};
    }
    return values_;
  }

  std::vector<std::string> received() { return record_->all_received(); }

  bool all_have_a_source() {
    const std::scoped_lock guard(lock_);
    return std::ranges::all_of(has_source_, [](bool has) { return has; });
  }

 private:
  std::shared_ptr<LooperRecord> record_ = std::make_shared<LooperRecord>();
  std::mutex lock_;
  std::condition_variable changed_;
  std::vector<std::int32_t> values_;
  std::vector<bool> has_source_;
  Messenger messenger_;
};

std::unique_ptr<Message> pressed() {
  return std::make_unique<Message>(msg_pressed);
}

Message key_event(std::string_view bytes, ModifierFlags modifiers = {}) {
  Message message(msg_key_down);
  (void)message.add_string("bytes", bytes);
  (void)add_modifiers(message, modifiers);
  return message;
}

TEST(ControlTest, StateAndTheFlagsForTheLook) {
  // What is tested: A control's label, value and enabled state, and the
  // flags it gives the look (look_state()): off, on, partially on, disabled,
  // and inside a parent that draws on its children.
  // Success criteria: The flags are is_control, plus Activated for on,
  // partially_activated for partially on, Disabled when disabled, and
  // blend_frame in such a parent. Disabling takes Navigable away and
  // enabling gives it back; an empty label is no label.
  // Why it matters: The look draws every control by these flags (Haiku's
  // BControlLook::Flags()); a disabled control must not get the focus.
  //
  // Given
  View parent({0, 0, 100, 100}, "parent", follow_left_top,
              ViewFlag::will_draw | ViewFlag::draw_on_children);
  auto* control = dynamic_cast<widgets::Control*>(
      parent.add_child(std::make_unique<widgets::Control>(
          gfx::Rect{0, 0, 50, 20}, "control", "Label", pressed(),
          follow_left_top, ViewFlag::will_draw | ViewFlag::navigable)));
  widgets::Control lone({0, 0, 50, 20}, "lone", "", nullptr, follow_left_top,
                        ViewFlag::navigable);

  // When
  const look::ControlStateFlags off = lone.look_state();
  lone.set_value(widgets::control_on);
  const look::ControlStateFlags on = lone.look_state();
  lone.set_value(widgets::control_partially_on);
  const look::ControlStateFlags partially = lone.look_state();
  lone.set_enabled(false);
  const look::ControlStateFlags disabled = lone.look_state();
  const bool navigable_while_disabled = lone.flags().has(ViewFlag::navigable);
  lone.set_enabled(true);

  // Then
  EXPECT_EQ(control->label(), "Label");
  EXPECT_TRUE(lone.label().empty());
  EXPECT_EQ(off, look::ControlStateFlags(look::ControlState::is_control));
  EXPECT_EQ(on, look::ControlState::is_control | look::ControlState::activated);
  EXPECT_EQ(partially, look::ControlState::is_control |
                           look::ControlState::partially_activated);
  EXPECT_EQ(disabled, look::ControlState::is_control |
                          look::ControlState::partially_activated |
                          look::ControlState::disabled);
  EXPECT_FALSE(navigable_while_disabled);
  EXPECT_TRUE(lone.flags().has(ViewFlag::navigable));
  EXPECT_EQ(control->look_state(),
            look::ControlState::is_control | look::ControlState::blend_frame);
}

TEST(ControlTest, InvokeSendsTheValue) {
  // What is tested: A control with a message and a target: invoke() with
  // the value on, then space and Enter typed, then space while disabled;
  // and invoke() of a control without a message.
  // Success criteria: Three messages arrive, each with "source" and
  // "be:value": 1, then 0 and 1 (each key toggles the value before it
  // invokes); the disabled control sends nothing; without a message
  // invoke() fails with invalid_argument.
  // Why it matters: Applications learn of the user's changes from these
  // messages (Invoker); the fields are Haiku's.
  //
  // Given
  Target target;
  widgets::Control control({0, 0, 50, 20}, "control", "Label", pressed(),
                           follow_left_top, ViewFlag::will_draw);
  control.set_target(target.messenger());
  widgets::Control silent({0, 0, 50, 20}, "silent", "", nullptr,
                          follow_left_top, ViewFlags());

  // When
  control.set_value(widgets::control_on);
  const auto invoked = control.invoke();
  control.key_down(" ");
  control.key_down("\n");
  control.set_enabled(false);
  control.key_down(" ");
  const auto failed = silent.invoke();

  // Then
  EXPECT_TRUE(invoked.has_value());
  EXPECT_EQ(target.values(3), (std::vector<std::int32_t>{1, 0, 1}));
  EXPECT_TRUE(target.all_have_a_source());
  EXPECT_EQ(target.received().size(), 3U);
  EXPECT_EQ(failed.error().code, ErrorCode::invalid_argument);
}

TEST(ButtonTest, PreferredSizeFollowsHaikusFormula) {
  // What is tested: The preferred size of buttons with the BeOS look and
  // the 12 px placeholder font (7.2 px per character, ascent 9, descent
  // 3): "OK", a long label, "OK" as default button, the minimum height of
  // the frame constructor, and an explicit minimum.
  // Success criteria: Haiku's formula with insets 3, label spacing 6:
  // width max(11, 20) + ceil(14.4) = 35, at least 6 · 12.5 = 75; height
  // ceil(12 · 1.8) = 22 plus 2 up to the margins 3 + 3 + 6: 24. In pixel
  // counts 76 × 25. The long label (24 characters, 172.8 px) gives
  // 20 + 173 + 1 = 194. As default button the insets are 6: height
  // 22 + 8 + 1 = 31. A button made 80 × 10 is raised to 12 + 12 + 1 =
  // 25. An explicit minimum wins.
  // Why it matters: Buttons must come out as large as in Haiku so that
  // ported windows lay out the same.
  //
  // Given
  widgets::Button ok("OK");
  widgets::Button long_button("A very long button label");
  widgets::Button default_button("OK");
  const widgets::Button framed({0, 0, 80, 10}, "framed", "Frame", nullptr);
  widgets::Button explicit_min("OK");

  // When
  default_button.make_default(true);
  explicit_min.set_explicit_min_size({100, layout::size_unset});

  // Then
  EXPECT_EQ(ok.preferred_size(), (gfx::Size{76, 25}));
  EXPECT_EQ(ok.min_size(), (gfx::Size{76, 25}));
  EXPECT_EQ(ok.max_size(), (gfx::Size{76, 25}));
  EXPECT_EQ(long_button.preferred_size(), (gfx::Size{194, 25}));
  EXPECT_TRUE(default_button.is_default());
  EXPECT_EQ(default_button.preferred_size(), (gfx::Size{76, 31}));
  EXPECT_EQ(framed.frame(), (gfx::Rect{0, 0, 80, 25}));
  EXPECT_EQ(explicit_min.min_size(), (gfx::Size{100, 25}));
}

TEST(ButtonTest, AClickInsideInvokesOnce) {
  // What is tested: A push button pressed, moved out, moved back in and
  // released inside; pressed and released outside; a toggle button
  // clicked twice; a disabled button clicked.
  // Success criteria: The push button is on while the mouse is inside and
  // pressed, off outside; released inside it sends once with "be:value"
  // 1 and is off again; released outside it sends nothing. The toggle
  // button sends 1, then 0, and keeps its value. The disabled one stays
  // off and sends nothing.
  // Why it matters: That is how Button tracks a click (Haiku's
  // asynchronous controls); a click dragged away is a cancel.
  //
  // Given
  Target target;
  Window window({0, 0, 300, 100}, "buttons");
  auto* push = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{10, 10, 90, 40}, "push", "Push", pressed())));
  auto* toggle = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{100, 10, 180, 40}, "toggle", "Toggle", pressed())));
  auto* disabled = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{190, 10, 270, 40}, "disabled", "Disabled", pressed())));
  push->set_target(target.messenger());
  toggle->set_target(target.messenger());
  disabled->set_target(target.messenger());
  toggle->set_behavior(widgets::Button::Behavior::toggle);
  disabled->set_enabled(false);

  // When
  push->mouse_down({5, 5});
  const std::int32_t pressed = push->value();
  push->mouse_moved({200, 5}, MouseTransit::exited, nullptr);
  const std::int32_t outside = push->value();
  push->mouse_moved({6, 6}, MouseTransit::entered, nullptr);
  const std::int32_t back = push->value();
  push->mouse_up({6, 6});
  const std::int32_t released = push->value();
  push->mouse_down({5, 5});
  push->mouse_moved({200, 5}, MouseTransit::exited, nullptr);
  push->mouse_up({200, 5});
  toggle->mouse_down({5, 5});
  toggle->mouse_up({5, 5});
  const std::int32_t toggled_on = toggle->value();
  toggle->mouse_down({5, 5});
  toggle->mouse_up({5, 5});
  disabled->mouse_down({5, 5});
  disabled->mouse_up({5, 5});

  // Then
  EXPECT_EQ(pressed, widgets::control_on);
  EXPECT_EQ(outside, widgets::control_off);
  EXPECT_EQ(back, widgets::control_on);
  EXPECT_EQ(released, widgets::control_off);
  EXPECT_EQ(toggled_on, widgets::control_on);
  EXPECT_EQ(toggle->value(), widgets::control_off);
  EXPECT_EQ(disabled->value(), widgets::control_off);
  EXPECT_EQ(target.values(3), (std::vector<std::int32_t>{1, 1, 0}));
  EXPECT_EQ(target.received().size(), 3U);
}

TEST(ButtonTest, EnterGoesToTheDefaultButton) {
  // What is tested: A window with buttons a and b; a made the default
  // button, b given the focus; Enter, space and Shift+Enter sent to the
  // window; then b made the default button; the window activated.
  // Success criteria: Enter invokes a, the default button; space invokes
  // b, the focus; Shift+Enter goes to the focus as well (the window keeps
  // Command keys for its shortcuts). Making b the
  // default takes it from a. b has the Focused flag only once the window
  // is active.
  // Why it matters: Dialogs are confirmed with Enter, whatever has the
  // focus (Haiku's _DetermineTarget()).
  //
  // Given
  Target a_target;
  Target b_target;
  Window window({0, 0, 300, 100}, "dialog");
  auto* a = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{10, 10, 90, 40}, "a", "A", pressed())));
  auto* b = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{100, 10, 180, 40}, "b", "B", pressed())));
  a->set_target(a_target.messenger());
  b->set_target(b_target.messenger());
  a->make_default(true);
  b->make_focus(true);
  const bool focused_inactive =
      b->look_state().has(look::ControlState::focused);

  // When
  Message enter = key_event("\n");
  window.dispatch_message(&enter, &window);
  Message space = key_event(" ");
  window.dispatch_message(&space, &window);
  Message shift_enter = key_event("\n", Modifier::shift);
  window.dispatch_message(&shift_enter, &window);
  widgets::Button* default_before = window.default_button();
  b->make_default(true);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);

  // Then
  EXPECT_EQ(default_before, a);
  EXPECT_EQ(a_target.values(1), (std::vector<std::int32_t>{1}));
  EXPECT_EQ(b_target.values(2), (std::vector<std::int32_t>{1, 1}));
  EXPECT_EQ(window.default_button(), b);
  EXPECT_FALSE(a->is_default());
  EXPECT_TRUE(b->is_default());
  EXPECT_FALSE(focused_inactive);
  EXPECT_TRUE(b->look_state().has(look::ControlState::focused));
}

TEST(StringViewTest, SizesAndAlignment) {
  // What is tested: A string view of "Hello\nWorld!" with the placeholder
  // font; its text changed; aligned right; resized to its preferred size
  // while wider.
  // Success criteria: The preferred width is the widest line, "World!",
  // 6 · 7.2 + 1 = 44.2; the height two lines of ceil(9 + 3) plus 1 = 25.
  // A new text changes the width. Its layout alignment is its alignment,
  // vertically centered. Aligned right, resize_to_preferred() keeps a
  // larger width and sets the height.
  // Why it matters: Labels in layouts are string views; Haiku's sizes
  // decide how forms line up.
  //
  // Given
  widgets::Label view({0, 0, 200, 10}, "view", "Hello\nWorld!");

  // When
  const gfx::Size preferred = view.preferred_size();
  const layout::Alignment left = view.layout_alignment();
  view.set_text("Hi");
  const float short_width = view.preferred_size().w;
  view.set_alignment(layout::HorizontalAlignment::right);
  view.resize_to_preferred();

  // Then
  EXPECT_EQ(preferred, (gfx::Size{44.2F, 25}));
  EXPECT_EQ(left, (layout::Alignment{layout::HorizontalAlignment::left,
                                     layout::VerticalAlignment::middle}));
  EXPECT_NEAR(short_width, (2 * 7.2F) + 1, 1e-4F);
  EXPECT_EQ(view.layout_alignment(),
            (layout::Alignment{layout::HorizontalAlignment::right,
                               layout::VerticalAlignment::middle}));
  EXPECT_EQ(view.frame(), (gfx::Rect{0, 0, 200, 13}));
  EXPECT_EQ(view.text(), "Hi");
}

TEST(StringViewTest, CenteredEmptyAndUnchangedLabels) {
  // What is tested: A label 100 × 20 "Hi" centered, drawn with fixed
  //   metrics; an empty label drawn, its sizes; the text set to what it
  //   is; the truncation set and read; the preferred size into nothing;
  //   the accessible info into nothing.
  // Success criteria: "Hi" (14 wide) begins at (99 - 14) / 2 = 42.5. The
  //   empty label draws nothing and is 1 wide (a pixel count of nothing).
  //   Unchanged text keeps the size; the truncation reads back.
  // Why it matters: Haiku's BStringView centers by its inclusive width;
  //   an empty label still takes part in layouts.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const gfx::extension::Caps caps;
  widgets::Label centered({0, 0, 100, 20}, "centered", "Hi");
  centered.set_alignment(layout::HorizontalAlignment::center);
  widgets::Label empty({0, 0, 100, 20}, "empty", "");
  const auto draw = [&](widgets::Label& label) {
    gfx::Canvas canvas({0, 0, 100, 20});
    look::DrawContext context{.canvas = canvas,
                              .caps = caps,
                              .palette = look::Palette::light(),
                              .text = text,
                              .scale = 1};
    label.draw(context);
    return gfx::dump_text(*canvas.finish());
  };

  // When
  const std::string centered_dump = draw(centered);
  const std::string empty_dump = draw(empty);
  const gfx::Size empty_size = empty.preferred_size();
  const gfx::Size before = centered.preferred_size();
  centered.set_text("Hi");
  centered.set_truncation(text::TruncationMode::middle);
  centered.get_preferred_size(nullptr, nullptr);
  centered.get_accessible_info(nullptr);

  // Then
  EXPECT_NE(centered_dump.find("origin=(42.5 "), std::string::npos)
      << centered_dump;
  EXPECT_EQ(empty_dump.find("DrawGlyphRun"), std::string::npos);
  EXPECT_EQ(empty_size.w, 1);
  EXPECT_EQ(centered.preferred_size(), before);
  EXPECT_EQ(centered.truncation(), text::TruncationMode::middle);
}

TEST(StringViewTest, LinesAreDrawnWhereHaikuDrawsThem) {
  // What is tested: A string view of 100 × 30 with "Hi\nYou", aligned
  // right, drawn with fixed metrics (7 px per character, ascent 9,
  // descent 3, leading 1); and "Hello" truncated in a view 30 wide.
  // Success criteria: Haiku's baselines: the last line at 29 - 3 = 26, the
  // one above 13 higher at 13; right aligned at 99 minus the width: "Hi"
  // at 85, "You" at 78 (Haiku's last column is 99). The truncated line
  // fits the 29 pixels: "Hell" at (0, 19 - 3 = 16).
  // Why it matters: Text must sit on the same pixels as in Haiku for the
  // looks to match screenshots (specification 21).
  //
  // Given
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  widgets::Label lines({0, 0, 100, 30}, "lines", "Hi\nYou");
  lines.set_alignment(layout::HorizontalAlignment::right);
  widgets::Label narrow({0, 0, 30, 20}, "narrow", "Hello");
  narrow.set_truncation(text::TruncationMode::end);

  // When
  gfx::Canvas canvas({0, 0, 100, 30});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 1};
  lines.draw(context);
  const std::string lines_dump = gfx::dump_text(*canvas.finish());
  gfx::Canvas narrow_canvas({0, 0, 30, 20});
  look::DrawContext narrow_context{.canvas = narrow_canvas,
                                   .caps = caps,
                                   .palette = look::Palette::light(),
                                   .text = text,
                                   .scale = 1};
  narrow.draw(narrow_context);
  const std::string narrow_dump = gfx::dump_text(*narrow_canvas.finish());

  // Then
  EXPECT_NE(lines_dump.find("origin=(85 13)"), std::string::npos) << lines_dump;
  EXPECT_NE(lines_dump.find("origin=(78 26)"), std::string::npos) << lines_dump;
  EXPECT_NE(narrow_dump.find("origin=(0 16)"), std::string::npos)
      << narrow_dump;
  EXPECT_NE(
      narrow_dump.find("glyphs=72@(0 0),101@(7 0),108@(14 0),108@(21 0)\n"),
      std::string::npos)
      << narrow_dump;
}

TEST(CheckBoxTest, PreferredSizeFollowsHaikusFormula) {
  // What is tested: The sizes of check boxes with the placeholder font
  // (7.2 px per character, ascent 9, descent 3) and the BeOS look (label
  // spacing 6): "Check", no label, the minimum height of the frame
  // constructor, the layout alignment.
  // Success criteria: Haiku's box frame (0, 2, 12, 14) inclusive is
  // (0, 2, 13, 15) half-open; the preferred width 12 + 0 + 6 + ceil(36)
  // = 54, the height max(14 + 2, ceil(6 + 9 + 3)) = 18, as pixel counts
  // 55 × 19; without a label 13 × 17; a check box made 10 high is raised
  // to 19; aligned left and vertically centered.
  // Why it matters: Forms with check boxes must lay out as in Haiku.
  //
  // Given
  widgets::CheckBox check("Check");
  widgets::CheckBox bare("");
  const widgets::CheckBox framed({0, 0, 80, 10}, "framed", "Framed", nullptr);

  // When / Then
  EXPECT_EQ(check.preferred_size(), (gfx::Size{55, 19}));
  EXPECT_EQ(check.max_size(), (gfx::Size{55, 19}));
  EXPECT_EQ(bare.preferred_size(), (gfx::Size{13, 17}));
  EXPECT_EQ(framed.frame(), (gfx::Rect{0, 0, 80, 19}));
  EXPECT_EQ(check.layout_alignment(),
            (layout::Alignment{layout::HorizontalAlignment::left,
                               layout::VerticalAlignment::middle}));
}

TEST(CheckBoxTest, ClicksAndKeysCycleTheStates) {
  // What is tested: A check box clicked (pressed and released inside),
  // pressed and dragged out, toggled with space and Enter, set partially
  // on and clicked, set partially on with partial-to-off and clicked, and
  // set to an unknown value.
  // Success criteria: Clicks and keys go off -> on -> off -> on and send
  // each new value; a click dragged out changes nothing; partially on
  // goes to on, with partial-to-off to off; an unknown value is on.
  // Why it matters: Haiku's _NextState() rules, and that the user can
  // cancel a click by dragging away.
  //
  // Given
  Target target;
  Window window({0, 0, 200, 100}, "check");
  auto* check = dynamic_cast<widgets::CheckBox*>(
      window.add_child(std::make_unique<widgets::CheckBox>(
          gfx::Rect{10, 10, 100, 30}, "check", "Check", pressed())));
  check->set_target(target.messenger());

  // When
  check->mouse_down({5, 5});
  check->mouse_up({5, 5});
  check->mouse_down({5, 5});
  check->mouse_moved({150, 5}, MouseTransit::exited, nullptr);
  check->mouse_up({150, 5});
  const std::int32_t after_cancel = check->value();
  check->key_down(" ");
  check->key_down("\n");
  check->set_value(widgets::control_partially_on);
  check->mouse_down({5, 5});
  check->mouse_up({5, 5});
  const std::int32_t partial_to_on = check->value();
  check->set_value(widgets::control_partially_on);
  check->set_partial_state_to_off(true);
  check->mouse_down({5, 5});
  check->mouse_up({5, 5});
  const std::int32_t partial_to_off = check->value();
  check->set_value(5);

  // Then
  EXPECT_EQ(after_cancel, widgets::control_on);
  EXPECT_EQ(partial_to_on, widgets::control_on);
  EXPECT_EQ(partial_to_off, widgets::control_off);
  EXPECT_EQ(check->value(), widgets::control_on);
  EXPECT_TRUE(check->is_partial_state_to_off());
  EXPECT_EQ(target.values(5), (std::vector<std::int32_t>{1, 0, 1, 1, 0}));
}

TEST(RadioButtonTest, OnlyOneSiblingIsOn) {
  // What is tested: Three radio buttons and a check box in one parent: b
  // clicked, then c set on, then c clicked again; a turned on with space;
  // Enter on a, which is on; a click on b dragged out.
  // Success criteria: Turning one on turns the other radio buttons off,
  // not the check box; a click sends 1; a click on a button that is on
  // sends nothing; space turns a on and sends; Enter on an on button does
  // nothing (it cannot be turned off); a click dragged out changes
  // nothing.
  // Why it matters: Radio buttons are a choice of one (Haiku's
  // BRadioButton::SetValue() walks the siblings).
  //
  // Given
  Target target;
  Window window({0, 0, 300, 100}, "radios");
  View* parent = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 300, 100}, "group"));
  std::vector<widgets::RadioButton*> radios;
  for (int i = 0; i < 3; i++) {
    radios.push_back(dynamic_cast<widgets::RadioButton*>(
        parent->add_child(std::make_unique<widgets::RadioButton>(
            gfx::Rect{10.0F + (90.0F * static_cast<float>(i)), 10,
                      90.0F + (90.0F * static_cast<float>(i)), 30},
            "radio", "Radio", pressed()))));
    radios.back()->set_target(target.messenger());
  }
  auto* check = dynamic_cast<widgets::CheckBox*>(
      parent->add_child(std::make_unique<widgets::CheckBox>(
          gfx::Rect{10, 50, 90, 70}, "check", "Check", nullptr)));
  check->set_value(widgets::control_on);
  widgets::RadioButton* a = radios[0];
  widgets::RadioButton* b = radios[1];
  widgets::RadioButton* c = radios[2];

  // When
  b->mouse_down({5, 5});
  b->mouse_up({5, 5});
  const bool b_on = b->value() == widgets::control_on;
  c->set_value(widgets::control_on);
  const bool b_off_after_c = b->value() == widgets::control_off;
  c->mouse_down({5, 5});
  c->mouse_up({5, 5});
  a->key_down(" ");
  a->key_down("\n");
  b->mouse_down({5, 5});
  b->mouse_moved({200, 5}, MouseTransit::exited, nullptr);
  b->mouse_up({200, 5});

  // Then
  EXPECT_TRUE(b_on);
  EXPECT_TRUE(b_off_after_c);
  EXPECT_EQ(a->value(), widgets::control_on);
  EXPECT_EQ(b->value(), widgets::control_off);
  EXPECT_EQ(c->value(), widgets::control_off);
  EXPECT_EQ(check->value(), widgets::control_on);
  EXPECT_EQ(target.values(2), (std::vector<std::int32_t>{1, 1}));
  EXPECT_EQ(target.received().size(), 2U);
  EXPECT_EQ(b->preferred_size(), (gfx::Size{55, 19}));
  EXPECT_EQ(b->layout_alignment(),
            (layout::Alignment{layout::HorizontalAlignment::left,
                               layout::VerticalAlignment::middle}));
}

TEST(SliderTest, SizesFollowHaikusFormula) {
  // What is tested: The sizes of sliders with the placeholder font
  // (ascent 9, descent 3, no leading, 7.2 px per character): horizontal
  // with the label "Volume"; with limit labels "Low" and "High" (frame
  // constructor, outside a layout); vertical with the label "Vol".
  // Success criteria: Haiku's minimum: height 12 + 6 (bar) plus one row
  // of 9 + 3 + 4 = 34, width max(43.2, 32) = 43.2, as pixel counts
  // 44.2 × 35; preferred 101 wide (100 + 1), unlimited maximum width.
  // With limit labels 21.6 + 14.4 (two "M") + 28.8 = 64.8 wide and a
  // second row: 65.8 × 51, and the slider made 10 high grows to 51.
  // The vertical one is max(21.6, 18) wide and 32 + 12 high: 22.6 × 45,
  // preferred 101 high.
  // Why it matters: Sliders in Haiku's preference windows get their size
  // from these formulas.
  //
  // Given
  widgets::Slider volume({0, 0, 200, 35}, "volume", "Volume", nullptr, 0, 100);
  widgets::Slider limited({0, 0, 200, 10}, "limited", "Volume", nullptr, 0,
                          100);
  widgets::Slider vertical("vertical", "Vol", nullptr, 0, 10,
                           layout::Orientation::vertical);

  // When
  limited.set_limit_labels("Low", "High");

  // Then
  EXPECT_EQ(volume.min_size(), (gfx::Size{44.2F, 35}));
  EXPECT_EQ(volume.preferred_size(), (gfx::Size{101, 35}));
  EXPECT_EQ(volume.max_size(), (gfx::Size{layout::size_unlimited, 35}));
  EXPECT_EQ(limited.min_size(), (gfx::Size{65.8F, 51}));
  EXPECT_EQ(limited.frame(), (gfx::Rect{0, 0, 200, 51}));
  EXPECT_EQ(vertical.min_size(), (gfx::Size{22.6F, 45}));
  EXPECT_EQ(vertical.preferred_size(), (gfx::Size{22.6F, 101}));
  EXPECT_EQ(limited.min_limit_label(), "Low");
}

TEST(SliderTest, GeometryIsHaikus) {
  // What is tested: The bar, the thumb and the value for points of a
  // slider 200 × 35 from 0 to 100 with a label, block thumb at 50; and of
  // a triangle thumb without label at 100; set_position().
  // Success criteria: Haiku's inclusive bar (8, 22, 191, 28) is (8, 22,
  // 192, 29) half-open; the thumb at 50 is at floor(0.5 · 181 + 9) - 8 =
  // 91: (91, 18, 109, 32). The positions run from 9 to 190: x 9 is 0, 190
  // is 100, 99.5 is 50, 55 is 25, beyond the bar the limits. The triangle
  // bar is inset by 7: (7, 6, 193, 13), its thumb at 100 is (185, 9, 198,
  // 18). set_position(0.25) is 25.
  // Why it matters: The thumb must be where the user clicks and where
  // Haiku draws it.
  //
  // Given
  widgets::Slider slider({0, 0, 200, 35}, "slider", "Volume", nullptr, 0, 100);
  widgets::Slider triangle({0, 0, 200, 35}, "triangle", "", nullptr, 0, 100,
                           widgets::ThumbStyle::triangle);

  // When
  slider.set_value(50);
  triangle.set_value(100);

  // Then
  EXPECT_EQ(slider.bar_frame(), (gfx::Rect{8, 22, 192, 29}));
  EXPECT_EQ(slider.thumb_frame(), (gfx::Rect{91, 18, 109, 32}));
  EXPECT_EQ(slider.value_for_point({9, 0}), 0);
  EXPECT_EQ(slider.value_for_point({190, 0}), 100);
  EXPECT_EQ(slider.value_for_point({99.5F, 0}), 50);
  EXPECT_EQ(slider.value_for_point({55, 0}), 25);
  EXPECT_EQ(slider.value_for_point({-20, 0}), 0);
  EXPECT_EQ(slider.value_for_point({300, 0}), 100);
  EXPECT_FLOAT_EQ(slider.position(), 0.5F);
  EXPECT_EQ(triangle.bar_frame(), (gfx::Rect{7, 6, 193, 13}));
  EXPECT_EQ(triangle.thumb_frame(), (gfx::Rect{185, 9, 198, 18}));
  slider.set_position(0.25F);
  EXPECT_EQ(slider.value(), 25);
}

TEST(SliderTest, TheWidestLimitsDoNotOverflow) {
  // What is tested: A slider 200 × 35 with the limits of int32 (-2^31 to
  // 2^31 - 1) beside one from 0 to 100: the value 0, then the maximum and
  // the right arrow; the values at both ends of the bar; set_position(0.75).
  // Success criteria: At 0 the thumb is where the other slider has it at
  // 50, and position() is 0.5. At the maximum, position() is 1 and the
  // right arrow keeps it. The ends of the bar give the minimum and the
  // maximum. set_position(0.75) gives 2^30 (in float).
  // Why it matters: Any limits with minimum <= maximum are allowed; the
  // range was computed in int32 (undefined overflow), which put the thumb
  // off the bar, wrapped the arrow step around and turned the right end
  // into the minimum.
  //
  // Given
  constexpr std::int32_t min = std::numeric_limits<std::int32_t>::min();
  constexpr std::int32_t max = std::numeric_limits<std::int32_t>::max();
  widgets::Slider wide({0, 0, 200, 35}, "wide", "Volume", nullptr, min, max);
  widgets::Slider reference({0, 0, 200, 35}, "reference", "Volume", nullptr, 0,
                            100);
  reference.set_value(50);

  // When
  wide.set_value(0);
  const gfx::Rect middle = wide.thumb_frame();
  const float half = wide.position();
  wide.set_value(max);
  const float full = wide.position();
  wide.key_down(std::string(1, keys::right_arrow));
  const std::int32_t stepped = wide.value();
  const std::int32_t left = wide.value_for_point({9, 0});
  const std::int32_t right = wide.value_for_point({190, 0});
  wide.set_position(0.75F);

  // Then
  EXPECT_EQ(middle, reference.thumb_frame());
  EXPECT_FLOAT_EQ(half, 0.5F);
  EXPECT_FLOAT_EQ(full, 1.0F);
  EXPECT_EQ(stepped, max);
  EXPECT_EQ(left, min);
  EXPECT_EQ(right, max);
  EXPECT_EQ(wide.value(), 1 << 30);
}

TEST(SliderTest, DraggingAndKeysSendModificationsThenTheValue) {
  // What is tested: A slider from 0 to 100 with a message and a
  // modification message: pressed at x 55, dragged to 190 and released;
  // then Home, End pressed and released, and another key released; the
  // limits set to 10 .. 20.
  // Success criteria: Pressing sends a modification with 25, dragging one
  // with 100, releasing the message with 100. Home sends a modification
  // with 0, the key up the message with 0; End likewise 100; a key up
  // without change sends nothing (Haiku sent the message again). New
  // limits move the value into them: 20.
  // Why it matters: Applications follow the value live (the modification
  // message) and act on the final one; both must come as in Haiku.
  //
  // Given
  Target target;
  Window window({0, 0, 300, 100}, "sliders");
  auto* slider = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{0, 0, 200, 35}, "slider", "Volume", pressed(), 0, 100)));
  slider->set_modification_message(std::make_unique<Message>(msg_modified));
  slider->set_target(target.messenger());
  slider->resize_to(200, 35);

  // When
  slider->mouse_down({55, 25});
  slider->mouse_moved({190, 25}, MouseTransit::inside, nullptr);
  slider->mouse_up({190, 25});
  slider->key_down(std::string(1, keys::home));
  slider->key_up(std::string(1, keys::home));
  slider->key_down(std::string(1, keys::end));
  slider->key_up(std::string(1, keys::end));
  slider->key_up(std::string(1, keys::end));
  slider->set_range(10, 20);

  // Then
  EXPECT_EQ(target.values(7),
            (std::vector<std::int32_t>{25, 100, 100, 0, 0, 100, 100}));
  const std::string modified = "looper:" + std::to_string(msg_modified);
  const std::string pressed = "looper:" + std::to_string(msg_pressed);
  EXPECT_EQ(target.received(),
            (std::vector<std::string>{modified, modified, pressed, modified,
                                      pressed, modified, pressed}));
  EXPECT_EQ(slider->value(), 20);
}

TEST(SliderTest, ArrowKeysStepWithinTheLimits) {
  // What is tested: A slider from 0 to 100 at 50 with a key increment
  // of 30: Right, Up, Left three times, Down, an unrelated key; then
  // disabled, Right. Its bar thickness set to 10, 0.3 and 6.6, its
  // snooze amount to 5 and 2 000 000.
  // Success criteria: Right and Up add 30, stopping at 100; Left and Down
  // subtract it, stopping at 0; another key changes nothing; a disabled
  // slider ignores keys. The thickness is rounded and at least 1: 10,
  // 1, 7; the minimum height follows it (12 + thickness + a row of 16).
  // The snooze amount stays within 10 000 .. 1 000 000 microseconds.
  // Why it matters: Sliders are worked with the keyboard as in Haiku;
  // their settings stay within Haiku's bounds.
  //
  // Given
  widgets::Slider slider({0, 0, 200, 35}, "volume", "Volume", nullptr, 0, 100);
  slider.set_value(50);
  slider.set_key_increment_value(30);
  std::vector<std::int32_t> values;
  const auto press = [&](char key) {
    slider.key_down(std::string(1, key));
    values.push_back(slider.value());
  };

  // When
  press(keys::right_arrow);
  press(keys::up_arrow);
  press(keys::left_arrow);
  press(keys::left_arrow);
  press(keys::left_arrow);
  press(keys::left_arrow);
  press(keys::up_arrow);
  press(keys::down_arrow);
  press('x');
  slider.set_enabled(false);
  press(keys::right_arrow);
  slider.set_bar_thickness(10);
  const float thick = slider.bar_thickness();
  const gfx::Size thick_min = slider.min_size();
  slider.set_bar_thickness(0.3F);
  const float thin = slider.bar_thickness();
  slider.set_bar_thickness(6.6F);
  const float rounded = slider.bar_thickness();
  slider.set_snooze_amount(5);
  const std::int32_t shortest = slider.snooze_amount();
  slider.set_snooze_amount(2'000'000);
  const std::int32_t longest = slider.snooze_amount();

  // Then
  EXPECT_EQ(slider.key_increment_value(), 30);
  EXPECT_EQ(values,
            (std::vector<std::int32_t>{80, 100, 70, 40, 10, 0, 30, 0, 0, 0}));
  EXPECT_FLOAT_EQ(thick, 10);
  EXPECT_EQ(thick_min.h, 39);
  EXPECT_FLOAT_EQ(thin, 1);
  EXPECT_FLOAT_EQ(rounded, 7);
  EXPECT_EQ(shortest, 10'000);
  EXPECT_EQ(longest, 1'000'000);
}

TEST(StatusBarTest, SizesFollowHaikusFormula) {
  // What is tested: The sizes of status bars with the placeholder font
  // (ascent 9, descent 3, 7.2 px per character): in a layout with the
  // label "Copying" and the text "file.txt"; in a layout without any text;
  // at a frame without any text; after set_bar_height(10) at the frame.
  // Success criteria: The bar is 9 + 3 + 5 = 17 high, a text row 12 + 6 =
  // 18. With texts ceil(50.4) + ceil(57.6) + 5 = 114 wide and 18 + 17 =
  // 35 high, as pixel counts 115 × 36, maximum width unlimited. Without
  // text in a layout only the bar: 6 × 18. At a frame there is always
  // room for text, as in BeOS: 36 high; with a bar of 10 the frame
  // becomes 18 + 10 + 1 = 29 high.
  // Why it matters: Progress windows are laid out with these sizes.
  //
  // Given
  widgets::StatusBar copying("copying", "Copying");
  widgets::StatusBar empty("empty");
  widgets::StatusBar framed({0, 0, 200, 20}, "framed");

  // When
  copying.set_text("file.txt");
  const gfx::Size framed_preferred = framed.preferred_size();
  framed.set_bar_height(10);

  // Then
  EXPECT_FLOAT_EQ(copying.bar_height(), 17);
  EXPECT_EQ(copying.preferred_size(), (gfx::Size{115, 36}));
  EXPECT_EQ(copying.min_size(), (gfx::Size{115, 36}));
  EXPECT_EQ(copying.max_size(), (gfx::Size{layout::size_unlimited, 36}));
  EXPECT_EQ(empty.preferred_size(), (gfx::Size{6, 18}));
  EXPECT_EQ(framed_preferred, (gfx::Size{6, 36}));
  EXPECT_EQ(framed.frame(), (gfx::Rect{0, 0, 200, 29}));
}

TEST(StatusBarTest, ANewMaximumKeepsTheValueWithinIt) {
  // What is tested: A status bar at 80 of 100 given the maximum 50, then
  // the maximum -10, then the maximum 100 and the value 30.
  // Success criteria: The value goes down to 50, then 0 with the maximum
  // 0; with 100 again it can be set to 30.
  // Why it matters: current_value() promises a value from 0 to
  // max_value(); a lower maximum left it above, and a negative maximum
  // made the range empty (API consistency analysis 2026-12-16T15-02-14, finding
  // 24).
  //
  // Given
  widgets::StatusBar bar("bar");
  bar.update(80);

  // When
  bar.set_max_value(50);
  const float lowered = bar.current_value();
  bar.set_max_value(-10);
  const float negative_max = bar.max_value();
  const float emptied = bar.current_value();
  bar.set_max_value(100);
  bar.update(30);

  // Then
  EXPECT_EQ(lowered, 50);
  EXPECT_EQ(negative_max, 0);
  EXPECT_EQ(emptied, 0);
  EXPECT_EQ(bar.current_value(), 30);
}

// Text metrics whose height the test changes, as another look's fonts do.
class GrowingText : public FixedTextSystem {
 public:
  [[nodiscard]] text::FontHeight height(
      text::FontRole /*role*/) const override {
    return {.ascent = ascent, .descent = 3, .leading = 1};
  }

  float ascent = 9;
};

TEST(StatusBarTest, ItsHeightFollowsTheFontOfTheLook) {
  // What is tested: A status bar 200 wide with a label and one with
  //   set_bar_height(10), then a font 4 higher and msg_look_changed.
  // Success criteria: The bar goes from 17 to 21 and the view with it from 36
  //   to 44, the label and the bar 4 each; the bar height that was set stays
  //   10.
  // Why it matters: Switching the look must be like starting in it (18.7): the
  //   bar kept the height of the first font it was measured with.
  //
  // Given
  GrowingText text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::StatusBar bar({0, 0, 200, 36}, "bar", "Copying");
  widgets::StatusBar own("own", "Copying");
  own.set_bar_height(10);
  const float before = bar.bar_height();
  Message changed(msg_look_changed);
  bar.message_received(&changed);
  const float view_before = bar.bounds().height();

  // When
  text.ascent = 13;
  bar.message_received(&changed);

  // Then
  EXPECT_EQ(before, 17);
  EXPECT_EQ(view_before, 36);
  EXPECT_EQ(bar.bar_height(), 21);
  EXPECT_EQ(bar.bounds().height(), 44);
  EXPECT_EQ(own.bar_height(), 10);
}

TEST(TabViewTest, ItsTabsFollowTheFontOfTheLook) {
  // What is tested: The tab height of a tab view, then with a font 4 higher,
  //   and after set_tab_height(20).
  // Success criteria: 4 more with the new font; 20 when set.
  // Why it matters: As ItsHeightFollowsTheFontOfTheLook; the tabs kept the
  //   height of the font at the view's construction.
  //
  // Given
  GrowingText text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::TabView tabs({0, 0, 200, 100}, "tabs");
  const float before = tabs.tab_height();

  // When
  text.ascent = 13;
  const float after = tabs.tab_height();
  tabs.set_tab_height(20);

  // Then
  EXPECT_EQ(after, before + 4);
  EXPECT_EQ(tabs.tab_height(), 20);
}

TEST(StatusBarTest, FillsNoBackgroundOfItsOwn) {
  // What is tested: The view color of status bars made with both
  // constructors, and the recording of one 200 x 20 at 27 %.
  // Success criteria: Neither has a view color (Haiku's
  // B_TRANSPARENT_COLOR); the recording has no rectangle filled over the
  // whole bar.
  // Why it matters: A status bar draws its texts and bar on its parent's
  // background. With BView's white it was a white rectangle on a gray or
  // dark panel (the macOS look's desktop test, 2026-12-04).
  //
  // Given
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
  const widgets::StatusBar named("named", "Progress: ", " %");
  widgets::StatusBar framed({0, 0, 200, 20}, "framed", "Progress: ", " %");
  framed.set_to(27, {}, "27");

  // When
  const std::string dump = gfx::dump_text(*framed.record_tree(environment));

  // Then
  EXPECT_FALSE(named.view_color().has_value());
  EXPECT_FALSE(framed.view_color().has_value());
  EXPECT_EQ(dump.find("FillRect rect=[0 0 200 20]"), std::string::npos) << dump;
}

TEST(StatusBarTest, ValuesAndMessagesUpdateIt) {
  // What is tested: set_to() beyond both ends, update() with and without
  // texts, reset(), the messages msg_update_status_bar and
  // msg_reset_status_bar, set_bar_color(). Success criteria: Values are kept
  // within 0 .. 100. Update(30, "a") sets the text and keeps the trailing text;
  // Update(10) keeps both. reset() replaces the labels, clears the texts and
  // the value. The update message adds its delta and sets its text, the reset
  // message sets the labels. The bar color is the palette's until one is set.
  // Why it matters: Programs drive the status bar with these calls and
  // messages from their worker threads.
  //
  // Given
  widgets::StatusBar bar("bar", "Label", "Trailing");

  // When / Then
  EXPECT_EQ(bar.bar_color(),
            look::Palette::light().get(look::ColorRole::status_bar));
  bar.set_to(150, "text", "trailing");
  EXPECT_FLOAT_EQ(bar.current_value(), 100);
  bar.set_to(-5, "text", "trailing");
  EXPECT_FLOAT_EQ(bar.current_value(), 0);
  bar.update(30, "a");
  EXPECT_FLOAT_EQ(bar.current_value(), 30);
  EXPECT_EQ(bar.text(), "a");
  EXPECT_EQ(bar.trailing_text(), "trailing");
  bar.update(10);
  EXPECT_FLOAT_EQ(bar.current_value(), 40);
  EXPECT_EQ(bar.text(), "a");
  EXPECT_EQ(bar.trailing_text(), "trailing");

  Message update(msg_update_status_bar);
  ASSERT_TRUE(update.add_float("delta", 25).has_value());
  ASSERT_TRUE(update.add_string("text", "x").has_value());
  bar.message_received(&update);
  EXPECT_FLOAT_EQ(bar.current_value(), 65);
  EXPECT_EQ(bar.text(), "x");
  EXPECT_EQ(bar.trailing_text(), "trailing");

  bar.reset("New", "Labels");
  EXPECT_FLOAT_EQ(bar.current_value(), 0);
  EXPECT_FLOAT_EQ(bar.max_value(), 100);
  EXPECT_EQ(bar.text(), "");
  EXPECT_EQ(bar.trailing_text(), "");
  EXPECT_EQ(bar.label(), "New");

  Message reset(msg_reset_status_bar);
  ASSERT_TRUE(reset.add_string("label", "From").has_value());
  ASSERT_TRUE(reset.add_string("trailing_label", "Message").has_value());
  bar.message_received(&reset);
  EXPECT_EQ(bar.label(), "From");
  EXPECT_EQ(bar.trailing_label(), "Message");

  const gfx::Color red = gfx::Color::from_rgba8(255, 0, 0);
  bar.set_bar_color(red);
  EXPECT_EQ(bar.bar_color(), red);
}

TEST(StatusBarTest, NotANumberKeepsTheValueAndTheBarHeight) {
  // What is tested: A status bar at 40 of 100 with a bar 12 high: set_to()
  // and update() with NaN, each with a new text; set_bar_height() with
  // NaN and with infinity; then update(10) and set_bar_height(20).
  // Success criteria: NaN keeps the value 40 and still sets the texts;
  // NaN and infinity keep the bar height 12. The numbers after them are
  // taken: 50 and 20.
  // Why it matters: NaN, as 0 / 0 gives it for a share of nothing, passed
  // the comparisons that keep the value within 0 .. max_value() and was
  // stored; a bar never recovered from it, since update() adds to the
  // value (ADR-138: NaN keeps the old value).
  //
  // Given
  widgets::StatusBar bar("bar");
  bar.set_to(40);
  bar.set_bar_height(12);
  const float nan = std::numeric_limits<float>::quiet_NaN();

  // When
  bar.set_to(nan, "set", "to");
  const float set = bar.current_value();
  const std::string set_text = bar.text();
  bar.update(nan, "updated");
  const float updated = bar.current_value();
  const std::string updated_text = bar.text();
  bar.set_bar_height(nan);
  const float nan_height = bar.bar_height();
  bar.set_bar_height(std::numeric_limits<float>::infinity());
  const float infinite_height = bar.bar_height();
  bar.update(10);
  bar.set_bar_height(20);

  // Then
  EXPECT_EQ(set, 40);
  EXPECT_EQ(set_text, "set");
  EXPECT_EQ(updated, 40);
  EXPECT_EQ(updated_text, "updated");
  EXPECT_EQ(nan_height, 12);
  EXPECT_EQ(infinite_height, 12);
  EXPECT_EQ(bar.current_value(), 50);
  EXPECT_EQ(bar.bar_height(), 20);
}

TEST(StatusBarTest, ItsOwnTextsAndLabelsCanBeSwapped) {
  // What is tested: A status bar with the labels "Left" and "Right" and
  // the texts "one" and "two", each pair given back the other way round:
  // set_to(30, trailing_text(), text()) and reset(trailing_label(),
  // label()).
  // Success criteria: The texts are swapped: "two" and "one"; then the
  // labels: "Right" and "Left".
  // Why it matters: The arguments are views; the second one pointed into
  // the string the first assignment had just replaced, so both became
  // the same (or freed storage was read for longer strings).
  //
  // Given
  widgets::StatusBar bar("bar", "Left", "Right");
  bar.set_to(10, "one", "two");

  // When
  bar.set_to(30, bar.trailing_text(), bar.text());
  const std::string text = bar.text();
  const std::string trailing_text = bar.trailing_text();
  bar.reset(bar.trailing_label(), bar.label());

  // Then
  EXPECT_EQ(text, "two");
  EXPECT_EQ(trailing_text, "one");
  EXPECT_EQ(bar.label(), "Right");
  EXPECT_EQ(bar.trailing_label(), "Left");
}

TEST(StatusBarTest, ItsTextContrastsWithItsParentAndItsSizeFollowsItsTexts) {
  // What is tested: Status bars 200 × 30 "Busy" on a white and on a black
  //   parent, recorded; set_max_value(200); the trailing text by message; a
  //   message it does not know; a status bar for a layout without texts,
  //   its bar height set to what it is, then to 20, then given a text; its
  //   accessible info into nothing.
  // Success criteria: On white the text is black, on black white. The
  //   maximum is 200. The message's trailing text is taken. Without texts
  //   the layouted bar is as high as its bar, + 1; 20 makes it 21; a
  //   text adds a line (9 + 3 + 6).
  // Why it matters: Haiku's BStatusBar keeps its text readable on any
  //   panel and makes room for texts only when it has some.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const gfx::extension::Caps caps;
  const DrawEnvironment environment{.caps = caps,
                                    .palette = look::Palette::light(),
                                    .text = text,
                                    .scale = 1};
  const auto on = [](View& parent, gfx::Color color) {
    parent.set_view_color(color);
    return dynamic_cast<widgets::StatusBar*>(
        parent.add_child(std::make_unique<widgets::StatusBar>(
            gfx::Rect{0, 0, 200, 30}, "bar", "Busy")));
  };
  View white({0, 0, 300, 50}, "white", follow_left_top, ViewFlag::will_draw);
  View black({0, 0, 300, 50}, "black", follow_left_top, ViewFlag::will_draw);
  widgets::StatusBar* on_white = on(white, {1, 1, 1, 1});
  widgets::StatusBar* on_black = on(black, {0, 0, 0, 1});
  widgets::StatusBar layouted("layouted");

  // When
  const std::string white_dump =
      gfx::dump_text(*on_white->record_tree(environment));
  const std::string black_dump =
      gfx::dump_text(*on_black->record_tree(environment));
  on_white->set_max_value(200);
  Message update(msg_update_status_bar);
  (void)update.add_string("trailing_text", "of 3");
  on_white->message_received(&update);
  Message other(four_char_code("OTHR"));
  on_white->message_received(&other);
  const float bare = layouted.preferred_size().h;
  const float bar_height = layouted.bar_height();
  layouted.set_bar_height(layouted.bar_height());
  layouted.set_bar_height(20);
  const float taller = layouted.preferred_size().h;
  layouted.set_text("1");
  const float with_text = layouted.preferred_size().h;
  layouted.get_accessible_info(nullptr);

  // Then
  EXPECT_NE(white_dump.find("color=(0 0 0 1) glyphs="), std::string::npos)
      << white_dump;
  EXPECT_NE(black_dump.find("color=(1 1 1 1) glyphs="), std::string::npos)
      << black_dump;
  EXPECT_FLOAT_EQ(on_white->max_value(), 200);
  EXPECT_EQ(on_white->trailing_text(), "of 3");
  EXPECT_EQ(bare, bar_height + 1);
  EXPECT_EQ(taller, 20 + 1);
  EXPECT_EQ(with_text, 9 + 3 + 6 + 20 + 1);
}

}  // namespace
