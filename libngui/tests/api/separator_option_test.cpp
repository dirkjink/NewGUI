/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/option_control.hpp>
#include <libngui/widgets/option_pop_up.hpp>
#include <libngui/widgets/separator.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_chosen = four_char_code("CHSN");

TEST(SeparatorViewTest, SizesFollowTheLabelAndTheLine) {
  // What is tested: With the fixed text system (7 pixels a byte, ascent
  // 9, descent 3): horizontal separators without a label (plain, fancy,
  // none) and with "Options"; a vertical one with "V"; one with a label
  // view (a string view "abc") at 200 × 20, laid out; the label taken away
  // again.
  // Success criteria: Without a label 10 wide (5 at each end) and as high
  // as the line (1, 2, 0 pixels); with "Options" 49 + 10 wide and 13 high
  // (9 + 3 + 1); max_size() unlimited along the line only. The vertical
  // one is 7 wide (upright, not turned) and 13 + 10 high, unlimited in
  // height. The label view is centered at its maximum size between 5
  // pixels from each end; set_label() with no view gives it back.
  // Why it matters: Haiku's GetPreferredSize() and DoLayout(), in pixel
  // counts.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Separator plain(layout::Orientation::horizontal, BorderStyle::plain);
  widgets::Separator fancy(layout::Orientation::horizontal, BorderStyle::fancy);
  widgets::Separator none(layout::Orientation::horizontal, BorderStyle::none);
  widgets::Separator labeled("Options");
  widgets::Separator vertical("V", layout::Orientation::vertical);
  auto label = std::make_unique<widgets::Label>("label", "abc");
  label->set_explicit_max_size({30, 14});
  View* label_view = label.get();
  widgets::Separator with_view(std::move(label));

  // When
  float width = 0;
  float height = 0;
  plain.get_preferred_size(&width, &height);
  const gfx::Size fancy_size = fancy.preferred_size();
  const gfx::Size none_size = none.preferred_size();
  const gfx::Size labeled_size = labeled.preferred_size();
  const gfx::Size labeled_max = labeled.max_size();
  const gfx::Size vertical_size = vertical.preferred_size();
  const gfx::Size vertical_max = vertical.max_size();
  with_view.resize_to(200, 20);
  with_view.layout(true);
  const gfx::Rect label_frame = label_view->frame();
  const std::unique_ptr<View> taken =
      with_view.set_label(std::unique_ptr<View>());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(width, 10);
  EXPECT_EQ(height, 1);
  EXPECT_EQ(fancy_size, (gfx::Size{10, 2}));
  EXPECT_EQ(none_size, (gfx::Size{10, 0}));
  EXPECT_EQ(labeled_size, (gfx::Size{59, 13}));
  EXPECT_EQ(labeled_max, (gfx::Size{layout::size_unlimited, 13}));
  EXPECT_EQ(vertical_size, (gfx::Size{7, 23}));
  EXPECT_EQ(vertical_max, (gfx::Size{7, layout::size_unlimited}));
  EXPECT_EQ(label_frame, (gfx::Rect{85, 3, 115, 17}));
  EXPECT_EQ(taken.get(), label_view);
  EXPECT_EQ(with_view.label_view(), nullptr);
}

TEST(SeparatorViewTest, ALabelNamesItForAssistiveTechnology) {
  // What is tested: The accessible info of a separator with the label
  // "Options" and of one without.
  // Success criteria: With the label: role label, named "Options";
  // without: not exposed (role none).
  // Why it matters: A labeled separator heads a part of a window; a bare
  // line is decoration a screen reader should skip.
  //
  // Given
  const widgets::Separator labeled("Options");
  const widgets::Separator bare(layout::Orientation::horizontal);

  // When
  accessibility::AccessibleInfo labeled_info;
  labeled.get_accessible_info(&labeled_info);
  accessibility::AccessibleInfo bare_info;
  bare.get_accessible_info(&bare_info);

  // Then
  EXPECT_EQ(labeled_info.role, accessibility::AccessibleRole::label);
  EXPECT_EQ(labeled_info.name, "Options");
  EXPECT_EQ(bare_info.role, accessibility::AccessibleRole::none);
}

// Where the first text of \a view, recorded anew, is drawn.
gfx::Point label_origin(View& view) {
  static const std::regex origin(R"(origin=\(([-0-9.]+) ([-0-9.]+)\))");
  view.invalidate();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const std::string dump = gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
  std::smatch match;
  if (!std::regex_search(dump, match, origin)) {
    return {-1000, -1000};
  }
  return {std::stof(match[1].str()), std::stof(match[2].str())};
}

TEST(SeparatorViewTest, TheAlignmentPlacesTheLabelAndTheSettersKeepTheirState) {
  // What is tested: With the fixed text system, a horizontal separator 200
  //   × 20 "Options" (49 wide) aligned left, right and center; a vertical
  //   one 20 × 200 "V" aligned top and bottom; the setters, each also with
  //   the value it has; a separator made with a name and a label view (a
  //   label "abc"): its preferred size; laid out at 200 × 20 and drawn;
  //   its accessible info into nothing.
  // Success criteria: The label begins 5 from the left end, ends 5 from
  //   the right end, or is centered (75); upright it begins 5 from the top
  //   (baseline 14) or ends 5 above the bottom (baseline 191). The getters
  //   give what was set. The label view decides the preferred size: its
  //   own, 10 longer for the line's ends; drawn, the line is clipped
  //   around the label view.
  // Why it matters: Haiku's BSeparatorView places its label by the
  //   alignment, at either end or in the middle.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Separator line("Options");
  line.resize_to(200, 20);
  widgets::Separator upright("V", layout::Orientation::vertical);
  upright.resize_to(20, 200);
  const layout::Alignment left{.horizontal = layout::HorizontalAlignment::left,
                               .vertical = layout::VerticalAlignment::top};
  const layout::Alignment right{
      .horizontal = layout::HorizontalAlignment::right,
      .vertical = layout::VerticalAlignment::bottom};
  const layout::Alignment center{
      .horizontal = layout::HorizontalAlignment::center,
      .vertical = layout::VerticalAlignment::middle};
  auto label = std::make_unique<widgets::Label>("label", "abc");
  const gfx::Size label_size = label->preferred_size();
  widgets::Separator named("named", std::move(label),
                           layout::Orientation::horizontal, BorderStyle::fancy,
                           center);

  // When
  line.set_alignment(left);
  line.set_alignment(left);
  const gfx::Point at_left = label_origin(line);
  line.set_alignment(right);
  const gfx::Point at_right = label_origin(line);
  line.set_alignment(center);
  const gfx::Point at_center = label_origin(line);
  upright.set_alignment(left);
  const gfx::Point at_top = label_origin(upright);
  upright.set_alignment(right);
  const gfx::Point at_bottom = label_origin(upright);
  line.set_orientation(layout::Orientation::horizontal);
  line.set_border_style(BorderStyle::plain);
  line.set_border_style(BorderStyle::fancy);
  line.set_border_style(BorderStyle::fancy);
  line.set_label("Options");
  const gfx::Size named_size = named.preferred_size();
  named.resize_to(200, 20);
  named.layout(true);
  named.invalidate();
  const FixedTextSystem recording_text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const std::string named_dump = gfx::dump_text(*named.record_tree(
      {.caps = caps, .palette = palette, .text = recording_text, .scale = 1}));
  named.get_accessible_info(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(at_left.x, 5);
  EXPECT_EQ(at_left.y, 9);
  EXPECT_EQ(at_right.x, 195 - 49);
  EXPECT_EQ(at_center.x, 75);
  EXPECT_EQ(at_top.y, 5 + 9);
  EXPECT_EQ(at_bottom.y, 195 - 13 + 9);
  EXPECT_EQ(line.orientation(), layout::Orientation::horizontal);
  EXPECT_EQ(line.alignment().horizontal, layout::HorizontalAlignment::center);
  EXPECT_EQ(line.border_style(), BorderStyle::fancy);
  EXPECT_EQ(line.label(), "Options");
  EXPECT_EQ(named_size, (gfx::Size{label_size.w + 10, label_size.h}));
  EXPECT_NE(named.label_view(), nullptr);
  EXPECT_NE(named_dump.find("clip"), std::string::npos) << named_dump;
}

TEST(OptionPopUpTest, OptionsAreItemsOfItsMenu) {
  // What is tested: A pop-up "Size:" with the options Small (1), Medium
  // (2) and Large (3); then one at index 1 and one at index 9; selected by
  // value and by name; a value no option has; an option removed; disabled.
  // Success criteria: The first option is chosen as it is added (value 1,
  // Small marked); "Tiny" goes in at index 1, index 9 is out_of_range.
  // select_option_for(3) and ("Medium") choose those, not_found for 7 and
  // "Huge"; get_option_at() gives name and value; removing one leaves three;
  // SetEnabled(false) disables the menu field too. The pop-up itself is
  // not exposed to assistive technology (its menu field is).
  // Why it matters: Haiku's BOptionControl/OptionPopUp: options are the
  // menu's items, the value is the chosen option's.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::OptionPopUp pop_up({0, 0, 200, 24}, "size", "Size:", nullptr);

  // When
  ASSERT_TRUE(pop_up.add_option("Small", 1).has_value());
  const std::int32_t first_value = pop_up.value();
  std::string_view first_name;
  const std::int32_t first_index = pop_up.selected_option(&first_name);
  ASSERT_TRUE(pop_up.add_option("Medium", 2).has_value());
  ASSERT_TRUE(pop_up.add_option("Large", 3).has_value());
  ASSERT_TRUE(pop_up.add_option_at("Tiny", 0, 1).has_value());
  const auto outside = pop_up.add_option_at("Huge", 9, 9);
  const auto by_value = pop_up.select_option_for(3);
  const std::int32_t after_value = pop_up.value();
  const auto by_name = pop_up.select_option_for("Medium");
  std::string_view chosen;
  std::int32_t chosen_value = -1;
  const std::int32_t chosen_index =
      pop_up.selected_option(&chosen, &chosen_value);
  const auto no_value = pop_up.select_option_for(7);
  const auto no_name = pop_up.select_option_for("Huge");
  std::string_view at_view;
  std::int32_t at_value = -1;
  const bool at = pop_up.get_option_at(1, &at_view, &at_value);
  // the name is the item's label: copied before the item goes
  const std::string at_name(at_view);
  pop_up.remove_option_at(1);
  const std::int32_t count = pop_up.count_options();
  pop_up.set_enabled(false);
  accessibility::AccessibleInfo info;
  pop_up.get_accessible_info(&info);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(first_value, 1);
  EXPECT_EQ(first_index, 0);
  EXPECT_EQ(first_name, "Small");
  ASSERT_FALSE(outside.has_value());
  EXPECT_EQ(outside.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(by_value.has_value());
  EXPECT_EQ(after_value, 3);
  EXPECT_TRUE(by_name.has_value());
  EXPECT_EQ(chosen, "Medium");
  EXPECT_EQ(chosen_value, 2);
  EXPECT_EQ(chosen_index, 2);
  EXPECT_EQ(no_value.error().code, ErrorCode::not_found);
  EXPECT_EQ(no_name.error().code, ErrorCode::not_found);
  EXPECT_TRUE(at);
  EXPECT_EQ(at_name, "Tiny");
  EXPECT_EQ(at_value, 0);
  EXPECT_EQ(count, 3);
  EXPECT_FALSE(pop_up.menu_field()->is_enabled());
  EXPECT_EQ(info.role, accessibility::AccessibleRole::none);
}

// A window "Options" with the pop-up "size" (Small 1, Medium 2, Large 3) at
// (10, 10), 200 × 24, sending msg_chosen to the window; it keeps the values.
class OptionWindow : public Window {
 public:
  explicit OptionWindow(std::shared_ptr<std::vector<std::int32_t>> values)
      : Window({100, 100, 400, 200}, "Options", WindowLook::titled),
        values_(std::move(values)) {
    auto pop_up = std::make_unique<widgets::OptionPopUp>(
        gfx::Rect{10, 10, 210, 34}, "size",
        "Size:", std::make_unique<Message>(msg_chosen));
    (void)pop_up->add_option("Small", 1);
    (void)pop_up->add_option("Medium", 2);
    (void)pop_up->add_option("Large", 3);
    (void)add_child(std::move(pop_up));
  }

  void message_received(Message* message) override {
    if (message->what == msg_chosen) {
      const std::scoped_lock guard(lock_);
      values_->push_back(message->get_int32("be:value", -1));
      return;
    }
    Window::message_received(message);
  }

 private:
  std::mutex lock_;
  std::shared_ptr<std::vector<std::int32_t>> values_;
};

TEST(OptionPopUpTest, OutValuesNeedNoInitialValue) {
  // What is tested: get_option_at() and selected_option() into variables
  // that are not initialized, of a pop-up with the options Small (1) and
  // Large (3); then of an item added to its menu directly, whose message
  // has no value.
  // Success criteria: The options give their values (1 for Small, the
  // chosen one); the item without a value leaves the variable as it was
  // (7), also when it is marked.
  // Why it matters: "int32 value; get_option_at(i, &name, &value);" is the
  // usual way to call them. The variable was read as the default before
  // it was set, which is undefined behavior.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::OptionPopUp pop_up({0, 0, 200, 24}, "size", "Size:", nullptr);
  ASSERT_TRUE(pop_up.add_option("Small", 1).has_value());
  ASSERT_TRUE(pop_up.add_option("Large", 3).has_value());

  // When
  std::int32_t at_value = 0;
  const bool at = pop_up.get_option_at(0, nullptr, &at_value);
  std::int32_t selected_value = 0;
  const std::int32_t selected =
      pop_up.selected_option(nullptr, &selected_value);
  pop_up.menu_field()->menu()->add_item(std::make_unique<widgets::MenuItem>(
      "Other", std::make_unique<Message>(5)));
  std::int32_t other_value = 7;
  const bool other = pop_up.get_option_at(2, nullptr, &other_value);
  pop_up.menu_field()->menu()->item_at(2)->set_marked(true);
  std::int32_t marked_value = 7;
  const std::int32_t marked = pop_up.selected_option(nullptr, &marked_value);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(at);
  EXPECT_EQ(at_value, 1);
  EXPECT_EQ(selected, 0);
  EXPECT_EQ(selected_value, 1);
  EXPECT_TRUE(other);
  EXPECT_EQ(other_value, 7);
  EXPECT_EQ(marked, 2);
  EXPECT_EQ(marked_value, 7);
}

TEST(OptionPopUpTest, ChoosingFromTheMenuInvokes) {
  // What is tested: The pop-up "Size:" in a running window, Small chosen:
  // a click on its menu bar, Down and Enter; then the label set to
  // "Dimension:".
  // Success criteria: The menu opens on Small; Down and Enter choose
  // Medium, so the control's value is 2 and it invokes once with
  // "be:value" 2. The new label is the menu field's too, its divider after it
  // (10 bytes of 7 pixels plus 8).
  // Why it matters: An option is chosen through
  // the menu as the user does it; the item's message reaches the control, which
  // invokes as any control.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-option-test");
  Driver driver(app);
  auto values = std::make_shared<std::vector<std::int32_t>>();
  auto owned = std::make_unique<OptionWindow>(values);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef ref = driver.window("Options");

  // When
  ASSERT_TRUE(driver.click_at(ref, {80, 21}).has_value());
  ASSERT_TRUE(driver.key(keys::down_arrow).has_value());
  ASSERT_TRUE(driver.key(keys::enter).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t value = -1;
  std::string field_label;
  float divider = -1;
  (void)ref.find("size").run([&](View& view) {
    auto& pop_up = dynamic_cast<widgets::OptionPopUp&>(view);
    value = pop_up.value();
    pop_up.set_label("Dimension:");
    field_label = pop_up.menu_field()->label();
    divider = pop_up.menu_field()->divider();
  });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(value, 2);
  EXPECT_EQ(*values, (std::vector<std::int32_t>{2}));
  EXPECT_EQ(field_label, "Dimension:");
  EXPECT_EQ(divider, 78);
}

TEST(OptionPopUpTest, ALayoutedPopUpSelectsByValueAndName) {
  // What is tested: An option pop-up for a layout with the options "One"
  //   (1) and "Two" (2): select_option_for() 2, "One", 9 and "Nine"; a
  //   message that is no option's; option_control_value with "be:value" 2.
  // Success criteria: Selecting by value or name sets the value; unknown
  //   ones are not_found and change nothing. Other messages pass to
  //   Control; option_control_value takes its value.
  // Why it matters: Haiku's BOptionControl is driven by its menu's
  //   messages and by the program.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::OptionPopUp pop_up("pop up", "Pick", nullptr);
  (void)pop_up.add_option("One", 1);
  (void)pop_up.add_option("Two", 2);

  // When
  const auto by_value = pop_up.select_option_for(2);
  const std::int32_t two = pop_up.value();
  const auto by_name = pop_up.select_option_for("One");
  const std::int32_t one = pop_up.value();
  const auto no_value = pop_up.select_option_for(9);
  const auto no_name = pop_up.select_option_for("Nine");
  Message other(four_char_code("OTHR"));
  pop_up.message_received(&other);
  Message chosen(widgets::option_control_value);
  (void)chosen.add_int32("be:value", 2);
  pop_up.message_received(&chosen);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(by_value.has_value());
  EXPECT_EQ(two, 2);
  EXPECT_TRUE(by_name.has_value());
  EXPECT_EQ(one, 1);
  EXPECT_EQ(no_value.error().code, ErrorCode::not_found);
  EXPECT_EQ(no_name.error().code, ErrorCode::not_found);
  EXPECT_EQ(pop_up.value(), 2);
}

}  // namespace
