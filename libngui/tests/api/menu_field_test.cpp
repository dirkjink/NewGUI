/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;

// A pop-up menu with an item per label, sending 1, 2, ...
std::unique_ptr<widgets::PopUpMenu> choices(
    std::initializer_list<std::string_view> labels) {
  auto menu = std::make_unique<widgets::PopUpMenu>("choices");
  std::uint32_t what = 1;
  for (const std::string_view label : labels) {
    menu->add_item(std::make_unique<widgets::MenuItem>(
        label, std::make_unique<Message>(what++)));
  }
  return menu;
}

TEST(MenuFieldTest, AFieldWithoutLayoutFitsItsMenuBar) {
  // What is tested: Fields without layout in a window, with the fixed
  // text system: one 20 pixels wide without a label, whose menu bar
  // would be narrower than 20; one "Fixed:" 200 wide with a fixed-size
  // menu bar, resized to 300, then to its preferred size;
  // get_preferred_size() into one or no variable; set_alignment().
  // Success criteria: The narrow field grows so that its item fits (wider
  // than 20, the bar inside it). The fixed bar ends 2 pixels before the
  // field's right edge, also after the resize (198, then 298).
  // resize_to_preferred() takes the preferred size, which
  // get_preferred_size() gives whole or in part. alignment() gives back
  // what set_alignment() took.
  // Why it matters: Haiku's BMenuField without layout sizes its menu bar
  // itself: grown to show the item, or fixed to the field's right edge.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "fields");
  auto* narrow = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 0, 20, 20}, "narrow", "", choices({"Medium"}))));
  auto* fixed = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 40, 200, 60}, "fixed", "Fixed:", choices({"A"}), true)));

  // When
  const float fixed_bar_end = fixed->menu_bar()->frame().x1;
  fixed->resize_to(300, 20);
  const float resized_bar_end = fixed->menu_bar()->frame().x1;
  float width = 0;
  float height = 0;
  fixed->get_preferred_size(&width, &height);
  float width_only = 0;
  fixed->get_preferred_size(&width_only, nullptr);
  float height_only = 0;
  fixed->get_preferred_size(nullptr, &height_only);
  fixed->resize_to_preferred();
  fixed->set_alignment(layout::HorizontalAlignment::right);

  // Then
  EXPECT_GT(narrow->bounds().width(), 20);
  EXPECT_LE(narrow->menu_bar()->frame().x1, narrow->bounds().width());
  EXPECT_LE(narrow->menu_item()->frame().width(),
            narrow->menu_bar()->bounds().width());
  EXPECT_EQ(fixed_bar_end, 198);
  EXPECT_EQ(resized_bar_end, 298);
  EXPECT_EQ(width_only, width);
  EXPECT_EQ(height_only, height);
  EXPECT_EQ(fixed->bounds().width(), width);
  EXPECT_EQ(fixed->bounds().height(), height);
  EXPECT_EQ(fixed->alignment(), layout::HorizontalAlignment::right);
}

TEST(MenuFieldTest, LayoutItemsOutliveTheirField) {
  // What is tested: Fields for layouts made by the constructors with a
  // name, label, menu and fixed size, and with a label and menu only;
  // the label and menu bar items of the first asked for twice, then the
  // field hidden, then destroyed while the items live; set_visible() and
  // set_frame() on the items; the label item of a field without a label.
  // Success criteria: The second request gives no item. While the field
  // lives the items are visible and have its sizes (the label 6 bytes of
  // 7 pixels and the spacing wide); set_visible(false) changes nothing.
  // Once the field is gone they are invisible and of size 0 × 0, not a
  // dangling field's; they keep a frame set then. Hidden, the field's
  // items are invisible too. The label item of a field without a label
  // needs no room. The field with only a label and menu has no name and
  // the label.
  // Why it matters: A layout may keep the items longer than the field
  // (Haiku's BMenuField::LabelLayoutItem); they must not reach it then.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  auto field = std::make_unique<widgets::MenuField>(
      "size", "Size: ", choices({"A"}), true);
  const widgets::MenuField unnamed("Unnamed:", choices({"B"}));

  // When
  std::unique_ptr<layout::LayoutItem> label = field->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> bar =
      field->create_menu_bar_layout_item();
  const bool second_label = field->create_label_layout_item() != nullptr;
  const bool second_bar = field->create_menu_bar_layout_item() != nullptr;
  label->set_visible(false);
  bar->set_visible(false);
  const bool label_visible = label->is_visible();
  const bool bar_visible = bar->is_visible();
  const gfx::Size label_size = label->min_size();
  const gfx::Size bar_size = bar->min_size();
  field->hide();
  const bool hidden_label_visible = label->is_visible();
  const bool hidden_bar_visible = bar->is_visible();
  field.reset();
  label->set_frame({0, 0, 50, 20});
  bar->set_frame({50, 0, 150, 20});
  widgets::MenuField unlabeled("", choices({"C"}));
  const gfx::Size no_label = unlabeled.create_label_layout_item()->min_size();

  // Then
  EXPECT_FALSE(second_label);
  EXPECT_FALSE(second_bar);
  EXPECT_TRUE(label_visible);
  EXPECT_TRUE(bar_visible);
  EXPECT_GE(label_size.w, 6 * 7);
  EXPECT_GT(bar_size.w, 0);
  EXPECT_FALSE(hidden_label_visible);
  EXPECT_FALSE(hidden_bar_visible);
  EXPECT_EQ(label->frame(), (gfx::Rect{0, 0, 50, 20}));
  EXPECT_EQ(no_label, (gfx::Size{0, 0}));
  EXPECT_FALSE(label->is_visible());
  EXPECT_FALSE(bar->is_visible());
  EXPECT_EQ(label->min_size(), (gfx::Size{0, 0}));
  EXPECT_EQ(bar->min_size(), (gfx::Size{0, 0}));
  EXPECT_EQ(unnamed.name(), "");
  EXPECT_EQ(unnamed.label(), "Unnamed:");
}

TEST(MenuFieldTest, ThePopUpMarkerTakesRoom) {
  // What is tested: The menu bar of a field: its minimum width with the
  // pop-up marker, after hide_pop_up_marker() and after
  // show_pop_up_marker(); set_max_content_width(100) on the bar.
  // Success criteria: Without the marker the bar is narrower; shown again
  // it is as wide as before. The bar's labels are limited to 100 less
  // the item's left and right margins.
  // Why it matters: Haiku's BMenuField hides the marker for fields that
  // are no choice (HidePopUpMarker()); the label then gets the room.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "fields");
  auto* field = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 0, 200, 20}, "field", "Field:", choices({"A"}))));
  widgets::MenuBar* bar = field->menu_bar();

  // When
  const float with_marker = bar->min_size().w;
  field->hide_pop_up_marker();
  const float without_marker = bar->min_size().w;
  field->show_pop_up_marker();
  const float shown_again = bar->min_size().w;
  bar->set_max_content_width(100);
  float left = 0;
  float right = 0;
  bar->get_item_margins(&left, nullptr, &right, nullptr);

  // Then
  EXPECT_LT(without_marker, with_marker);
  EXPECT_EQ(shown_again, with_marker);
  EXPECT_EQ(bar->max_content_width(), 100 - (left + right));
}

TEST(MenuFieldTest, TheFieldStartsWithTheFirstEnabledChoice) {
  // What is tested: Fields made with a radio menu without a marked item
  // whose first item is disabled and second a separator, then "C"; with
  // a menu of only a disabled item; with no menu.
  // Success criteria: The first shows "C", the first enabled item that
  // is no separator. With nothing to show, the field's item has the
  // menu's name. Without a menu there is none (menu() is nullptr), and
  // the field still works: assistive technology gets its label and no
  // value.
  // Why it matters: Haiku's BMenuField shows the marked item, else the
  // first one that could be chosen.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  auto menu = choices({"A", "C"});
  menu->item_at(0)->set_enabled(false);
  menu->add_item(std::make_unique<widgets::SeparatorItem>(), 1);
  auto disabled = choices({"Off"});
  disabled->item_at(0)->set_enabled(false);

  // When
  const widgets::MenuField first({0, 0, 200, 20}, "first",
                                 "First:", std::move(menu));
  const widgets::MenuField none({0, 0, 200, 20}, "none",
                                "None:", std::move(disabled));
  const widgets::MenuField empty({0, 0, 200, 20}, "empty", "Empty:", nullptr);
  accessibility::AccessibleInfo info;
  empty.get_accessible_info(&info);

  // Then
  EXPECT_EQ(first.menu_item()->label(), "C");
  EXPECT_EQ(none.menu_item()->label(), "choices");
  EXPECT_EQ(empty.menu(), nullptr);
  EXPECT_EQ(empty.menu_item(), nullptr);
  EXPECT_EQ(empty.label(), "Empty:");
  EXPECT_EQ(info.name, "Empty:");
  EXPECT_TRUE(info.value.empty());
}

// The display list of \a view as text.
std::string dump_of(View& view) {
  const gfx::extension::Caps caps;
  return gfx::dump_text(
      *view.record_tree({.caps = caps,
                         .palette = look::Palette::current(),
                         .text = text::TextSystem::get_default(),
                         .scale = 1}));
}

TEST(MenuFieldTest, AFieldForALayoutTakesADividerAndALayout) {
  // What is tested: A field for a layout in a window: set_divider(50);
  // focused while outside any window, then in the window; a key without
  // bytes; its menu bar focused twice and the mouse moved into, inside
  // and out of it; a card layout set on it and the window laid out; a field
  // without a label drawn; a field "Edge:" drawn, and drawn again with the
  // divider at -1.
  // Success criteria: The divider is 50. The field outside a window takes
  // the focus flag without a window to tell; in the window it has the
  // focus; the empty key is ignored; the bar takes the focus once and
  // follows the mouse in and out. With its own layout the field is
  // laid out by it without trouble. Without a label nothing is drawn for
  // it, the menu bar is. "Edge:" is drawn ("E"), but not once the
  // divider is left of the field: its label has no room.
  // Why it matters: Ported code sets a divider and a layout on fields made
  // for layouts (Haiku relays out then); a field may be focused before it
  // is shown.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 300}, "fields");
  auto owned = std::make_unique<widgets::MenuField>(
      "layout", "Layout:", choices({"A", "B"}));
  widgets::MenuField loose("", choices({"C"}));

  // When
  loose.make_focus(true);
  auto* field =
      dynamic_cast<widgets::MenuField*>(window.add_child(std::move(owned)));
  field->set_divider(50);
  field->make_focus(true);
  field->key_down("");
  const bool focused = field->is_focus();
  widgets::MenuBar* bar = field->menu_bar();
  bar->make_focus(true);
  bar->make_focus(true);
  const bool bar_focused = bar->is_focus();
  const gfx::Point inside{2, 2};
  bar->mouse_moved(inside, MouseTransit::entered, nullptr);
  bar->mouse_moved(inside, MouseTransit::inside, nullptr);
  bar->mouse_moved(inside, MouseTransit::exited, nullptr);
  field->set_layout(std::make_unique<layout::CardLayout>());
  window.layout(false);
  auto* unlabeled = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 100, 20, 120}, "unlabeled", "", choices({"Medium"}))));
  const std::string drawn = dump_of(*unlabeled);
  auto* edge = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 150, 200, 170}, "edge", "Edge:", choices({"X"}))));
  const std::string with_label = dump_of(*edge);
  edge->set_divider(-1);
  const std::string no_label_room = dump_of(*edge);

  // Then
  EXPECT_EQ(field->divider(), 50);
  EXPECT_TRUE(focused);
  EXPECT_TRUE(bar_focused);
  EXPECT_NE(drawn.find("glyphs="), std::string::npos);
  EXPECT_EQ(drawn.find("origin=(0 "), std::string::npos);
  EXPECT_NE(with_label.find("glyphs=69@"), std::string::npos);
  EXPECT_EQ(no_label_room.find("glyphs=69@"), std::string::npos);
}

TEST(MenuFieldTest, KeysFocusAndAssistiveTechnology) {
  // What is tested: A field "Size:" in a running window given the focus
  // twice and drawn, the window deactivated and activated, the key "a",
  // Space and Escape; then disabled: Space, the accessible info, and the
  // click and focus actions, also with a null info.
  // Success criteria: The field keeps the focus. "a" opens nothing, Space
  // opens the menu (a popup), Escape closes it; disabled, Space opens
  // nothing, the info says disabled
  // and offers no click, the click action is not_supported, the focus
  // action is the view's (it succeeds).
  // Why it matters: Haiku's BMenuField opens on Space, Down and Right,
  // not on other keys, never when disabled; assistive technology sees
  // the same.
  //
  // Given
  const test::TestEnvironment environment;
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-menu-field-test");
  test::Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 300}, "Field",
                                        WindowLook::titled);
  owned->add_child(std::make_unique<widgets::MenuField>(
      gfx::Rect{10, 10, 210, 30}, "size", "Size:", choices({"S", "M"})));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const test::WindowRef ref = driver.window("Field");
  const test::ViewRef field = ref.find("size");
  const auto popups = [&ref]() {
    std::int32_t count = -1;
    (void)ref.find("size").run(
        [&](View& view) { count = view.window()->count_popups(); });
    return count;
  };

  // When
  bool focused = false;
  (void)field.run([&](View& view) {
    view.make_focus(true);
    view.make_focus(true);
    // drawn with the focus
    (void)dump_of(view);
    focused = view.is_focus();
  });
  Message deactivated(msg_window_activated);
  (void)deactivated.add_bool("active", false);
  (void)window.send_message(deactivated);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  (void)window.send_message(activated);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(driver.key('a').has_value());
  const std::int32_t after_a = popups();
  ASSERT_TRUE(driver.key(' ').has_value());
  const std::int32_t after_space = popups();
  ASSERT_TRUE(driver.key(keys::escape).has_value());
  const std::int32_t after_escape = popups();
  accessibility::AccessibleInfo info;
  std::expected<void, Error> click;
  std::expected<void, Error> focus;
  (void)field.run([&](View& view) {
    auto& menu_field = dynamic_cast<widgets::MenuField&>(view);
    menu_field.set_enabled(false);
    menu_field.get_accessible_info(&info);
    menu_field.get_accessible_info(nullptr);
    click = menu_field.perform_accessible_action(
        accessibility::AccessibleAction::click, Message());
    focus = menu_field.perform_accessible_action(
        accessibility::AccessibleAction::focus, Message());
  });
  ASSERT_TRUE(driver.key(' ').has_value());
  const std::int32_t disabled_space = popups();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

  // Then
  EXPECT_TRUE(focused);
  EXPECT_EQ(after_a, 0);
  EXPECT_EQ(after_space, 1);
  EXPECT_EQ(after_escape, 0);
  EXPECT_TRUE(info.states.has(accessibility::AccessibleState::disabled));
  EXPECT_FALSE(info.actions.has(accessibility::AccessibleAction::click));
  ASSERT_FALSE(click.has_value());
  EXPECT_EQ(click.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(focus.has_value());
  EXPECT_EQ(disabled_space, 0);
}

TEST(MenuFieldTest, ADividerThatIsNoNumberKeepsTheOldOne) {
  // What is tested: A menu field and a text field made with a frame, whose
  //   divider is set to 40, then to NaN and to infinity.
  // Success criteria: The dividers stay at 40.
  // Why it matters: ADR-138: a value that is no finite number keeps the old
  //   one. The spinner did; these two placed their field at NaN (defect
  //   analysis 2026-12-23T20-33-14, finding 19).
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::MenuField menu({0, 0, 200, 30}, "menu", "Menu:", choices({"One"}));
  widgets::TextField field({0, 0, 200, 30}, "field", "Name:", "", nullptr);
  menu.set_divider(40);
  field.set_divider(40);

  // When
  for (const float position : {std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity()}) {
    menu.set_divider(position);
    field.set_divider(position);
  }

  // Then
  EXPECT_EQ(menu.divider(), 40);
  EXPECT_EQ(field.divider(), 40);
}

}  // namespace
