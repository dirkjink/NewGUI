/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "api/list_view_items.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <expected>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test::list_view;

TEST(ListViewTest, ItemsStackAndKeepTheirSelection) {
  // What is tested: With the fixed text system (7 px per byte, lines of
  // 9 + 3 + 1): a multiple selection list of 100 × 50 with "zero" and
  // "two", attached to a window, then "one" inserted at 1 and "three"
  // appended; items 1 and 3 selected; then item 0 removed, item 2 moved to
  // 0, items 0 and 2 swapped, item 1 replaced, the items sorted, all but
  // one removed and the list emptied.
  // Success criteria: A string item is a line and 4 pixels high, 17; the
  // items lie one below the other, index_of() finds them by y, and the
  // list's preferred size is the widest item by all of them. The selected
  // indices follow the items through removing, moving and swapping; a
  // replaced item gives back the old one and its selection; sorting
  // deselects.
  // Why it matters: The list keeps item geometry and selection
  // consistent through every change, as Haiku's does.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 100}, "lists");
  auto owned = std::make_unique<widgets::ListView>(
      gfx::Rect{0, 0, 100, 50}, "list",
      widgets::ListViewType::multiple_selection);
  widgets::ListView& list = *owned;
  list.add_item(std::make_unique<widgets::StringItem>("zero"));
  list.add_item(std::make_unique<widgets::StringItem>("two"));

  // When
  window.add_child(std::move(owned));
  list.add_item(std::make_unique<widgets::StringItem>("one"), 1);
  list.add_item(std::make_unique<widgets::StringItem>("three"));
  float width = 0;
  float height = 0;
  list.get_preferred_size(&width, &height);
  const gfx::Rect second = list.item_frame(1);
  list.select(1);
  list.select(3, true);
  const std::vector<std::int32_t> selected = selection(list);
  const std::unique_ptr<widgets::ListItem> removed = list.remove_item(0);
  const std::vector<std::int32_t> after_remove = selection(list);
  const bool moved = list.move_item(2, 0);
  const std::vector<std::int32_t> after_move = selection(list);
  const bool swapped = list.swap_items(0, 2);
  const std::vector<std::int32_t> after_swap = selection(list);
  const std::string swapped_first = text_at(list, 0);
  const std::unique_ptr<widgets::ListItem> replaced =
      list.replace_item(1, std::make_unique<widgets::StringItem>("uno"));
  const std::vector<std::int32_t> after_replace = selection(list);
  list.sort_items([](const widgets::ListItem* a, const widgets::ListItem* b) {
    return std::strcmp(
        dynamic_cast<const widgets::StringItem*>(a)->text().c_str(),
        dynamic_cast<const widgets::StringItem*>(b)->text().c_str());
  });
  const std::vector<std::string> sorted = {text_at(list, 0), text_at(list, 1),
                                           text_at(list, 2)};
  const std::vector<std::int32_t> after_sort = selection(list);
  const bool removed_some = list.remove_items(1, 5);
  const std::int32_t left = list.count_items();
  list.make_empty();

  // Then
  EXPECT_EQ(second, (gfx::Rect{0, 17, 100, 34}));
  EXPECT_EQ(list.is_empty(), true);
  EXPECT_EQ(width, (7 * 5) + list.look().default_label_spacing(fixed));
  EXPECT_EQ(height, 4 * 17);
  EXPECT_EQ(selected, (std::vector<std::int32_t>{1, 3}));
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringItem&>(*removed).text(), "zero");
  EXPECT_EQ(after_remove, (std::vector<std::int32_t>{0, 2}));
  EXPECT_TRUE(moved);
  EXPECT_EQ(after_move, (std::vector<std::int32_t>{0, 1}));
  EXPECT_TRUE(swapped);
  EXPECT_EQ(swapped_first, "two");
  EXPECT_EQ(after_swap, (std::vector<std::int32_t>{1, 2}));
  ASSERT_NE(replaced, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringItem&>(*replaced).text(), "one");
  EXPECT_EQ(after_replace, (std::vector<std::int32_t>{2}));
  EXPECT_EQ(sorted, (std::vector<std::string>{"three", "two", "uno"}));
  EXPECT_TRUE(after_sort.empty());
  EXPECT_TRUE(removed_some);
  EXPECT_EQ(left, 1);
}

TEST(ListViewTest, ItemsAreFoundByTheirPlace) {
  // What is tested: index_of() of a list with three items of 17 pixels at
  // y 0, 16.5, 17, 50 and 51; index_of() of an item and of one not in the
  // list; item_frame() of an index out of range.
  // Success criteria: The frames are half-open: 16.5 is in item 0, 17 in
  // item 1, 51 below the last item (-1). An item not in the list has index
  // -1; an index out of range has an empty frame.
  // Why it matters: Clicks are mapped to items by index_of().
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 100}, "lists");
  widgets::ListView& list = dynamic_cast<widgets::ListView&>(*window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list")));
  for (const char* text : {"a", "b", "c"}) {
    list.add_item(std::make_unique<widgets::StringItem>(text));
  }
  widgets::StringItem stranger("x");

  // When / Then
  EXPECT_EQ(list.index_of(gfx::Point{5, 0}), 0);
  EXPECT_EQ(list.index_of(gfx::Point{5, 16.5F}), 0);
  EXPECT_EQ(list.index_of(gfx::Point{5, 17}), 1);
  EXPECT_EQ(list.index_of(gfx::Point{5, 50}), 2);
  EXPECT_EQ(list.index_of(gfx::Point{5, 51}), -1);
  EXPECT_EQ(list.index_of(list.item_at(2)), 2);
  EXPECT_EQ(list.index_of(&stranger), -1);
  EXPECT_EQ(list.item_frame(3).height(), 0);
  EXPECT_EQ(list.item_at(3), nullptr);
}

TEST(ListViewTest, AddedListsKeepTheSelection) {
  // What is tested: A list of three items with item 1 selected: two
  // items added before it with add_list(), one list at the end; lists
  // with an empty entry or at an index past the end.
  // Success criteria: The selected item stays selected and its index
  // moves by two, to 3; the list counts six items in order. A list with
  // an empty entry and one past the end are refused and change nothing.
  // Why it matters: Applications fill lists in batches; the selection
  // must follow its item.
  //
  // Given
  widgets::ListView view({0, 0, 100, 100}, "list",
                         widgets::ListViewType::multiple_selection);
  for (const char* label : {"c", "d", "e"}) {
    view.add_item(std::make_unique<widgets::StringItem>(label));
  }
  view.select(1);
  const auto items = [](std::initializer_list<const char*> labels) {
    std::vector<std::unique_ptr<widgets::ListItem>> list;
    for (const char* label : labels) {
      list.push_back(std::make_unique<widgets::StringItem>(label));
    }
    return list;
  };

  // When
  const bool before = view.add_list(items({"a", "b"}), 0);
  const bool after = view.add_list(items({"f"}));
  std::vector<std::unique_ptr<widgets::ListItem>> broken = items({"x"});
  broken.push_back(nullptr);
  const bool with_empty = view.add_list(std::move(broken));
  const bool past_the_end = view.add_list(items({"y"}), 7);

  // Then
  EXPECT_TRUE(before);
  EXPECT_TRUE(after);
  EXPECT_FALSE(with_empty);
  EXPECT_FALSE(past_the_end);
  ASSERT_EQ(view.count_items(), 6);
  std::string order;
  for (std::int32_t i = 0; i < view.count_items(); i++) {
    order += dynamic_cast<widgets::StringItem*>(view.item_at(i))->text();
  }
  EXPECT_EQ(order, "abcdef");
  EXPECT_EQ(view.current_selection(), 3);
  EXPECT_EQ(view.current_selection(1), -1);
  EXPECT_TRUE(view.is_item_selected(3));
}

TEST(ListViewTest, ListsAddedAtTheSelectionKeepIt) {
  // What is tested: A multiple selection list a, b with b selected:
  // add_list() of x at index 1, the index of b; deselect_all(); then b
  // selected again, y added at its index, and the list emptied.
  // Success criteria: b stays the selection, now at index 2, and is the
  // only selected item; deselect_all() deselects it. After make_empty() no
  // selection is reported.
  // Why it matters: add_list(items, current_selection()) inserts before the
  // selected item; the selection must follow it (as with add_item()), or
  // the list reports and sends the wrong item and reads past its end
  // once emptied.
  //
  // Given
  widgets::ListView view({0, 0, 100, 100}, "list",
                         widgets::ListViewType::multiple_selection);
  for (const char* label : {"a", "b"}) {
    view.add_item(std::make_unique<widgets::StringItem>(label));
  }
  view.select(1);
  const auto items = [](const char* label) {
    std::vector<std::unique_ptr<widgets::ListItem>> list;
    list.push_back(std::make_unique<widgets::StringItem>(label));
    return list;
  };

  // When
  const bool added = view.add_list(items("x"), 1);
  const std::vector<std::int32_t> after_adding = selection(view);
  view.deselect_all();
  const bool still_selected = view.is_item_selected(2);
  view.select(2);
  (void)view.add_list(items("y"), 2);
  view.make_empty();

  // Then
  EXPECT_TRUE(added);
  EXPECT_EQ(after_adding, std::vector<std::int32_t>{2});
  EXPECT_FALSE(still_selected);
  EXPECT_EQ(view.current_selection(), -1);
  EXPECT_EQ(view.current_selection(1), -1);
}

TEST(ListViewTest, ChangesOutsideTheListAreRefused) {
  // What is tested: A single selection list of "a" to "e" outside a window,
  //   item 2 selected: add_item() of nothing, at -1 and past the end;
  //   add_item() at 0; remove_item() at -1; remove_items() from 9 and of -1
  //   items; replace_item() at 9 and with nothing; swap_items() with 9 and
  //   of an item with itself; move_item() from 9 and to 9; index_of() and
  //   has_item() of nothing and of an item; do_for_each() that stops at
  //   "b"; is_item_selected() of -1; deselect_except() with a reversed and
  //   a negative range; invoke() without a message; the messages and their
  //   commands; the sizes of the list and of an empty one.
  // Success criteria: Every refused change returns false or nothing and
  //   keeps the five items and the selection; an item added at 0 moves the
  //   selection to 3. Swapping an item with itself succeeds. The walk stops
  //   after "b". invoke() without a message is invalid_argument. Without
  //   messages the commands are 0, with them their what. For layouts the
  //   list prefers 100 x 50 and needs at least 10 x 10; an empty list's
  //   get_preferred_size() is its own size.
  // Why it matters: Applications pass indices from user input; a wrong one
  //   must not change or break the list.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  widgets::ListView list({0, 0, 80, 40}, "list");
  for (const char* label : {"a", "b", "c", "d", "e"}) {
    list.add_item(std::make_unique<widgets::StringItem>(label));
  }
  list.select(2);
  widgets::ListView empty({0, 0, 80, 40}, "empty");
  const std::uint32_t no_selection_command = list.selection_command();
  const std::uint32_t no_invocation_command = list.invocation_command();
  const bool no_messages = list.selection_message() == nullptr &&
                           list.invocation_message() == nullptr;

  // When
  const bool nothing = list.add_item(nullptr);
  const bool before_start =
      list.add_item(std::make_unique<widgets::StringItem>("x"), -1);
  const bool past_end =
      list.add_item(std::make_unique<widgets::StringItem>("x"), 9);
  const bool at_start =
      list.add_item(std::make_unique<widgets::StringItem>("0"), 0);
  const std::int32_t moved_selection = list.current_selection(0);
  (void)list.remove_item(0);
  const bool removed_none = list.remove_item(-1) == nullptr;
  const bool removed_beyond = list.remove_items(9, 1);
  const bool removed_negative = list.remove_items(0, -1);
  const bool replaced_beyond =
      list.replace_item(9, std::make_unique<widgets::StringItem>("x")) ==
      nullptr;
  const bool replaced_by_nothing = list.replace_item(1, nullptr) == nullptr;
  const bool swapped_beyond = list.swap_items(0, 9);
  const bool swapped_itself = list.swap_items(1, 1);
  const bool moved_from_beyond = list.move_item(9, 0);
  const bool moved_beyond = list.move_item(0, 9);
  const std::int32_t index_of_nothing =
      list.index_of(static_cast<const widgets::ListItem*>(nullptr));
  const bool has_nothing = list.has_item(nullptr);
  const bool has_first = list.has_item(list.item_at(0));
  std::string walked;
  list.do_for_each([&walked](widgets::ListItem* item) {
    walked += dynamic_cast<widgets::StringItem*>(item)->text();
    return walked.size() == 2;
  });
  const bool selected_negative = list.is_item_selected(-1);
  list.deselect_except(3, 1);
  list.deselect_except(-1, 2);
  const std::int32_t still_selected = list.current_selection(0);
  const auto invoked = list.invoke();
  list.set_selection_message(std::make_unique<Message>(msg_selected));
  list.set_invocation_message(std::make_unique<Message>(msg_invoked));
  const std::uint32_t selection_command = list.selection_command();
  const std::uint32_t invocation_command = list.invocation_command();
  const bool messages = list.selection_message() != nullptr &&
                        list.invocation_message() != nullptr;
  float empty_width = -1;
  float empty_height = -1;
  empty.get_preferred_size(&empty_width, &empty_height);
  const gfx::Size preferred = list.preferred_size();
  const gfx::Size min = list.min_size();

  // Then
  EXPECT_FALSE(nothing);
  EXPECT_FALSE(before_start);
  EXPECT_FALSE(past_end);
  EXPECT_TRUE(at_start);
  EXPECT_EQ(moved_selection, 3);
  EXPECT_TRUE(removed_none);
  EXPECT_FALSE(removed_beyond);
  EXPECT_FALSE(removed_negative);
  EXPECT_TRUE(replaced_beyond);
  EXPECT_TRUE(replaced_by_nothing);
  EXPECT_FALSE(swapped_beyond);
  EXPECT_TRUE(swapped_itself);
  EXPECT_FALSE(moved_from_beyond);
  EXPECT_FALSE(moved_beyond);
  EXPECT_EQ(index_of_nothing, -1);
  EXPECT_FALSE(has_nothing);
  EXPECT_TRUE(has_first);
  EXPECT_EQ(walked, "ab");
  EXPECT_FALSE(selected_negative);
  EXPECT_EQ(still_selected, 2);
  EXPECT_EQ(list.count_items(), 5);
  EXPECT_EQ(selection(list), std::vector<std::int32_t>{2});
  ASSERT_FALSE(invoked.has_value());
  EXPECT_EQ(invoked.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(no_selection_command, 0U);
  EXPECT_EQ(no_invocation_command, 0U);
  EXPECT_TRUE(no_messages);
  EXPECT_EQ(selection_command, msg_selected);
  EXPECT_EQ(invocation_command, msg_invoked);
  EXPECT_TRUE(messages);
  EXPECT_EQ(empty_width, 80);
  EXPECT_EQ(empty_height, 40);
  EXPECT_EQ(preferred, (gfx::Size{100, 50}));
  EXPECT_EQ(min, (gfx::Size{10, 10}));
}

TEST(ListViewTest, TheTypeAndTheExceptedRangeLimitTheSelection) {
  // What is tested: A multiple selection list of six items outside a window
  //   with items 1 to 4 selected: deselect_except(2, 3); then the list made
  //   a single selection list; selection_mode() before and after; a plain item
  //   measured by ListItem::update() in a list in a window, with a string
  //   item after it; the list's
  //   get_preferred_size() with one place at a time.
  // Success criteria: deselect_except() keeps only 2 and 3 and reports
  //   the change; a single selection list keeps only the first of them, 2.
  //   The plain item is as wide as the list and as high as the look makes a
  //   row of the font's line (13 pixels); it keeps its defaults, expanded
  //   at level 0. The list prefers its widest item and the height of all.
  // Why it matters: Haiku's SetListType() and DeselectExcept() narrow the
  //   selection; an item that does not measure itself still gets a row.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  widgets::ListView list({0, 0, 80, 40}, "list",
                         widgets::ListViewType::multiple_selection);
  for (int i = 0; i < 6; i++) {
    list.add_item(std::make_unique<widgets::StringItem>(std::to_string(i)));
  }
  list.select(1, 4);
  Window window({0, 0, 200, 100}, "plain");
  auto* in_window = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 120, 60}, "list")));
  auto owned = std::make_unique<PlainItem>();
  const PlainItem& plain = *owned;

  // When
  const widgets::ListViewType before = list.selection_mode();
  list.deselect_except(2, 3);
  const std::vector<std::int32_t> excepted = selection(list);
  list.set_selection_mode(widgets::ListViewType::single_selection);
  const widgets::ListViewType after = list.selection_mode();
  in_window->add_item(std::move(owned));
  in_window->add_item(std::make_unique<widgets::StringItem>("x"));
  float width = -1;
  in_window->get_preferred_size(&width, nullptr);
  float height = -1;
  in_window->get_preferred_size(nullptr, &height);

  // Then
  EXPECT_EQ(before, widgets::ListViewType::multiple_selection);
  EXPECT_EQ(excepted, (std::vector<std::int32_t>{2, 3}));
  EXPECT_EQ(after, widgets::ListViewType::single_selection);
  EXPECT_EQ(selection(list), std::vector<std::int32_t>{2});
  EXPECT_EQ(plain.width(), 120);
  EXPECT_EQ(plain.height(), in_window->look().list_row_height(13));
  EXPECT_EQ(width, 120);
  EXPECT_EQ(height, plain.height() + 17);
  EXPECT_TRUE(plain.is_expanded());
  EXPECT_EQ(plain.outline_level(), 0U);
}

TEST(ListViewTest, AssistiveTechnologyListsAndClicksItems) {
  // What is tested: A list of "a", a disabled "b" and a plain item outside
  //   a window, "a" selected: get_accessible_info(), get_accessible_items()
  //   (also with no place for them); perform_accessible_item_action() with
  //   click on item 2, on the disabled item, on item 5; increment on item
  //   0.
  // Success criteria: The list is a list of list items: "a" selected and
  //   clickable, "b" disabled and not clickable, the plain item without a
  //   name; each with its frame. A click selects item 2; the disabled item
  //   is not_supported, item 5 not_found, increment not the list's (an
  //   error).
  // Why it matters: Screen readers read and choose list items.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  widgets::ListView list({0, 0, 80, 40}, "list");
  list.add_item(std::make_unique<widgets::StringItem>("a"));
  auto disabled = std::make_unique<widgets::StringItem>("b");
  disabled->set_enabled(false);
  list.add_item(std::move(disabled));
  list.add_item(std::make_unique<PlainItem>());
  list.select(0);

  // When
  accessibility::AccessibleInfo info;
  list.get_accessible_info(&info);
  list.get_accessible_info(nullptr);
  std::vector<accessibility::AccessibleItem> items;
  list.get_accessible_items(&items);
  list.get_accessible_items(nullptr);
  const auto clicked = list.perform_accessible_item_action(
      2, accessibility::AccessibleAction::click, Message());
  const std::int32_t selected = list.current_selection(0);
  const auto on_disabled = list.perform_accessible_item_action(
      1, accessibility::AccessibleAction::click, Message());
  const auto beyond = list.perform_accessible_item_action(
      5, accessibility::AccessibleAction::click, Message());
  const auto incremented = list.perform_accessible_item_action(
      0, accessibility::AccessibleAction::increment, Message());

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::list);
  ASSERT_EQ(items.size(), 3U);
  EXPECT_EQ(items[0].info.role, accessibility::AccessibleRole::list_item);
  EXPECT_EQ(items[0].info.name, "a");
  EXPECT_TRUE(
      items[0].info.states.has(accessibility::AccessibleState::selected));
  EXPECT_TRUE(
      items[0].info.actions.has(accessibility::AccessibleAction::click));
  EXPECT_EQ(items[1].info.name, "b");
  EXPECT_TRUE(
      items[1].info.states.has(accessibility::AccessibleState::disabled));
  EXPECT_FALSE(
      items[1].info.actions.has(accessibility::AccessibleAction::click));
  EXPECT_TRUE(items[2].info.name.empty());
  EXPECT_EQ(items[1].frame, list.item_frame(1));
  EXPECT_TRUE(clicked.has_value());
  EXPECT_EQ(selected, 2);
  ASSERT_FALSE(on_disabled.has_value());
  EXPECT_EQ(on_disabled.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(beyond.has_value());
  EXPECT_EQ(beyond.error().code, ErrorCode::not_found);
  EXPECT_FALSE(incremented.has_value());
}

TEST(ListViewTest, SelectionsOutsideTheListAreIgnored) {
  // What is tested: A multiple selection list of "a" to "e" outside a
  //   window, item 2 selected (the anchor): select() of -1, of 3 .. 1 and
  //   of 7 .. 9; deselect() of -1; key_down() with no bytes; set_sidebar()
  //   to what it is; scroll_to() and make_empty() of an empty list;
  //   get_supported_suites() without a message. Then items swapped with
  //   the anchor (0 and 2), moved over it (0 to 3, then 4 to 0), each time
  //   followed by Down, which selects the item after the anchor.
  // Success criteria: Nothing outside the list changes the selection, and
  //   no bytes is no key. get_supported_suites() without a message is
  //   invalid_argument. The selection and the anchor follow their item:
  //   after the swap item 0 ("c") is selected and Down selects 1; moving
  //   item 0 behind the anchor moves both up by one (Down then selects 2),
  //   moving item 4 before them down by one (3, Down 4).
  // Why it matters: The anchor is where keyboard selection goes on from;
  //   it must stay on its item when items move.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  widgets::ListView list({0, 0, 80, 40}, "list",
                         widgets::ListViewType::multiple_selection);
  for (const char* label : {"a", "b", "c", "d", "e"}) {
    list.add_item(std::make_unique<widgets::StringItem>(label));
  }
  list.select(2);
  widgets::ListView empty({0, 0, 80, 40}, "empty");
  const auto text = [&list](std::int32_t index) {
    return text_at(list, index);
  };

  // When
  list.select(-1);
  list.select(3, 1);
  list.select(7, 9);
  list.deselect(-1);
  list.key_down("");
  const std::vector<std::int32_t> unchanged = selection(list);
  list.set_sidebar(false);
  const bool sidebar = list.is_sidebar();
  empty.scroll_to(3);
  empty.make_empty();
  const auto suites = list.get_supported_suites(nullptr);
  const std::string down(1, keys::down_arrow);
  (void)list.swap_items(0, 2);
  const std::vector<std::int32_t> swapped = selection(list);
  const std::string swapped_first = text(0);
  list.key_down(down);
  const std::vector<std::int32_t> after_swap = selection(list);
  list.deselect_all();
  list.select(2);
  (void)list.move_item(0, 3);
  const std::vector<std::int32_t> moved_behind = selection(list);
  list.key_down(down);
  const std::vector<std::int32_t> after_behind = selection(list);
  (void)list.move_item(4, 0);
  const std::vector<std::int32_t> moved_before = selection(list);
  list.key_down(down);
  const std::vector<std::int32_t> after_before = selection(list);
  const std::string last = text(4);

  // Then
  EXPECT_EQ(unchanged, std::vector<std::int32_t>{2});
  EXPECT_FALSE(sidebar);
  EXPECT_EQ(empty.bounds().y0, 0);
  ASSERT_FALSE(suites.has_value());
  EXPECT_EQ(suites.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(swapped, std::vector<std::int32_t>{0});
  EXPECT_EQ(swapped_first, "c");
  EXPECT_EQ(after_swap, std::vector<std::int32_t>{1});
  EXPECT_EQ(moved_behind, std::vector<std::int32_t>{1});
  EXPECT_EQ(after_behind, std::vector<std::int32_t>{2});
  EXPECT_EQ(moved_before, std::vector<std::int32_t>{3});
  EXPECT_EQ(after_before, std::vector<std::int32_t>{4});
  EXPECT_EQ(last, "c");
}

TEST(ListViewTest, AnItemOfItsOwnNamesItselfToScreenReaders) {
  // What is tested: A list with a string item, an item that overrides
  //   accessible_name() and one that does not; its accessible items.
  // Success criteria: They are called by the string item's text, by the
  //   name the item gives, and not at all.
  // Why it matters: Only string items had a name; an application with items
  //   of its own had to override the list's whole method.
  //
  // Given
  class NamedItem : public PlainItem {
   public:
    [[nodiscard]] std::string accessible_name() const override {
      return "drawn text";
    }
  };
  widgets::ListView list(gfx::Rect{0, 0, 100, 50}, "list");
  list.add_item(std::make_unique<widgets::StringItem>("one"));
  list.add_item(std::make_unique<NamedItem>());
  list.add_item(std::make_unique<PlainItem>());

  // When
  std::vector<accessibility::AccessibleItem> items;
  list.get_accessible_items(&items);

  // Then
  ASSERT_EQ(items.size(), 3U);
  EXPECT_EQ(items[0].info.name, "one");
  EXPECT_EQ(items[1].info.name, "drawn text");
  EXPECT_EQ(items[2].info.name, "");
}

TEST(ListViewTest, AListThatFitsAgainFillsItsScrollBar) {
  // What is tested: A list of 100 × 50 with a vertical scroll bar: ten
  //   items, scrolled to the last; then all but one removed.
  // Success criteria: With ten items the bar has a range and a proportion
  //   below 1; with one it is back at 0, without a range, its proportion 1.
  // Why it matters: The list kept the proportion of the longer content,
  //   other views did not; all of them share one rule now.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 100}, "lists");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list");
  widgets::ListView* const list = owned.get();
  window.add_child(std::move(owned));
  auto bar = std::make_unique<widgets::ScrollBar>(
      gfx::Rect{100, 0, 115, 50}, "bar", list, 0.0F, 0.0F,
      layout::Orientation::vertical);
  const widgets::ScrollBar* const scroll_bar = bar.get();
  window.add_child(std::move(bar));

  // When
  for (int i = 0; i < 10; i++) {
    list->add_item(std::make_unique<widgets::StringItem>("item"));
  }
  list->scroll_to(9);
  const float scrolled = scroll_bar->value();
  const float long_range = scroll_bar->range().max;
  const float part = scroll_bar->proportion();
  while (list->count_items() > 1) {
    (void)list->remove_item(1);
  }

  // Then
  EXPECT_GT(scrolled, 0);
  EXPECT_GT(long_range, 0);
  EXPECT_LT(part, 1);
  EXPECT_EQ(scroll_bar->value(), 0);
  EXPECT_EQ(scroll_bar->range().max, 0);
  EXPECT_EQ(scroll_bar->proportion(), 1);
}

// An item whose height the test sets, as a look's font would.
class SizedItem : public PlainItem {
 public:
  explicit SizedItem(const float* height) : height_(height) {}

  void update(View* /*owner*/, const text::TextSystem& /*text*/,
              const text::Font* /*font*/) override {
    set_height(*height_);
  }

 private:
  const float* height_;
};

TEST(ListViewTest, ANewLookMeasuresTheItemsAnew) {
  // What is tested: A list of 100 × 50 in a window with a vertical scroll bar
  //   and ten items of 10; the items' font makes them 20 high and the list is
  //   told the look changed; then 30 and set_sidebar().
  // Success criteria: The items lie 20, then 30 apart, and the bar's range
  //   follows: 150, then 250.
  // Why it matters: Switching the look must be like starting in it (18.7).
  //   The rows kept the old font's height, so their texts overlapped, and
  //   set_sidebar() left the bar at the old length (defect analysis
  //   2026-12-23T20-33-14, finding 8).
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  float height = 10;
  Window window({0, 0, 200, 100}, "lists");
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list")));
  const auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{100, 0, 115, 50}, "bar", list, 0.0F, 0.0F,
          layout::Orientation::vertical)));
  for (int i = 0; i < 10; i++) {
    list->add_item(std::make_unique<SizedItem>(&height));
  }
  const float before = bar->range().max;
  Message changed(msg_look_changed);

  // When
  height = 20;
  list->message_received(&changed);
  const gfx::Rect second = list->item_frame(1);
  const float after_look = bar->range().max;
  height = 30;
  list->set_sidebar(true);
  const gfx::Rect second_in_sidebar = list->item_frame(1);
  const float after_sidebar = bar->range().max;

  // Then
  EXPECT_EQ(before, 50);
  EXPECT_EQ(second.y0, 20);
  EXPECT_EQ(after_look, 150);
  EXPECT_EQ(second_in_sidebar.y0, 30);
  EXPECT_EQ(after_sidebar, 250);
}

TEST(ListViewTest, OnlyAnItemIsInvoked) {
  // What is tested: A list of two items without a selection, in a window:
  //   Enter, Space and a double click below the items; then the same with an
  //   item selected, the double click on it.
  // Success criteria: Nothing is invoked without a selection; with one, each
  //   invokes once.
  // Why it matters: The list sent its message without an index, which a
  //   program that opens the chosen item does not expect (defect analysis
  //   2026-12-23T20-33-14, finding 25).
  //
  // Given
  struct Counting : widgets::ListView {
    using widgets::ListView::ListView;
    std::expected<void, Error> invoke(const Message* /*message*/) override {
      count++;
      return {};
    }
    int count = 0;
  };
  test::FixedTextSystem text;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 200, 200}, "invoking");
  auto* list = dynamic_cast<Counting*>(window.add_child(
      std::make_unique<Counting>(gfx::Rect{0, 0, 100, 100}, "list")));
  list->add_item(std::make_unique<widgets::StringItem>("a"));
  list->add_item(std::make_unique<widgets::StringItem>("b"));
  const auto use = [list](gfx::Point where) {
    list->key_down(std::string(1, keys::enter));
    list->key_down(std::string(1, keys::space));
    for (int i = 0; i < 2; i++) {
      list->mouse_down(where);
      list->mouse_up(where);
    }
  };

  // When
  use({10, 80});
  const int without_selection = list->count;
  list->select(0);
  use({10, 5});

  // Then
  EXPECT_EQ(without_selection, 0);
  EXPECT_EQ(list->count, 3);
}

TEST(ListViewTest, APressEndsWithTheWindowsActivation) {
  // What is tested: A single selection list a b c in a window (items of 17
  //   pixels): pressed on a and moved over b, the window deactivated, the
  //   mouse then moved over c; after that a press on a.
  // Success criteria: b stays selected while the mouse moves; the new press
  //   selects a.
  // Why it matters: Whether the release still arrives in an inactive window is
  //   up to the platform; without it the selection followed a mouse whose
  //   button nobody held (defect analysis 2026-12-23T20-33-14, finding 28).
  //
  // Given
  test::FixedTextSystem text;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 200, 200}, "press");
  auto* list = dynamic_cast<widgets::ListView*>(window.add_child(
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 100}, "list")));
  for (const char* label : {"a", "b", "c"}) {
    list->add_item(std::make_unique<widgets::StringItem>(label));
  }

  // When
  list->mouse_down({10, 5});
  list->mouse_moved({10, 22}, MouseTransit::inside, nullptr);
  const std::int32_t followed = list->current_selection();
  Message deactivated(msg_window_activated);
  (void)deactivated.add_bool("active", false);
  window.dispatch_message(&deactivated, &window);
  list->mouse_moved({10, 40}, MouseTransit::inside, nullptr);
  const std::int32_t kept = list->current_selection();
  list->mouse_down({10, 5});

  // Then
  EXPECT_EQ(followed, 1);
  EXPECT_EQ(kept, 1);
  EXPECT_EQ(list->current_selection(), 0);
}

}  // namespace
