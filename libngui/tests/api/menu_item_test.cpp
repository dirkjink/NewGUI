/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/menu_item.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/recording_looper.hpp"

namespace {

using namespace ngui;

std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t what) {
  return std::make_unique<widgets::MenuItem>(label,
                                             std::make_unique<Message>(what));
}

TEST(MenuItemTest, AMatrixMenuKeepsTheFramesItWasGiven) {
  // What is tested: A menu made for a matrix (name, width, height) with
  // an item added at (10, 5)-(60, 25) and a submenu at (0, 30)-(50, 50);
  // an item added by index; no item. A column menu given an item with a
  // frame.
  // Success criteria: The matrix takes the items with frames and keeps
  // them where they were put; its preferred size reaches to their right
  // and bottom edges (60 × 50). It refuses an item by index and no item;
  // the column menu refuses an item with a frame.
  // Why it matters: Haiku's B_ITEMS_IN_MATRIX menus (e.g. a palette of
  // colors) place each item themselves; the other layouts place items.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu matrix("matrix", 0, 0);
  auto owned = item("First", 1);
  widgets::MenuItem* first = owned.get();
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("Inner", 2));
  widgets::Menu column("column");

  // When
  const bool with_frame =
      matrix.add_item(std::move(owned), gfx::Rect{10, 5, 60, 25});
  const bool submenu_with_frame =
      matrix.add_item(std::move(sub), gfx::Rect{0, 30, 50, 50});
  const bool by_index = matrix.add_item(item("Third", 3), 0);
  const bool none = matrix.add_item(std::unique_ptr<widgets::MenuItem>(),
                                    gfx::Rect{0, 0, 1, 1});
  float width = 0;
  float height = 0;
  matrix.get_preferred_size(&width, &height);
  const bool in_column = column.add_item(item("x", 4), gfx::Rect{0, 0, 9, 9});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(with_frame);
  EXPECT_TRUE(submenu_with_frame);
  EXPECT_FALSE(by_index);
  EXPECT_FALSE(none);
  EXPECT_FALSE(in_column);
  EXPECT_EQ(matrix.count_items(), 2);
  EXPECT_EQ(matrix.layout(), widgets::MenuLayout::in_matrix);
  EXPECT_EQ(first->frame(), (gfx::Rect{10, 5, 60, 25}));
  EXPECT_EQ(matrix.item_at(1)->label(), "Sub");
  EXPECT_EQ(width, 60);
  EXPECT_EQ(height, 50);
  EXPECT_EQ(column.count_items(), 0);
}

TEST(MenuItemTest, SubmenusAreFoundAndRemovedByTheirMenu) {
  // What is tested: A column menu with the item One and the submenu Sub
  // added by index 0: index_of() and remove_item() with Sub and with a
  // menu that is not in it; set_target_for_items() with a messenger.
  // Success criteria: Sub is at index 0; the other menu is at -1 and
  // removes nothing. The target reaches every item. Removed, Sub's item
  // comes back with Sub, and One is left.
  // Why it matters: Haiku's BMenu finds and removes submenus by their
  // menu, and gives all items one target.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Menu menu("menu");
  menu.add_item(item("One", 1));
  auto owned = std::make_unique<widgets::Menu>("Sub");
  widgets::Menu* sub = owned.get();
  widgets::Menu other("other");
  auto record = std::make_shared<test::LooperRecord>();
  const Messenger target =
      *Looper::run(std::make_unique<test::RecordingLooper>(record));

  // When
  const bool added = menu.add_item(std::move(owned), 0);
  const std::int32_t index = menu.index_of(sub);
  const std::int32_t other_index = menu.index_of(&other);
  menu.set_target_for_items(target);
  const bool targets = menu.item_at(0)->messenger() == target &&
                       menu.item_at(1)->messenger() == target;
  const bool other_removed = menu.remove_item(&other) != nullptr;
  const std::unique_ptr<widgets::MenuItem> removed = menu.remove_item(sub);
  (void)target.send_message(msg_quit_requested);
  (void)target.wait_for_looper_quit(std::chrono::seconds(5));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(added);
  EXPECT_EQ(index, 0);
  EXPECT_EQ(other_index, -1);
  EXPECT_TRUE(targets);
  EXPECT_FALSE(other_removed);
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(removed->submenu(), sub);
  EXPECT_EQ(menu.count_items(), 1);
  EXPECT_EQ(menu.item_at(0)->label(), "One");
}

TEST(MenuItemTest, ALooseItemWorksWithoutAMenu) {
  // What is tested: An item in no menu: is_enabled(), set_trigger("x"),
  // set_trigger(0); invoke() with an explicit message to a looper,
  // disabled, and without any message; shortcut() without asking for the
  // modifiers.
  // Success criteria: It is enabled until disabled. The trigger is what
  // was set, then none. The explicit message arrives (not the item's),
  // with index -1; disabled it is "not_supported", without a message
  // "invalid_argument". shortcut() gives the key alone.
  // Why it matters: Items are made, set up and sometimes invoked before
  // they are added to a menu, as in Haiku.
  //
  // Given
  widgets::MenuItem loose("Loose", nullptr, 'L', Modifier::shift);
  auto record = std::make_shared<test::LooperRecord>();
  std::int32_t index = 0;
  auto looper = std::make_unique<test::RecordingLooper>(record);
  looper->action = [&index](Message& message) {
    index = message.get_int32("index", 0);
  };
  const Messenger target = *Looper::run(std::move(looper));
  loose.set_target(target);

  // When
  const bool enabled = loose.is_enabled();
  loose.set_trigger('x');
  const char trigger = loose.trigger();
  loose.set_trigger(0);
  const char no_trigger = loose.trigger();
  const Message explicit_message(42);
  const std::expected<void, Error> sent = loose.invoke(&explicit_message);
  const bool arrived = record->wait_for(1);
  const std::expected<void, Error> without = loose.invoke();
  loose.set_enabled(false);
  const bool disabled = loose.is_enabled();
  const std::expected<void, Error> refused = loose.invoke(&explicit_message);
  const std::uint32_t key = loose.shortcut();
  (void)target.send_message(msg_quit_requested);
  (void)target.wait_for_looper_quit(std::chrono::seconds(5));

  // Then
  EXPECT_TRUE(enabled);
  EXPECT_EQ(trigger, 'x');
  EXPECT_EQ(no_trigger, 0);
  EXPECT_TRUE(sent.has_value());
  EXPECT_TRUE(arrived);
  EXPECT_EQ(record->all_received(), (std::vector<std::string>{"looper:42"}));
  EXPECT_EQ(index, -1);
  ASSERT_FALSE(without.has_value());
  EXPECT_EQ(without.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(disabled);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
  EXPECT_EQ(key, static_cast<std::uint32_t>('L'));
}

TEST(MenuItemTest, ShortcutsFollowTheirItemInAWindow) {
  // What is tested: An item Save (Command+S) in a menu of a bar in a
  // window; set_shortcut() to Option+D while installed; set_shortcut(0)
  // with Shift.
  // Success criteria: The window has Command+S at first. After the change
  // it has Command+Option+D and no longer Command+S (shortcuts of the
  // window always include Command). After set_shortcut(0) it has neither,
  // and the item has no key and no modifiers.
  // Why it matters: Haiku's BMenuItem::SetShortcut() replaces the
  // window's shortcut of an installed item; a stale one would still fire.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 200}, "shortcuts");
  auto bar =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
  auto file = std::make_unique<widgets::Menu>("File");
  auto owned = std::make_unique<widgets::MenuItem>(
      "Save", std::make_unique<Message>(1), 'S');
  widgets::MenuItem* save = owned.get();
  file->add_item(std::move(owned));
  bar->add_item(std::move(file));
  window.add_child(std::move(bar));

  // When
  const bool first = window.has_shortcut('s', Modifier::command);
  save->set_shortcut('D', Modifier::option);
  const bool old_one = window.has_shortcut('s', Modifier::command);
  const bool new_one = window.has_shortcut(
      'd', ModifierFlags(Modifier::command) | Modifier::option);
  save->set_shortcut(0, Modifier::shift);
  const bool after_none = window.has_shortcut(
      'd', ModifierFlags(Modifier::command) | Modifier::option);
  ModifierFlags modifiers = Modifier::control;
  const std::uint32_t key = save->shortcut(&modifiers);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(first);
  EXPECT_FALSE(old_one);
  EXPECT_TRUE(new_one);
  EXPECT_FALSE(after_none);
  EXPECT_EQ(key, 0U);
  EXPECT_EQ(modifiers.raw(), 0U);
}

TEST(MenuItemTest, ASubmenuItemShowsTheMarkedLabel) {
  // What is tested: Items made from pop-up menus in radio mode with labels
  // from the marked item: one with B marked, one with nothing marked; and
  // from a plain menu with B marked.
  // Success criteria: The first item is labeled B; the others carry their
  // menu's name.
  // Why it matters: Haiku's BMenuItem shows the marked choice of such a
  // menu from the start, as a menu field does.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const auto choices = [](bool radio, bool mark) {
    auto menu = std::make_unique<widgets::PopUpMenu>("Choices", radio, radio);
    menu->add_item(item("A", 1));
    menu->add_item(item("B", 2));
    if (mark) {
      menu->item_at(1)->set_marked(true);
    }
    return menu;
  };

  // When
  const widgets::MenuItem marked(choices(true, true));
  const widgets::MenuItem unmarked(choices(true, false));
  const widgets::MenuItem plain(choices(false, true));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(marked.label(), "B");
  EXPECT_EQ(unmarked.label(), "Choices");
  EXPECT_EQ(plain.label(), "Choices");
}

TEST(MenuBarPartsTest, BordersAndTheMaximumSizeAreKept) {
  // What is tested: A menu bar with an item: border() and borders() at
  // first, set_border(contents), set_borders(top and bottom);
  // max_size() without and with an explicit maximum of 100 × 10;
  // set_uses_system_menu_bar() with the value it has, then false twice.
  // Success criteria: It starts with the frame border on all sides and
  // keeps what is set. Its maximum is unlimited in width and its
  // preferred height, or the explicit one. The system menu bar flag
  // follows the calls.
  // Why it matters: Ported code sets Haiku's border values; layouts
  // stretch a bar across its window but not higher than it is.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::MenuBar bar({0, 0, 300, 20}, "bar");
  bar.add_item(item("Item", 1));

  // When
  const widgets::MenuBarBorder initial_border = bar.border();
  const look::BorderFlags initial_borders = bar.borders();
  bar.set_border(widgets::MenuBarBorder::contents);
  bar.set_borders(look::Border::top | look::Border::bottom);
  const gfx::Size unlimited = bar.max_size();
  const float preferred_height = bar.preferred_size().h;
  bar.set_explicit_max_size({100, 10});
  const gfx::Size limited = bar.max_size();
  const bool initial_system = bar.uses_system_menu_bar();
  bar.set_uses_system_menu_bar(true);
  bar.set_uses_system_menu_bar(false);
  bar.set_uses_system_menu_bar(false);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(initial_border, widgets::MenuBarBorder::frame);
  EXPECT_EQ(initial_borders, look::all_borders);
  EXPECT_EQ(bar.border(), widgets::MenuBarBorder::contents);
  EXPECT_EQ(bar.borders(), look::Border::top | look::Border::bottom);
  EXPECT_EQ(unlimited.w, layout::size_unlimited);
  EXPECT_EQ(unlimited.h, preferred_height);
  EXPECT_EQ(limited, (gfx::Size{100, 10}));
  EXPECT_TRUE(initial_system);
  EXPECT_FALSE(bar.uses_system_menu_bar());
}

}  // namespace
