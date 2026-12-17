/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// TextField beyond the forms of text_control_test.cpp: its sizes without a
// layout, its layout items, the colors of an invalid field, assistive
// technology, scripting and the clipboard.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// The fixed text system (7 pixels a byte, lines of 14) while it lives.
class FixedText {
 public:
  FixedText() { text::TextSystem::set_default(&text_); }
  ~FixedText() { text::TextSystem::set_default(nullptr); }
  FixedText(const FixedText&) = delete;
  FixedText& operator=(const FixedText&) = delete;
  FixedText(FixedText&&) = delete;
  FixedText& operator=(FixedText&&) = delete;

 private:
  test::FixedTextSystem text_;
};

// The selection of \a view as a pair.
std::pair<std::int32_t, std::int32_t> selection(const widgets::TextView& view) {
  std::int32_t start = -1;
  std::int32_t end = -1;
  view.get_selection(&start, &end);
  return {start, end};
}

TEST(TextFieldTest, ItSizesItselfWithoutALayout) {
  // What is tested: The constructor for a layout without a name, with
  //   "Name:" and "abc"; text_length(); get_preferred_size() and
  //   resize_to_preferred() of a control of 200 × 30 at a frame with
  //   "Name:" and of one without a label; max_size(); layout_alignment().
  // Success criteria: The text is 3 bytes long. With a label the preferred
  //   width is the minimum (the label, its spacing and the text view's
  //   three lines' heights); after resize_to_preferred() the divider is
  //   the label's width plus 2 (5 * 7 + 2 = 37). Without a label the
  //   control keeps its width (200) and its divider is 0. Its height is
  //   the minimum (20); the maximum width is unlimited; the alignment
  //   left and middle.
  // Why it matters: Haiku's code sizes text controls with
  //   ResizeToPreferred() and asks their sizes.
  //
  // Given
  const FixedText fixed;
  const widgets::TextField for_layout("Name:", "abc", nullptr);
  widgets::TextField labeled({0, 0, 200, 30}, "labeled", "Name:", "abc",
                             nullptr);
  widgets::TextField unlabeled({0, 0, 200, 30}, "unlabeled", "", "abc",
                               nullptr);

  // When
  const std::int32_t length = for_layout.text_length();
  float labeled_width = 0;
  float labeled_height = 0;
  labeled.get_preferred_size(&labeled_width, &labeled_height);
  float unlabeled_width = 0;
  unlabeled.get_preferred_size(&unlabeled_width, nullptr);
  labeled.resize_to_preferred();
  unlabeled.resize_to_preferred();
  const gfx::Size max = labeled.max_size();
  const layout::Alignment alignment = labeled.layout_alignment();

  // Then
  EXPECT_EQ(length, 3);
  EXPECT_EQ(labeled_width, labeled.min_size().w);
  EXPECT_EQ(labeled_height, 20);
  EXPECT_EQ(unlabeled_width, 200);
  EXPECT_EQ(labeled.divider(), 37);
  EXPECT_EQ(labeled.bounds().width(), labeled_width);
  EXPECT_EQ(unlabeled.divider(), 0);
  EXPECT_EQ(unlabeled.bounds().width(), 200);
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(alignment.horizontal, layout::HorizontalAlignment::left);
  EXPECT_EQ(alignment.vertical, layout::VerticalAlignment::middle);
}

TEST(TextFieldTest, AlignmentsAreKeptAndReported) {
  // What is tested: set_alignment(center, right), then get_alignment()
  //   asking for both and for one at a time.
  // Success criteria: The label is centered, the text view aligned right.
  // Why it matters: Forms align numbers to the right and labels as they
  //   like (Haiku's SetAlignment()).
  //
  // Given
  const FixedText fixed;
  widgets::TextField field({0, 0, 200, 30}, "field", "Name:", "abc", nullptr);

  // When
  field.set_alignment(layout::HorizontalAlignment::center,
                      layout::HorizontalAlignment::right);
  layout::HorizontalAlignment label = layout::HorizontalAlignment::left;
  layout::HorizontalAlignment text = layout::HorizontalAlignment::left;
  field.get_alignment(&label, &text);
  layout::HorizontalAlignment label_only = layout::HorizontalAlignment::left;
  field.get_alignment(&label_only, nullptr);
  layout::HorizontalAlignment text_only = layout::HorizontalAlignment::left;
  field.get_alignment(nullptr, &text_only);

  // Then
  EXPECT_EQ(label, layout::HorizontalAlignment::center);
  EXPECT_EQ(text, layout::HorizontalAlignment::right);
  EXPECT_EQ(label_only, layout::HorizontalAlignment::center);
  EXPECT_EQ(text_only, layout::HorizontalAlignment::right);
}

// Hue (0 to 1), saturation and lightness of \a color.
std::array<float, 3> hsl(const gfx::Color& color) {
  const float max_c = std::max({color.r, color.g, color.b});
  const float min_c = std::min({color.r, color.g, color.b});
  const float l = (max_c + min_c) / 2;
  if (max_c == min_c) {
    return {0, 0, l};
  }
  const float d = max_c - min_c;
  const float s = l > 0.5F ? d / (2 - max_c - min_c) : d / (max_c + min_c);
  float h = 0;
  if (max_c == color.r) {
    h = std::fmod(((color.g - color.b) / d) + 6.0F, 6.0F);
  } else if (max_c == color.g) {
    h = ((color.b - color.r) / d) + 2;
  } else {
    h = ((color.r - color.g) / d) + 4;
  }
  return {h / 6, s, l};
}

TEST(TextFieldTest, AnInvalidFieldTakesTheHueOfTheFailureColor) {
  // What is tested: mark_as_invalid(true) on a text control while the
  //   application's failure color is green, blue, purple, cyan, crimson
  //   and gray in
  //   turn (Palette::set_current()), on Haiku's white document background;
  //   then mark_as_invalid(false).
  // Success criteria: The text view's background takes the hue and
  //   saturation of the failure color with the document background's
  //   lightness, kept at most 0.95 (a light tint); for gray it is gray of
  //   that lightness. Valid again, it is the document background.
  // Why it matters: An invalid field is tinted in the failure color, light
  //   enough to read its text (Haiku's MarkAsInvalid()).
  //
  // Given
  const FixedText fixed;
  widgets::TextField field({0, 0, 200, 30}, "field", "Name:", "abc", nullptr);
  const auto tinted = [&field](const gfx::Color& failure) {
    look::Palette palette = look::Palette::get_default();
    palette.set(look::ColorRole::failure, failure);
    look::Palette::set_current(palette);
    field.mark_as_invalid(false);
    field.mark_as_invalid(true);
    return field.text_view()->view_color().value_or(gfx::Color{0, 0, 0, 0});
  };
  const std::array<gfx::Color, 5> failures = {
      gfx::Color::from_rgba8(0, 200, 0), gfx::Color::from_rgba8(0, 0, 200),
      gfx::Color::from_rgba8(200, 0, 255), gfx::Color::from_rgba8(0, 200, 200),
      gfx::Color::from_rgba8(200, 0, 100)};

  // When
  std::vector<gfx::Color> colors;
  colors.reserve(failures.size());
  for (const gfx::Color& failure : failures) {
    colors.push_back(tinted(failure));
  }
  const gfx::Color gray = tinted(gfx::Color::from_rgba8(128, 128, 128));
  field.mark_as_invalid(false);
  const gfx::Color valid =
      field.text_view()->view_color().value_or(gfx::Color{0, 0, 0, 0});
  look::Palette::set_current(look::Palette::get_default());

  // Then
  for (std::size_t i = 0; i < failures.size(); i++) {
    const auto expected = hsl(failures.at(i));
    const auto got = hsl(colors.at(i));
    EXPECT_NEAR(got[0], expected[0], 1e-3F) << i;
    EXPECT_NEAR(got[1], expected[1], 1e-3F) << i;
    EXPECT_NEAR(got[2], 0.95F, 1e-3F) << i;
  }
  EXPECT_NEAR(gray.r, 0.95F, 1e-3F);
  EXPECT_NEAR(gray.g, 0.95F, 1e-3F);
  EXPECT_NEAR(gray.b, 0.95F, 1e-3F);
  EXPECT_EQ(valid, look::Palette::get_default().get(
                       look::ColorRole::document_background));
}

TEST(TextFieldTest, LayoutItemsOutliveTheirControlSafely) {
  // What is tested: A text control for a layout with "Name:": its label
  //   and text view layout items made twice; set_visible() on them; then
  //   the control destroyed while the items are kept; a control without a
  //   label: its label item's minimum size.
  // Success criteria: Each item is made once (the second request gives
  //   nothing); they are visible while the control is and cannot be
  //   hidden through set_visible(). After the control is gone they are
  //   invisible and of size 0 × 0, not touching it. Without a label the
  //   label item takes no room.
  // Why it matters: Layouts may hold the items a little longer than the
  //   control (Haiku's BTextControl::~BTextControl() tells them).
  //
  // Given
  const FixedText fixed;
  auto field =
      std::make_unique<widgets::TextField>("field", "Name:", "", nullptr);
  widgets::TextField unlabeled("unlabeled", "", "", nullptr);

  // When
  std::unique_ptr<layout::LayoutItem> label = field->create_label_layout_item();
  const bool label_again = field->create_label_layout_item() != nullptr;
  std::unique_ptr<layout::LayoutItem> text =
      field->create_text_view_layout_item();
  const bool text_again = field->create_text_view_layout_item() != nullptr;
  label->set_visible(false);
  text->set_visible(false);
  const bool label_visible = label->is_visible();
  const bool text_visible = text->is_visible();
  const gfx::Size label_size = label->min_size();
  field.reset();
  const gfx::Size gone_label = label->min_size();
  const gfx::Size gone_text = text->min_size();
  const bool gone_visible = label->is_visible() || text->is_visible();
  const gfx::Size no_label = unlabeled.create_label_layout_item()->min_size();

  // Then
  EXPECT_FALSE(label_again);
  EXPECT_FALSE(text_again);
  EXPECT_TRUE(label_visible);
  EXPECT_TRUE(text_visible);
  EXPECT_GT(label_size.w, 0);
  EXPECT_EQ(gone_label, (gfx::Size{0, 0}));
  EXPECT_EQ(gone_text.h, 0);
  EXPECT_FALSE(gone_visible);
  EXPECT_EQ(no_label, (gfx::Size{0, 0}));
}

TEST(TextFieldTest, InAGroupItPlacesItsTextViewRightOfTheLabel) {
  // What is tested: A text control "Name:" added to a horizontal group of
  //   a window of 300 × 100 as one view (not as two layout items); a text
  //   control whose text view item alone is in a group.
  // Success criteria: Laid out as one view, the divider is the label's
  //   width plus the look's label spacing, and the text view begins right
  //   of it. With only the text view item, the divider is 0.
  // Why it matters: A text control in a group without a grid still shows
  //   its label left of the field (Haiku's DoLayout()).
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "group");
  Window items_window({0, 0, 300, 100}, "items");
  auto* group = dynamic_cast<layout::GroupLayout*>(items_window.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal)));
  ASSERT_NE(group, nullptr);

  // When
  layout::builder::Group<>(&window).add(
      std::make_unique<widgets::TextField>("name", "Name:", "", nullptr));
  window.layout(false);
  auto* items = dynamic_cast<widgets::TextField*>(items_window.add_child(
      std::make_unique<widgets::TextField>("items", "Name:", "", nullptr)));
  ASSERT_NE(items, nullptr);
  (void)group->add_item(items->create_text_view_layout_item(), 1.0F);
  items_window.layout(false);

  // Then
  auto* field = dynamic_cast<widgets::TextField*>(window.find_view("name"));
  ASSERT_NE(field, nullptr);
  EXPECT_GT(field->divider(), 35);
  EXPECT_GE(field->text_view()->frame().x0, field->divider());
  EXPECT_EQ(items->divider(), 0);
}

TEST(TextFieldTest, FocusingTwiceChangesNothing) {
  // What is tested: A text control "abc" in a window that is not running:
  //   make_focus(true) twice on the control and on its text view; a mouse
  //   press on the control while its text view has the focus;
  //   make_focus(false) twice; get_preferred_size() of the height only.
  // Success criteria: The first make_focus(true) focuses the text view and
  //   selects all the text (0 to 3); focusing again, directly or by the
  //   mouse, keeps that. make_focus(false) takes the focus away once. The
  //   height alone is the minimum height (20).
  // Why it matters: Ported code focuses controls without asking whether
  //   they have the focus; a selection must not be reset by it.
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "form");
  auto* field = dynamic_cast<widgets::TextField*>(
      window.add_child(std::make_unique<widgets::TextField>(
          gfx::Rect{0, 0, 200, 30}, "field", "Name:", "abc", nullptr)));
  ASSERT_NE(field, nullptr);
  widgets::TextView* text = field->text_view();

  // When
  field->make_focus(true);
  const bool focused = text->is_focus();
  field->make_focus(true);
  text->make_focus(true);
  field->mouse_down({5, 5});
  std::int32_t start = -1;
  std::int32_t end = -1;
  text->get_selection(&start, &end);
  field->make_focus(false);
  field->make_focus(false);
  const bool unfocused = !text->is_focus();
  float height = 0;
  field->get_preferred_size(nullptr, &height);

  // Then
  EXPECT_TRUE(focused);
  EXPECT_EQ(start, 0);
  EXPECT_EQ(end, 3);
  EXPECT_TRUE(unfocused);
  EXPECT_EQ(height, 20);
}

TEST(TextFieldTest, EnterSelectsTheTextAndOtherKeysEditIt) {
  // What is tested: A focused text control "abc" with a modification
  //   message, in a window that is not running: a key without bytes;
  //   Enter; "x" typed at the end; Backspace; "y" typed; Enter; the focus
  //   taken away.
  // Success criteria: The empty key changes nothing; Enter selects all
  //   the text (0 to 3, then 0 to 4 after "abcy"); typing and Backspace
  //   edit the field ("abcx", "abc", "abcy"). The field keeps its text
  //   when it loses the focus.
  // Why it matters: Enter confirms a field and selects its text for the
  //   next entry (Haiku's _BTextInput_::KeyDown()).
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "form");
  auto* field = dynamic_cast<widgets::TextField*>(
      window.add_child(std::make_unique<widgets::TextField>(
          gfx::Rect{0, 0, 200, 30}, "field", "Name:", "abc",
          std::make_unique<Message>(1))));
  ASSERT_NE(field, nullptr);
  field->set_modification_message(std::make_unique<Message>(2));
  widgets::TextView* text = field->text_view();
  field->make_focus(true);

  // When
  text->select(1, 1);
  text->key_down("");
  const auto after_nothing =
      std::pair(std::string(field->text()), selection(*text));
  text->key_down("\n");
  const auto after_enter = selection(*text);
  text->select(3, 3);
  text->key_down("x");
  const std::string typed(field->text());
  text->key_down(std::string(1, keys::backspace));
  const std::string erased(field->text());
  text->key_down("y");
  text->key_down("\n");
  const auto after_second_enter = selection(*text);
  field->make_focus(false);

  // Then
  EXPECT_EQ(after_nothing.first, "abc");
  EXPECT_EQ(after_nothing.second, std::pair(1, 1));
  EXPECT_EQ(after_enter, std::pair(0, 3));
  EXPECT_EQ(typed, "abcx");
  EXPECT_EQ(erased, "abc");
  EXPECT_EQ(after_second_enter, std::pair(0, 4));
  EXPECT_EQ(field->text(), "abcy");
}

// A text control that counts how often it is invoked with its own message.
class Counting : public widgets::TextField {
 public:
  using TextField::TextField;
  std::expected<void, Error> invoke(const Message* message) override {
    if (message == nullptr) {
      invoked++;
    }
    return TextField::invoke(message);
  }
  int invoked = 0;
};

// A text control that counts how often it is invoked with its modification
// message.
class ModificationCounting : public widgets::TextField {
 public:
  using TextField::TextField;
  std::expected<void, Error> invoke(const Message* message) override {
    if (message != nullptr && message == modification_message()) {
      modified++;
    }
    return TextField::invoke(message);
  }
  int modified = 0;
};

TEST(TextFieldTest, SetTextSendsNoModificationMessage) {
  // What is tested: A focused text control "abc" with a modification
  //   message: set_text() with "new", then "x" typed.
  // Success criteria: set_text() invokes nothing; typing invokes the
  //   modification message once.
  // Why it matters: ADR-140: a value setter sends no message, user input
  //   does. set_text() sent the modification message twice, for the
  //   deletion and for the insertion (API consistency finding 25).
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "form");
  auto* field = dynamic_cast<ModificationCounting*>(
      window.add_child(std::make_unique<ModificationCounting>(
          gfx::Rect{0, 0, 200, 30}, "field", "Name:", "abc",
          std::make_unique<Message>(1))));
  ASSERT_NE(field, nullptr);
  field->set_modification_message(std::make_unique<Message>(2));
  field->make_focus(true);

  // When
  field->set_text("new");
  const int after_set = field->modified;
  field->text_view()->select(3, 3);
  field->text_view()->key_down("x");

  // Then
  EXPECT_EQ(after_set, 0);
  EXPECT_EQ(field->modified, 1);
  EXPECT_EQ(field->text(), "newx");
}

TEST(TextFieldTest, AnUnchangedTextIsConfirmedOnce) {
  // What is tested: A text control "abc" in a window that is not running:
  //   Enter before it has the focus; then focused: Enter; "x" typed at the
  //   end, Enter, Enter again; then the focus taken away.
  // Success criteria: Enter without the focus invokes it (1: no text was
  //   confirmed before). Enter on the text the control had when it got the
  //   focus does not (1); after "x" Enter invokes it once more (2); the
  //   second Enter and losing the focus with the same text do not (2).
  // Why it matters: The application hears of a text once when the user
  //   confirms a change, not again for every Enter or focus change
  //   (Haiku's _BTextInput_ keeps the previous text).
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "form");
  auto* field =
      dynamic_cast<Counting*>(window.add_child(std::make_unique<Counting>(
          gfx::Rect{0, 0, 200, 30}, "field", "Name:", "abc",
          std::make_unique<Message>(1))));
  ASSERT_NE(field, nullptr);
  widgets::TextView* text = field->text_view();

  // When
  text->key_down("\n");
  const int unfocused = field->invoked;
  field->make_focus(true);
  text->key_down("\n");
  const int unchanged = field->invoked;
  text->select(3, 3);
  text->key_down("x");
  text->key_down("\n");
  const int changed = field->invoked;
  text->key_down("\n");
  field->make_focus(false);

  // Then
  EXPECT_EQ(unfocused, 1);
  EXPECT_EQ(unchanged, 1);
  EXPECT_EQ(changed, 2);
  EXPECT_EQ(field->invoked, 2);
  EXPECT_EQ(field->text(), "abcx");
}

TEST(TextFieldTest, ItsLayoutItemsPlaceItAndItsTextView) {
  // What is tested: A text control "Name:" for a layout: its text view
  //   item given the frame (60, 0, 200, 20) before a label item exists;
  //   then its label item given (0, 0, 50, 20); then set_divider(30). A
  //   text control made without the navigable flag; one with a layout of
  //   its own, laid out.
  // Success criteria: With the text view item alone the control takes its
  //   frame (from x 60) and has no divider. With the label item it spans
  //   both (from x 0, 200 wide), the divider where the text view item
  //   begins (60). The divider set afterwards is kept (30), but the text
  //   view stays where its item is (from x 60). The control made without
  //   the navigable flag gives none to its text view (the other's text
  //   view is navigable, the control itself not). With a layout of its own
  //   the layout places the text view (from x 0, no longer after the
  //   label).
  // Why it matters: In a grid the label and the field are placed in
  //   separate cells (Haiku's BTextControl::CreateTextViewLayoutItem()).
  //
  // Given
  const FixedText fixed;
  widgets::TextField field("field", "Name:", "abc", nullptr);
  const widgets::TextField plain({0, 0, 200, 30}, "plain", "Name:", "abc",
                                 nullptr, follow_left_top, ViewFlag::will_draw);
  widgets::TextField own("own", "Name:", "abc", nullptr);
  const gfx::Rect own_text = own.text_view()->frame();

  // When
  std::unique_ptr<layout::LayoutItem> text =
      field.create_text_view_layout_item();
  text->set_frame({60, 0, 200, 20});
  const gfx::Rect alone = field.frame();
  const float alone_divider = field.divider();
  std::unique_ptr<layout::LayoutItem> label = field.create_label_layout_item();
  label->set_frame({0, 0, 50, 20});
  const gfx::Rect both = field.frame();
  const float both_divider = field.divider();
  field.set_divider(30);
  (void)own.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::horizontal));
  own.layout(true);

  // Then
  EXPECT_EQ(alone.x0, 60);
  EXPECT_EQ(alone_divider, 0);
  EXPECT_EQ(both.x0, 0);
  EXPECT_EQ(both.width(), 200);
  EXPECT_EQ(both_divider, 60);
  EXPECT_EQ(field.divider(), 30);
  EXPECT_GE(field.text_view()->frame().x0, 60);
  EXPECT_FALSE(plain.text_view()->flags().has(ViewFlag::navigable));
  EXPECT_TRUE(field.text_view()->flags().has(ViewFlag::navigable));
  EXPECT_FALSE(field.flags().has(ViewFlag::navigable));
  EXPECT_GT(own_text.x0, 0);
  EXPECT_EQ(own.text_view()->frame().x0, 0);
}

TEST(TextFieldTest, AssistiveTechnologyMeetsTheFieldsState) {
  // What is tested: perform_accessible_action() on a text control: an
  //   unknown action (expand); set_value without "value"; set_value "x"
  //   while its text view has the focus; set_value with the text view
  //   read-only; any action while the control is disabled;
  //   get_accessible_info() of the read-only and the disabled control, and
  //   into nullptr; get_accessible_items() into nullptr.
  // Success criteria: Expand is not supported, a missing value an invalid
  //   argument; with the focus the new text is taken as the field's
  //   initial text and selected (all of "x"). A read-only text view is not
  //   supported, so is everything on a disabled control. The read-only
  //   control is announced read-only; the disabled one not focusable.
  // Why it matters: Screen readers must learn what a field cannot do and
  //   why.
  //
  // Given
  const FixedText fixed;
  Window window({0, 0, 300, 100}, "form");
  auto* field = dynamic_cast<widgets::TextField*>(
      window.add_child(std::make_unique<widgets::TextField>(
          gfx::Rect{0, 0, 200, 30}, "field", "Name:", "abc", nullptr)));
  field->text_view()->make_focus(true);
  const Message none;
  Message x_value;
  (void)x_value.add_string("value", "x");
  using accessibility::AccessibleAction;

  // When
  const auto expand =
      field->perform_accessible_action(AccessibleAction::expand, none);
  const auto missing =
      field->perform_accessible_action(AccessibleAction::set_value, none);
  const auto focused =
      field->perform_accessible_action(AccessibleAction::set_value, x_value);
  std::int32_t start = -1;
  std::int32_t end = -1;
  field->text_view()->get_selection(&start, &end);
  field->text_view()->make_editable(false);
  const auto read_only =
      field->perform_accessible_action(AccessibleAction::set_value, x_value);
  accessibility::AccessibleInfo read_only_info;
  field->get_accessible_info(&read_only_info);
  field->get_accessible_info(nullptr);
  field->get_accessible_items(nullptr);
  field->set_enabled(false);
  const auto disabled =
      field->perform_accessible_action(AccessibleAction::focus, none);
  accessibility::AccessibleInfo disabled_info;
  field->get_accessible_info(&disabled_info);

  // Then
  ASSERT_FALSE(expand.has_value());
  EXPECT_EQ(expand.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(focused.has_value());
  EXPECT_EQ(field->text(), "x");
  EXPECT_EQ(start, 0);
  EXPECT_EQ(end, 1);
  ASSERT_FALSE(read_only.has_value());
  EXPECT_EQ(read_only.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(
      read_only_info.states.has(accessibility::AccessibleState::read_only));
  ASSERT_FALSE(disabled.has_value());
  EXPECT_EQ(disabled.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(
      disabled_info.states.has(accessibility::AccessibleState::focusable));
}

TEST(TextFieldTest, AFieldWithoutLabelOrSelectionDrawsAndTellsSo) {
  // What is tested: A text control without a label holding "abc", in no
  //   window, focused and drawn; its text view made unselectable, then
  //   get_accessible_info() of the control, and of the text view into
  //   nullptr.
  // Success criteria: The drawing has the text's three glyphs and no
  //   other glyph run (no label); the accessible info offers no
  //   set_text_selection, but still replace_selected_text and set_value
  //   (the text stays editable). Without a window the text view cannot
  //   hold the focus (it has none, and nothing fails).
  // Why it matters: Fields beside their own labels have none; assistive
  //   technology must only offer what the text can do.
  //
  // Given
  const FixedText fixed;
  widgets::TextField field({0, 0, 200, 30}, "field", "", "abc", nullptr);
  field.make_focus(true);
  field.text_view()->make_selectable(false);

  // When
  const gfx::extension::Caps caps;
  const std::string dump = gfx::dump_text(
      *field.record_tree({.caps = caps,
                          .palette = look::Palette::get_default(),
                          .text = text::TextSystem::get_default(),
                          .scale = 1}));
  accessibility::AccessibleInfo info;
  field.get_accessible_info(&info);
  field.text_view()->get_accessible_info(nullptr);

  // Then
  EXPECT_EQ(dump.find("DrawGlyphRun"), dump.rfind("DrawGlyphRun")) << dump;
  EXPECT_NE(dump.find("glyphs=97@"), std::string::npos) << dump;
  EXPECT_FALSE(
      info.actions.has(accessibility::AccessibleAction::set_text_selection));
  EXPECT_TRUE(
      info.actions.has(accessibility::AccessibleAction::replace_selected_text));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::set_value));
  EXPECT_FALSE(field.text_view()->is_focus());
}

TEST(TextFieldTest, ScriptingNeedsData) {
  // What is tested: get_supported_suites() into nullptr; a set_property of
  //   "Text" without "data", sent to the control in a running window.
  // Success criteria: The suites need a message (invalid argument); the
  //   set_property without data leaves the text ("abc").
  // Why it matters: Scripting tools send malformed requests; the control
  //   must not take them as an empty text.
  //
  // Given
  const FixedText fixed;
  widgets::TextField field({0, 0, 200, 30}, "field", "Name:", "abc", nullptr);
  Message set(msg_set_property);
  (void)set.add_specifier("Text");

  // When
  const auto suites = field.get_supported_suites(nullptr);
  field.message_received(&set);

  // Then
  ASSERT_FALSE(suites.has_value());
  EXPECT_EQ(suites.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(field.text(), "abc");
}

TEST(TextFieldTest, PastedLineBreaksBecomeSpaces) {
  // What is tested: In a running window, "a\r\nb" on the system clipboard
  //   pasted (Command+V) into a focused text control; Enter in the control
  //   after it is disabled.
  // Success criteria: The field holds one line, "a  b" (each line break
  //   character a space). Enter in a disabled control does nothing: its
  //   text is not selected as after Enter in an enabled one (the caret
  //   stays at 4).
  // Why it matters: A text control is one line; pasted text from a
  //   document must not break it (Haiku's _BTextInput_).
  //
  // Given
  const test::TestEnvironment environment;
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-text-field-paste-test");
  test::Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 200}, "Form",
                                        WindowLook::titled);
  (void)owned->use_backend(std::make_unique<test::PixelBackend>());
  (void)owned->add_child(std::make_unique<widgets::TextField>(
      gfx::Rect{10, 10, 210, 30}, "field", "Name:", "",
      std::make_unique<Message>(1)));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const test::WindowRef ref = driver.window("Form");
  ASSERT_TRUE(driver.click(ref.find("field")).has_value());
  Clipboard& clipboard = Clipboard::system();
  if (clipboard.lock()) {
    (void)clipboard.clear();
    const std::string pasted = "a\r\nb";
    (void)clipboard.data()->add_data(
        "text/plain", TypeCode::mime,
        std::as_bytes(std::span(pasted.data(), pasted.size())));
    (void)clipboard.commit();
    clipboard.unlock();
  }

  // When
  ASSERT_TRUE(driver.key('v', Modifier::command).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string field_text = ref.find("field").text();
  (void)ref.find("field").run([](View& view) {
    dynamic_cast<widgets::TextField&>(view).set_enabled(false);
  });
  ASSERT_TRUE(driver.key(keys::enter).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t start = -1;
  std::int32_t end = -1;
  (void)ref.find("field").run([&start, &end](View& view) {
    dynamic_cast<widgets::TextField&>(view).text_view()->get_selection(&start,
                                                                       &end);
  });
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(field_text, "a  b");
  EXPECT_EQ(start, 4);
  EXPECT_EQ(end, 4);
}

}  // namespace
