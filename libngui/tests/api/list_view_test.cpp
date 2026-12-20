/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/one_slot.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_selected = four_char_code("sel ");
constexpr std::uint32_t msg_invoked = four_char_code("inv ");

std::string text_at(const widgets::ListView& list, std::int32_t index) {
  const auto* item =
      dynamic_cast<const widgets::StringItem*>(list.item_at(index));
  return item != nullptr ? item->text() : "?";
}

std::vector<std::int32_t> selection(const widgets::ListView& list) {
  std::vector<std::int32_t> selection;
  for (std::int32_t i = 0; list.current_selection(i) >= 0; i++) {
    selection.push_back(list.current_selection(i));
  }
  return selection;
}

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);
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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);
}

// A window with a list of 100 × 50 (100 × 102 if item 2 is disabled, with
// room for all) and six items "Item 0" to "Item 5" (item 2 disabled if
// asked). It records the selection (msg_selected) and
// invocation (msg_invoked) messages as "s" or "i" followed by the indices,
// and answers msg_ask with them and the list's scroll offset.
class ListWindow : public Window {
 public:
  ListWindow(widgets::ListViewType type, bool disable_item2)
      : Window({0, 0, 200, 150}, "lists") {
    const float height = disable_item2 ? 102.0F : 50.0F;
    auto list = std::make_unique<widgets::ListView>(
        gfx::Rect{0, 0, 100, height}, "list", type);
    for (int i = 0; i < 6; i++) {
      auto item =
          std::make_unique<widgets::StringItem>("Item " + std::to_string(i));
      if (disable_item2 && i == 2) {
        item->set_enabled(false);
      }
      list->add_item(std::move(item));
    }
    list->set_selection_message(std::make_unique<Message>(msg_selected));
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    list_ = dynamic_cast<widgets::ListView*>(add_child(std::move(list)));
    list_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_selected || message->what == msg_invoked) {
      std::string record = message->what == msg_selected ? "s" : "i";
      for (std::int32_t i = 0; auto index = message->find_int32("index", i);
           i++) {
        record += std::to_string(*index);
      }
      received_.push_back(record);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& record : received_) {
      (void)reply.add_string("received", record);
    }
    (void)reply.add_float("scroll", list_->bounds().y0);
    (void)message->send_reply(reply);
  }

 private:
  widgets::ListView* list_ = nullptr;
  std::vector<std::string> received_;
};

// A running ListWindow, activated, with a ManualClock and the fixed text
// system for the duration of a test.
class RunningList {
 public:
  explicit RunningList(widgets::ListViewType type, bool disable_item2 = false) {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<ListWindow>(type, disable_item2));
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
  }

  ~RunningList() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }
  RunningList(const RunningList&) = delete;
  RunningList& operator=(const RunningList&) = delete;
  RunningList(RunningList&&) = delete;
  RunningList& operator=(RunningList&&) = delete;

  void key(std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mouse(std::uint32_t what, std::int32_t item, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", {20, (static_cast<float>(item) * 17) + 8});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(std::int32_t item, ModifierFlags modifiers = {}) {
    mouse(msg_mouse_down, item, 1, modifiers);
    mouse(msg_mouse_up, item, 0, modifiers);
    clock_.advance(1s);
  }

  // The records so far, and the scroll offset.
  std::vector<std::string> received(float* scroll = nullptr) {
    // the list posts its messages to the window: the first answer may
    // come before them
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    (void)window_.send_message(Message(msg_ask), &reply);
    std::vector<std::string> received;
    for (std::int32_t i = 0; auto record = reply.find_string("received", i);
         i++) {
      received.emplace_back(*record);
    }
    if (scroll != nullptr) {
      *scroll = reply.get_float("scroll", -1);
    }
    return received;
  }

  ManualClock& time() { return clock_; }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Messenger window_;
};

TEST(ListViewTest, OneItemIsSelectedWithMouseAndKeys) {
  // What is tested: In a single selection list of six items of 17 pixels
  // in 50 pixels: a click on item 1 and a second one at once; the mouse
  // pressed on item 0, moved to item 2 and released there; then Down,
  // Home, End and Enter.
  // Success criteria: The click selects item 1; the second click is a
  // double click and invokes. Pressing selects item 0, the selection
  // follows the mouse to item 2 and is reported there at once (ADR-140;
  // Haiku reported it at the release); the release on item 2 reports
  // nothing more. Down selects item 3 and scrolls it into view
  // (bottom 68 − 50 = 18); Home selects item 0 at the top, End item 5 at
  // the bottom (102 − 50 = 52); Enter invokes with item 5.
  // Why it matters: Choosing from a list with mouse and keyboard works as
  // in Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::single_selection);

  // When
  list.mouse(msg_mouse_down, 1, 1);
  list.mouse(msg_mouse_up, 1, 0);
  list.click(1);
  const std::vector<std::string> clicked = list.received();
  list.mouse(msg_mouse_down, 0, 1);
  list.mouse(msg_mouse_moved, 2, 1);
  const std::vector<std::string> pressed = list.received();
  list.mouse(msg_mouse_up, 2, 0);
  const std::vector<std::string> released = list.received();
  list.key(std::string(1, keys::down_arrow));
  float down = -1;
  const std::vector<std::string> keyed = list.received(&down);
  list.key(std::string(1, keys::home));
  float home = -1;
  (void)list.received(&home);
  list.key(std::string(1, keys::end));
  list.key(std::string(1, keys::enter));
  float end = -1;
  const std::vector<std::string> all = list.received(&end);

  // Then
  EXPECT_EQ(clicked, (std::vector<std::string>{"s1", "i1"}));
  EXPECT_EQ(pressed, (std::vector<std::string>{"s1", "i1", "s0", "s2"}));
  EXPECT_EQ(released, (std::vector<std::string>{"s1", "i1", "s0", "s2"}));
  EXPECT_EQ(keyed.back(), "s3");
  EXPECT_EQ(down, 18);
  EXPECT_EQ(home, 0);
  EXPECT_EQ(end, 52);
  EXPECT_EQ(all, (std::vector<std::string>{"s1", "i1", "s0", "s2", "s3", "s0",
                                           "s5", "i5"}));
}

TEST(ListViewTest, SeveralItemsAreSelectedWithShiftAndCommand) {
  // What is tested: In a multiple selection list of six items with item 2
  // disabled, all visible: a click on item 0, Shift+click on item 3,
  // Command+click on item 1, a click on the disabled item 2; then Down,
  // Shift+Down twice, Shift+Up and Enter. Success criteria: Shift extends the
  // selection to item 3, leaving the disabled item out; Command toggles item 1;
  // a click on a disabled item deselects all. Down with nothing selected
  // selects the first item; Shift+Down extends past the disabled item, Shift+Up
  // takes the last one back. Enter invokes with all selected indices. Why it
  // matters: Selecting several items works as in Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::multiple_selection, true);

  // When
  list.click(0);
  list.click(3, Modifier::shift);
  list.click(1, Modifier::command);
  list.click(2);
  const std::vector<std::string> clicked = list.received();
  list.key(std::string(1, keys::down_arrow));
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::enter));
  const std::vector<std::string> all = list.received();

  // Then
  EXPECT_EQ(clicked, (std::vector<std::string>{"s0", "s013", "s03", "s"}));
  EXPECT_EQ(all, (std::vector<std::string>{"s0", "s013", "s03", "s", "s0",
                                           "s01", "s013", "s01", "i01"}));
}

TEST(ListViewTest, ShiftedKeysGrowAndShrinkTheSelection) {
  // What is tested: In a multiple selection list of six items of 17
  // pixels in 50 pixels: Page Down twice and Page Up twice; then a click
  // on item 1, Shift+Down, Shift+Up twice and Space; a click on item 2,
  // Shift+Home and Shift+End.
  // Success criteria: Page Down scrolls by the list's height (50), but
  // not past the last item (102 − 50 = 52); Page Up goes back by 50 and
  // not above 0, without changing the selection. Shift+Home extends the
  // Shift+Down extends item 1 by item 2; the first Shift+Up takes item 2
  // back, the second extends upwards by item 0. Space invokes with the
  // selection. Shift+Home extends the selection from item 2 to the top,
  // Shift+End from there to the end.
  // Why it matters: Selecting ranges by keyboard and paging work as in
  // Haiku.
  //
  // Given
  RunningList list(widgets::ListViewType::multiple_selection);
  const auto scrolled = [&] {
    float scroll = -1;
    (void)list.received(&scroll);
    return scroll;
  };

  // When
  list.key(std::string(1, keys::page_down));
  const float page = scrolled();
  list.key(std::string(1, keys::page_down));
  const float last = scrolled();
  list.key(std::string(1, keys::page_up));
  const float back = scrolled();
  list.key(std::string(1, keys::page_up));
  const float top = scrolled();
  list.click(1);
  list.key(std::string(1, keys::down_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::up_arrow), Modifier::shift);
  list.key(std::string(1, keys::space));
  list.click(2);
  list.key(std::string(1, keys::home), Modifier::shift);
  list.key(std::string(1, keys::end), Modifier::shift);
  const std::vector<std::string> all = list.received();

  // Then
  EXPECT_EQ(page, 50);
  EXPECT_EQ(last, 52);
  EXPECT_EQ(back, 2);
  EXPECT_EQ(top, 0);
  EXPECT_EQ(all, (std::vector<std::string>{"s1", "s12", "s1", "s01", "i01",
                                           "s2", "s012", "s012345"}));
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

// A multiple selection list of the items a, b, c ... whose
// selection_changed() runs a change once.
class ChangingList : public widgets::ListView {
 public:
  explicit ChangingList(std::string_view labels)
      : widgets::ListView({0, 0, 100, 100}, "list",
                          widgets::ListViewType::multiple_selection) {
    for (const char label : labels) {
      add_item(std::make_unique<widgets::StringItem>(std::string(1, label)));
    }
  }

  void selection_changed() override {
    const std::function<void(widgets::ListView&)> change =
        std::move(pending_change);
    pending_change = nullptr;
    if (change) {
      change(*this);
    }
  }

  [[nodiscard]] std::string labels() const {
    std::string labels;
    for (std::int32_t i = 0; i < count_items(); i++) {
      labels += text_at(*this, i);
    }
    return labels;
  }

  std::function<void(widgets::ListView&)> pending_change;
};

TEST(ListViewTest, TheSelectionHookMayChangeTheList) {
  // What is tested: Lists whose selection_changed() changes them while
  // they change the selection: remove_item() of the selected c in a b c d
  // when the hook removes a; remove_items() of two items from 0 in
  // a b c d e (a selected) when the hook selects e, and of two items
  // from 1 in a b c (a selected) when the hook empties the list;
  // swap_items() of the selected a with c in a b c when the hook empties
  // the list; do_for_each() whose function removes the last item.
  // Success criteria: remove_item() still takes out c, not the item now
  // at its old index; remove_items() reports the selection where e now
  // is (2) and takes out nothing more once the list is empty; swap_items()
  // succeeds and leaves the empty list; do_for_each() visits the items
  // still in the list, a b c.
  // Why it matters: The hook and the function are application code and
  // may change the list; the list must not then remove the wrong item,
  // read past its end or use removed items.
  //
  // Given
  ChangingList removing("abcd");
  removing.select(2);
  removing.pending_change = [](widgets::ListView& list) {
    (void)list.remove_item(0);
  };
  ChangingList selecting("abcde");
  selecting.select(0);
  selecting.pending_change = [](widgets::ListView& list) {
    list.select(4, true);
  };
  ChangingList emptying("abc");
  emptying.select(0);
  emptying.pending_change = [](widgets::ListView& list) { list.make_empty(); };
  ChangingList swapping("abc");
  swapping.select(0);
  swapping.pending_change = [](widgets::ListView& list) { list.make_empty(); };
  ChangingList walked("abcd");

  // When
  const std::unique_ptr<widgets::ListItem> removed = removing.remove_item(2);
  const bool removed_two = selecting.remove_items(0, 2);
  const bool removed_from_empty = emptying.remove_items(1, 2);
  const bool swapped = swapping.swap_items(0, 2);
  std::string visited;
  walked.do_for_each([&](widgets::ListItem* item) {
    const auto* string = dynamic_cast<const widgets::StringItem*>(item);
    visited += string != nullptr ? string->text() : "?";
    if (visited.size() == 1) {
      (void)walked.remove_item(walked.count_items() - 1);
    }
    return false;
  });

  // Then
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringItem*>(removed.get())->text(), "c");
  EXPECT_EQ(removing.labels(), "bd");
  EXPECT_TRUE(removed_two);
  EXPECT_EQ(selecting.labels(), "cde");
  EXPECT_EQ(selection(selecting), std::vector<std::int32_t>{2});
  EXPECT_TRUE(removed_from_empty);
  EXPECT_EQ(emptying.count_items(), 0);
  EXPECT_TRUE(swapped);
  EXPECT_EQ(swapping.count_items(), 0);
  EXPECT_EQ(visited, "abc");
}

// A list of the items a, b, c ... that records each notification of its
// selection: "hook" for selection_changed(), "message" for the selection
// message, and in the hook the selection at that moment.
class NotifyingList : public widgets::ListView {
 public:
  NotifyingList(std::string_view labels, widgets::ListViewType type)
      : widgets::ListView({0, 0, 100, 100}, "list", type) {
    for (const char label : labels) {
      add_item(std::make_unique<widgets::StringItem>(std::string(1, label)));
    }
    set_selection_message(std::make_unique<Message>(1));
  }

  void selection_changed() override { events.emplace_back("hook"); }

  std::expected<void, Error> invoke(const Message* message) override {
    if (message != nullptr && message == selection_message()) {
      events.emplace_back("message");
    }
    return {};
  }

  std::vector<std::string> events;
};

TEST(ListViewTest, ASingleSelectionListKeepsOneItem) {
  // What is tested: A single selection list a b c d: select(1), then
  //   select(3, true) and select(0, 2, true).
  // Success criteria: Only one item is selected after each call: 3, then
  //   0, the first of the range.
  // Why it matters: Haiku's _Select() did not look at the list type, so a
  //   single selection list held several items while invoke() reported
  //   only the first (API consistency analysis 2026-12-16T15-02-14, finding
  //   30).
  //
  // Given
  NotifyingList list("abcd", widgets::ListViewType::single_selection);
  list.select(1);

  // When
  list.select(3, true);
  const std::vector<std::int32_t> extended = selection(list);
  list.select(0, 2, true);

  // Then
  EXPECT_EQ(extended, std::vector<std::int32_t>{3});
  EXPECT_EQ(selection(list), std::vector<std::int32_t>{0});
}

TEST(ListViewTest, EveryChangeOfTheSelectionNotifiesOnceLast) {
  // What is tested: A multiple selection list a b c d with b selected:
  //   deselect() of the unselected c, swap_items() of b and c,
  //   move_item() of the selected c to 0, replace_item() of the selected
  //   item at 0.
  // Success criteria: Deselecting an unselected item notifies nothing.
  //   Swap, move and replace notify once each, hook then message; the
  //   replaced item comes back deselected.
  // Why it matters: ADR-140: a change of the selection always notifies,
  //   once and last; deselect() notified changes that were none, swap,
  //   move and replace called the hook only, and replace gave the old item
  //   back still selected (API consistency analysis 2026-12-16T15-02-14,
  //   finding 35).
  //
  // Given
  NotifyingList list("abcd", widgets::ListViewType::multiple_selection);
  list.select(1);
  list.events.clear();
  const std::vector<std::string> once{"hook", "message"};

  // When
  list.deselect(2);
  const std::vector<std::string> unselected = std::exchange(list.events, {});
  (void)list.swap_items(1, 2);
  const std::vector<std::string> swapped = std::exchange(list.events, {});
  (void)list.move_item(2, 0);
  const std::vector<std::string> moved = std::exchange(list.events, {});
  const std::unique_ptr<widgets::ListItem> replaced =
      list.replace_item(0, std::make_unique<widgets::StringItem>("x"));

  // Then
  EXPECT_TRUE(unselected.empty());
  EXPECT_EQ(swapped, once);
  EXPECT_EQ(moved, once);
  EXPECT_EQ(list.events, once);
  ASSERT_NE(replaced, nullptr);
  EXPECT_FALSE(replaced->is_selected());
  EXPECT_TRUE(selection(list).empty());
}

// A string item in the one slot of OneSlot: a new one takes the address of
// the one destroyed last.
class SlotStringItem : public widgets::StringItem {
 public:
  using widgets::StringItem::StringItem;

  static void* operator new(std::size_t size) {
    return test::OneSlot<SlotStringItem>::allocate(size);
  }

  static void operator delete(void* item) {
    test::OneSlot<SlotStringItem>::free(item);
  }
};

static_assert(sizeof(SlotStringItem) <=
              test::OneSlot<SlotStringItem>::slot_size);

TEST(ListViewTest, AnItemThatLeftIsNotMistakenForANewOneAtItsAddress) {
  // What is tested: remove_item() of the selected c in a b c d when
  // selection_changed() removes c itself and adds x at the front, which
  // gets the address c had (SlotStringItem, as MSVC's allocator may do).
  // Success criteria: x had the address of c (the case is really made);
  // remove_item() gives nothing back, and the list is x a b d.
  // Why it matters: remove_item() looked c up again by its pointer after
  // the hook and found x there: it removed the wrong item (and compared
  // a pointer to a destroyed object).
  //
  // Given
  ChangingList list("abd");
  auto c = std::make_unique<SlotStringItem>("c");
  const auto c_address = std::bit_cast<std::uintptr_t>(c.get());
  (void)list.add_item(std::move(c), 2);
  list.select(2);
  bool same_address = false;
  list.pending_change = [&](widgets::ListView& changed) {
    (void)changed.remove_item(2);
    auto x = std::make_unique<SlotStringItem>("x");
    same_address = std::bit_cast<std::uintptr_t>(x.get()) == c_address;
    (void)changed.add_item(std::move(x), 0);
  };

  // When
  const std::unique_ptr<widgets::ListItem> removed = list.remove_item(2);

  // Then
  EXPECT_TRUE(same_address);
  EXPECT_EQ(removed, nullptr);
  EXPECT_EQ(list.labels(), "xabd");
}

// A multiple selection list of the items a, b, c ... whose
// selection_changed() keeps an item selected: with nothing selected, it
// selects the first item. It counts its calls.
class KeepingList : public widgets::ListView {
 public:
  explicit KeepingList(std::string_view labels)
      : widgets::ListView({0, 0, 100, 100}, "list",
                          widgets::ListViewType::multiple_selection) {
    for (const char label : labels) {
      add_item(std::make_unique<widgets::StringItem>(std::string(1, label)));
    }
  }

  void selection_changed() override {
    calls++;
    if (current_selection() < 0 && count_items() > 0) {
      select(0);
    }
  }

  int calls = 0;
};

TEST(ListViewTest, TheSelectionHookMaySelectTheItemBeingRemoved) {
  // What is tested: Lists whose selection_changed() selects the first item
  // while nothing is selected: remove_item() of the selected a in a and in
  // a b.
  // Success criteria: Both give a back, deselected. The list of a is
  // empty: current_selection() is -1 for the first and the second
  // selected item. In a b, the hook runs once more after a is out and
  // selects b: current_selection() is 0 and b is selected.
  // Why it matters: The hook may change the list; one that keeps a
  // selection selects the item again that is being removed. The removed
  // item's index then stayed the first selected one, past the end of the
  // list (CurrentSelection(1) and Enter read a null item) or on an item
  // that is not selected.
  //
  // Given
  KeepingList single("a");
  single.select(0);
  KeepingList pair("ab");
  pair.select(0);

  // When
  const std::unique_ptr<widgets::ListItem> removed_single =
      single.remove_item(0);
  const std::unique_ptr<widgets::ListItem> removed_first = pair.remove_item(0);

  // Then
  ASSERT_NE(removed_single, nullptr);
  EXPECT_FALSE(removed_single->is_selected());
  EXPECT_EQ(single.count_items(), 0);
  EXPECT_EQ(single.current_selection(), -1);
  EXPECT_EQ(single.current_selection(1), -1);
  ASSERT_NE(removed_first, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringItem*>(removed_first.get())->text(),
            "a");
  EXPECT_FALSE(removed_first->is_selected());
  EXPECT_EQ(pair.count_items(), 1);
  EXPECT_EQ(selection(pair), std::vector<std::int32_t>{0});
  EXPECT_TRUE(pair.is_item_selected(0));
}

// A multiple selection list of the items a, b, c ... whose
// selection_changed() selects the first item while nothing is selected. It
// records what each call sees: the number of items and the first selected
// index.
class ReselectingList : public widgets::ListView {
 public:
  explicit ReselectingList(std::string_view labels)
      : widgets::ListView({0, 0, 100, 100}, "list",
                          widgets::ListViewType::multiple_selection) {
    for (const char label : labels) {
      add_item(std::make_unique<widgets::StringItem>(std::string(1, label)));
    }
  }

  void selection_changed() override {
    seen.emplace_back(count_items(), current_selection());
    if (current_selection() < 0 && count_items() > 0) {
      select(0);
    }
  }

  std::vector<std::pair<std::int32_t, std::int32_t>> seen;
};

TEST(ListViewTest, ItemsTheHookSelectsWhileTheyLeaveAreNotifiedLast) {
  // What is tested: Lists a b c with a selected whose selection_changed()
  //   selects the first item while nothing is selected: make_empty() of
  //   one, remove_items() of a and b of the other.
  // Success criteria: The hook sees the deselection (3 items, nothing
  //   selected) and its own selection of a. It is then called once more
  //   when a has left: with the empty list, or with c alone and nothing
  //   selected, where it selects c.
  // Why it matters: A change of the selection is always notified, last
  //   (ADR-140). The item the hook had selected left without a word, so
  //   the hook's last knowledge was a selection that no longer existed.
  //
  // Given
  using Seen = std::vector<std::pair<std::int32_t, std::int32_t>>;
  ReselectingList emptied("abc");
  emptied.select(0);
  emptied.seen.clear();
  ReselectingList shortened("abc");
  shortened.select(0);
  shortened.seen.clear();

  // When
  emptied.make_empty();
  const bool removed = shortened.remove_items(0, 2);

  // Then
  EXPECT_EQ(emptied.seen, (Seen{{3, -1}, {3, 0}, {0, -1}}));
  EXPECT_EQ(emptied.count_items(), 0);
  EXPECT_TRUE(removed);
  EXPECT_EQ(shortened.seen, (Seen{{3, -1}, {3, 0}, {1, -1}, {1, 0}}));
  EXPECT_EQ(text_at(shortened, 0), "c");
  EXPECT_EQ(selection(shortened), std::vector<std::int32_t>{0});
}

TEST(ListViewTest, SortingFollowsAnItemTheHookSelects) {
  // What is tested: A single selection list c b a with c selected, whose
  //   selection_changed() selects the first item again when sort_items()
  //   has deselected it; sorted by text; then b selected.
  // Success criteria: After the sort the selected c is the last item and
  //   current_selection() names it (2). Selecting b then leaves b alone
  //   selected.
  // Why it matters: sort_items() notified the deselection and sorted
  //   without looking at the selection again. The range still named index
  //   0, where a had come to lie: current_selection() and the invocation
  //   message named an item that was not selected, and the next select()
  //   found nothing to deselect, leaving two selected items in a single
  //   selection list.
  //
  // Given
  ChangingList list("cba");
  list.set_selection_mode(widgets::ListViewType::single_selection);
  list.select(0);
  list.pending_change = [](widgets::ListView& changed) { changed.select(0); };

  // When
  list.sort_items([](const widgets::ListItem* a, const widgets::ListItem* b) {
    const auto* first = dynamic_cast<const widgets::StringItem*>(a);
    const auto* second = dynamic_cast<const widgets::StringItem*>(b);
    return first->text().compare(second->text());
  });
  const std::string sorted = list.labels();
  const std::int32_t current = list.current_selection();
  const bool c_selected = list.is_item_selected(2);
  list.select(1);

  // Then
  EXPECT_EQ(sorted, "abc");
  EXPECT_EQ(current, 2);
  EXPECT_TRUE(c_selected);
  EXPECT_EQ(selection(list), std::vector<std::int32_t>{1});
  EXPECT_FALSE(list.is_item_selected(2));
}

TEST(ListViewTest, AnEmptyCallableIsRefusedBeforeAnythingChanges) {
  // What is tested: A list a b with b selected: sort_items() and
  //   do_for_each() with an empty std::function.
  // Success criteria: In a release build neither throws, the selection
  //   stays and nothing is notified; in a debug build both assert.
  // Why it matters: std::bad_function_call crossed the API, against N2.2,
  //   and sort_items() had notified the deselection by then. A programming
  //   error asserts and is ignored, never half-done (ADR-138).
  //
  // Given
  NotifyingList list("ab", widgets::ListViewType::multiple_selection);
  list.select(1);
  list.events.clear();
  const widgets::ListItemCompare no_compare;
  const std::function<bool(widgets::ListItem*)> no_function;

  // When / Then
#ifdef NDEBUG
  EXPECT_NO_THROW({
    list.sort_items(no_compare);
    list.do_for_each(no_function);
  });
  EXPECT_EQ(selection(list), std::vector<std::int32_t>{1});
  EXPECT_TRUE(list.events.empty());
#else
  EXPECT_DEATH(list.sort_items(no_compare), "without a compare function");
  EXPECT_DEATH(list.do_for_each(no_function), "without a function");
#endif
}

// A running window with a ChangingList a .. f, b .. e selected with the
// anchor on b, whose selection_changed() removes all items after b. It
// answers msg_ask with the list's labels and its selection.
class ShrinkingWindow : public Window {
 public:
  ShrinkingWindow() : Window({0, 0, 200, 150}, "lists") {
    list_ = dynamic_cast<ChangingList*>(
        add_child(std::make_unique<ChangingList>("abcdef")));
    list_->make_focus(true);
    list_->select(2, 4);
    list_->select(1, true);
    list_->pending_change = [](widgets::ListView& changed) {
      (void)changed.remove_items(2, 4);
    };
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_string("labels", list_->labels());
    for (const std::int32_t index : selection(*list_)) {
      (void)reply.add_int32("selected", index);
    }
    (void)message->send_reply(reply);
  }

 private:
  ChangingList* list_ = nullptr;
};

TEST(ListViewTest, ShrinkingTheSelectionByKeyMayChangeTheList) {
  // What is tested: A running window with a multiple selection list
  // a .. f, b .. e selected with the anchor on b; its selection_changed()
  // removes all items after b. Shift+Down, then Shift+Up and Shift+Down.
  // Success criteria: Shift+Down deselects b, the hook leaves a b, and
  // the key ends there: nothing is selected, a and b are left. The window
  // handles the keys after it too.
  // Why it matters: The hook may change the list. Shift+Down went on to
  // the items after the anchor up to the old end of the list and read a
  // null item.
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<ShrinkingWindow>());
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  EXPECT_TRUE(window.send_message(activated).has_value());
  const auto key = [&window](char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)message.add_int32(
        "modifiers",
        static_cast<std::int32_t>(ModifierFlags(Modifier::shift).raw()));
    EXPECT_TRUE(window.send_message(message).has_value());
  };
  const auto ask = [&window] {
    Message reply;
    EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
    return reply;
  };

  // When
  key(keys::down_arrow);
  const Message after_down = ask();
  key(keys::up_arrow);
  key(keys::down_arrow);
  const Message after_more = ask();
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(after_down.get_string("labels", ""), "ab");
  EXPECT_FALSE(after_down.has_int32("selected"));
  EXPECT_EQ(after_more.get_string("labels", ""), "ab");
}

TEST(ListViewTest, TheScrollBarCoversAllItems) {
  // What is tested: A list of 100 × 50 in a ScrollView with a vertical
  // scroll bar, six items of 17 pixels added after attaching; then the
  // list focused.
  // Success criteria: The scroll range is all items' height less the
  // list's, 102 − 50; the proportion is the visible part, the small step
  // an item and the large step a page. Focusing the list highlights the
  // scroll view's border.
  // Why it matters: A long list is scrolled through its scroll view.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 200, 100}, "lists");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));

  // When
  for (int i = 0; i < 6; i++) {
    list.add_item(
        std::make_unique<widgets::StringItem>("Item " + std::to_string(i)));
  }
  list.make_focus(true);
  widgets::ScrollBar* bar = scroll.scroll_bar(layout::Orientation::vertical);
  ASSERT_NE(bar, nullptr);
  const float min = bar->range().min;
  const float max = bar->range().max;
  float small_step = -1;
  float large_step = -1;
  bar->get_steps(&small_step, &large_step);

  // Then
  EXPECT_EQ(list.bounds().height(), 50);
  EXPECT_EQ(min, 0);
  EXPECT_EQ(max, 102 - 50);
  EXPECT_FLOAT_EQ(bar->proportion(), 50.0F / 102);
  EXPECT_EQ(small_step, 17);
  EXPECT_EQ(large_step, 50);
  EXPECT_TRUE(scroll.is_border_highlighted());
  text::TextSystem::set_default(nullptr);
}

// A list item that draws nothing and is measured by ListItem::update().
class PlainItem : public widgets::ListItem {
 public:
  void draw_item(View* /*owner*/, look::DrawContext& /*context*/,
                 gfx::Rect /*frame*/, const gfx::Color& /*text_color*/,
                 bool /*complete*/) override {}
};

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);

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

// An item that records the text color the list gives it.
class ColorItem : public widgets::StringItem {
 public:
  using widgets::StringItem::StringItem;

  void draw_item(View* owner, look::DrawContext& context, gfx::Rect frame,
                 const gfx::Color& text_color, bool complete) override {
    color = text_color;
    widgets::StringItem::draw_item(owner, context, frame, text_color, complete);
  }

  gfx::Color color{0, 0, 0, 0};
};

TEST(ListViewTest, DisabledItemsAreDrawnFainter) {
  // What is tested: A list in a window with an enabled and a disabled item,
  //   drawn with Haiku's light colors and with the dark ones; the disabled
  //   item replaced by a plain item of another height.
  // Success criteria: On the light colors (dark text) a disabled item's
  //   text is lighter than an enabled one's, on the dark colors (light
  //   text) darker. The replacement of another height moves the vertical
  //   bar's range.
  // Why it matters: Haiku tints the text of disabled items toward the
  //   background, whichever the scheme.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 200, 100}, "colors");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 20}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, false,
          true)));
  auto enabled = std::make_unique<ColorItem>("on");
  const ColorItem& on = *enabled;
  auto disabled = std::make_unique<ColorItem>("off");
  disabled->set_enabled(false);
  const ColorItem& off = *disabled;
  list.add_item(std::move(enabled));
  list.add_item(std::move(disabled));
  const auto draw = [&list](const look::Palette& palette) {
    const gfx::extension::Caps caps;
    const test::FixedTextSystem text;
    list.invalidate();
    (void)list.record_tree(
        {.caps = caps, .palette = palette, .text = text, .scale = 1});
  };
  const auto brightness = [](const gfx::Color& color) {
    return color.r + color.g + color.b;
  };
  const float max_before =
      scroll.scroll_bar(layout::Orientation::vertical)->range().max;

  // When
  draw(look::Palette::light());
  const float light_on = brightness(on.color);
  const float light_off = brightness(off.color);
  draw(look::Palette::dark());
  const float dark_on = brightness(on.color);
  const float dark_off = brightness(off.color);
  (void)list.replace_item(1, std::make_unique<PlainItem>());
  const float max_after =
      scroll.scroll_bar(layout::Orientation::vertical)->range().max;
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_GT(light_off, light_on);
  EXPECT_LT(dark_off, dark_on);
  EXPECT_EQ(max_before, 34 - 20);
  EXPECT_EQ(max_after, 17 + list.look().list_row_height(13) - 20);
}

// The window "Lists" of a DrivenList: it records the selection and
// invocation messages of its list as ListWindow does.
class RecordingWindow : public Window {
 public:
  RecordingWindow()
      : Window({100, 100, 400, 300}, "Lists", WindowLook::titled) {}

  void message_received(Message* message) override {
    if (message->what != msg_selected && message->what != msg_invoked) {
      Window::message_received(message);
      return;
    }
    std::string record = message->what == msg_selected ? "s" : "i";
    for (std::int32_t i = 0; auto index = message->find_int32("index", i);
         i++) {
      record += std::to_string(*index);
    }
    received.push_back(record);
  }

  std::vector<std::string> received;
};

// A list that reports the drags it is asked to start, and starts them.
class DraggingList : public widgets::ListView {
 public:
  using widgets::ListView::ListView;

  bool initiate_drag(gfx::Point /*where*/, std::int32_t index,
                     bool was_selected) override {
    drags.push_back(std::to_string(index) + (was_selected ? "+" : "-"));
    return true;
  }

  std::vector<std::string> drags;
};

// An application with the window "Lists" (RecordingWindow) and a list "list"
// of 100 x \a height at 0, 0 with \a labels (items of 17 pixels; a label
// starting with "!" is disabled), on the test clock; a DraggingList if asked.
class DrivenList {
 public:
  DrivenList(widgets::ListViewType type, const std::vector<std::string>& labels,
             float height = 50, bool dragging = false)
      : app_("application/x-vnd.ngui-list-view-test"), driver_(app_) {
    text::TextSystem::set_default(&text_);
    auto window = std::make_unique<RecordingWindow>();
    std::unique_ptr<widgets::ListView> list =
        dragging ? std::make_unique<DraggingList>(gfx::Rect{0, 0, 100, height},
                                                  "list", type)
                 : std::make_unique<widgets::ListView>(
                       gfx::Rect{0, 0, 100, height}, "list", type);
    for (const std::string& label : labels) {
      auto item = std::make_unique<widgets::StringItem>(label);
      item->set_enabled(!label.starts_with("!"));
      list->add_item(std::move(item));
    }
    list->set_selection_message(std::make_unique<Message>(msg_selected));
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    (void)window->add_child(std::move(list));
    window->show();
    messenger_ = *Looper::run(std::move(window));
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    window_ = driver_.window("Lists");
    window_.platform_window()->activate();
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  ~DrivenList() {
    (void)messenger_.send_message(msg_quit_requested);
    (void)messenger_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }
  DrivenList(const DrivenList&) = delete;
  DrivenList& operator=(const DrivenList&) = delete;
  DrivenList(DrivenList&&) = delete;
  DrivenList& operator=(DrivenList&&) = delete;

  test::Driver& driver() { return driver_; }

  // \a work's result for the list, on the window's thread.
  template <typename Work>
  auto with(Work work) {
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    return window_.find<widgets::ListView>("list").with<widgets::ListView>(
        work);
  }

  // The selection and invocation messages so far ("s" or "i" and the
  // indices).
  std::vector<std::string> received() {
    return with([](widgets::ListView& list) {
             return dynamic_cast<RecordingWindow*>(list.window())->received;
           })
        .value_or(std::vector<std::string>{});
  }

  // The selected indices.
  std::vector<std::int32_t> selected() {
    return with([](widgets::ListView& list) { return selection(list); })
        .value_or(std::vector<std::int32_t>{});
  }

  // The list's scroll offset.
  float scroll() {
    return with([](widgets::ListView& list) { return list.bounds().y0; })
        .value_or(-1.0F);
  }

  // The mouse event \a what at \a where in the window.
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons = 1,
             ModifierFlags modifiers = {}) {
    platform::HeadlessWindow* platform = window_.platform_window();
    ASSERT_NE(platform, nullptr);
    Message message(what);
    (void)message.add_int64("when", Clock::get_default().now().count());
    const gfx::Point offset = platform->frame_layout().content_offset;
    (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
    (void)message.add_int32("buttons", what == msg_mouse_up ? 0 : buttons);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    EXPECT_TRUE(platform->send(message).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // A click at \a where; the clock moves on by \a after.
  void click(gfx::Point where, ModifierFlags modifiers = {},
             Clock::Time after = 1s) {
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
    EXPECT_TRUE(driver_.advance(after).has_value());
  }

  // The key \a key with \a modifiers.
  void key(char key, ModifierFlags modifiers = {}) {
    EXPECT_TRUE(driver_.key(key, modifiers).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Scripting: \a message to the list, the reply.
  Message script(Message message) {
    (void)message.add_specifier("View", "list");
    (void)message.add_specifier("Window", "Lists");
    Message reply;
    EXPECT_TRUE(Messenger(&app_).send_message(message, &reply, 5s).has_value());
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    return reply;
  }

 private:
  test::TestEnvironment environment_;
  test::FixedTextSystem text_;
  Application app_;
  test::Driver driver_;
  Messenger messenger_;
  test::WindowRef window_;
};

// The labels "Item 0" to "Item \a count - 1"; those in \a disabled start
// with "!".
std::vector<std::string> numbered(int count,
                                  std::initializer_list<int> disabled = {}) {
  std::vector<std::string> labels;
  for (int i = 0; i < count; i++) {
    const bool off = std::ranges::find(disabled, i) != disabled.end();
    labels.push_back((off ? "!Item " : "Item ") + std::to_string(i));
  }
  return labels;
}

TEST(ListViewTest, TheMouseBeyondTheListPicksTheEnds) {
  // What is tested: In a single selection list of six items of 17 pixels
  //   in 50: item 0 pressed, the mouse moved above the list, below all
  //   items, beside the list, above it again, and released below all items;
  //   then pressed twice on item 1 without a release in between and released.
  // Success criteria: Above the list the first item stays; below all items
  //   the selection follows to the last one (5) and the list scrolls to it
  //   (52), beside the list nothing changes; just above it again the
  //   selection follows to the item there (2) and the list scrolls up to it
  //   (34). Released off the items, the item pressed (0) is selected again,
  //   as in Haiku. Each of these changes sends the selection message once
  //   (0, 5, 2, 0). A second press while the first is held is not a new
  //   click: item 1 is selected once.
  // Why it matters: Dragging past the ends of a list scrolls it to them;
  //   releasing off the list takes the choice back.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(6));

  // When
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, -10});
  const std::vector<std::int32_t> above = list.selected();
  list.mouse(msg_mouse_moved, {20, 150});
  const std::vector<std::int32_t> below = list.selected();
  const float scrolled = list.scroll();
  list.mouse(msg_mouse_moved, {150, 20});
  const std::vector<std::int32_t> beside = list.selected();
  list.mouse(msg_mouse_moved, {20, -10});
  const std::vector<std::int32_t> back_above = list.selected();
  const float back_at_top = list.scroll();
  list.mouse(msg_mouse_up, {20, 150});
  const std::vector<std::int32_t> released = list.selected();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.with([](widgets::ListView& view) {
    view.scroll_to(gfx::Point{0, 0});
    return true;
  });
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_up, {20, 25});

  // Then
  EXPECT_EQ(above, std::vector<std::int32_t>{0});
  EXPECT_EQ(below, std::vector<std::int32_t>{5});
  EXPECT_EQ(scrolled, 52);
  EXPECT_EQ(beside, std::vector<std::int32_t>{5});
  EXPECT_EQ(back_above, std::vector<std::int32_t>{2});
  EXPECT_EQ(back_at_top, 34);
  EXPECT_EQ(released, std::vector<std::int32_t>{0});
  EXPECT_EQ(list.received(),
            (std::vector<std::string>{"s0", "s5", "s2", "s0", "s1"}));
}

TEST(ListViewTest, TheSelectionIsNotifiedWhileItFollowsTheMouse) {
  // What is tested: In a single selection list of four items of 17 pixels
  //   with item 2 disabled: item 0 pressed, the mouse moved to item 1, moved
  //   within item 1, over the disabled item 2 and to item 3 and released
  //   there; item 0 pressed, the mouse moved to item 1 and back and released
  //   on item 0; item 1 pressed and released below all items.
  // Success criteria: The selection message is sent once for each item the
  //   selection reaches, when it reaches it (0, 1, 3); a move within an
  //   item, a move over the disabled item and the release on the item that
  //   is selected already send nothing. Back on the pressed item the
  //   messages are 0, 1, 0. Released off the items with the pressed item
  //   still selected, only the press sent a message (1).
  // Why it matters: ADR-140: a change of a list's selection always
  //   notifies, from user input too, and what changes nothing notifies
  //   nothing. The selection followed the mouse silently, so an application
  //   that mirrors it from the message saw it only at the release, and a
  //   release off the items reported a selection that had not changed.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(4, {2}),
                  102);

  // When
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, 25});
  list.mouse(msg_mouse_moved, {20, 28});
  list.mouse(msg_mouse_moved, {20, 42});
  const std::vector<std::int32_t> over_disabled = list.selected();
  list.mouse(msg_mouse_moved, {20, 59});
  const std::vector<std::string> before_release = list.received();
  list.mouse(msg_mouse_up, {20, 59});
  const std::vector<std::string> followed = list.received();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 8});
  list.mouse(msg_mouse_moved, {20, 25});
  list.mouse(msg_mouse_moved, {20, 8});
  list.mouse(msg_mouse_up, {20, 8});
  const std::vector<std::string> back = list.received();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_up, {20, 90});

  // Then
  EXPECT_EQ(over_disabled, std::vector<std::int32_t>{1});
  EXPECT_EQ(before_release, (std::vector<std::string>{"s0", "s1", "s3"}));
  EXPECT_EQ(followed, before_release);
  EXPECT_EQ(back,
            (std::vector<std::string>{"s0", "s1", "s3", "s0", "s1", "s0"}));
  EXPECT_EQ(list.received(), (std::vector<std::string>{"s0", "s1", "s3", "s0",
                                                       "s1", "s0", "s1"}));
  EXPECT_EQ(list.selected(), std::vector<std::int32_t>{1});
}

TEST(ListViewTest, AListTakenOutOfItsWindowLetsGoOfThePress) {
  // What is tested: A single selection list a b c in a window (items of 17
  //   pixels): pressed on a, taken out of the window and added again
  //   without a release, the mouse then moved over c; after that a press on
  //   b.
  // Success criteria: a stays selected while the mouse moves; the new press
  //   selects b.
  // Why it matters: The window drops the mouse capture of a view that
  //   leaves, so the release never reaches it. The list kept the press: the
  //   selection followed a mouse that merely passed over it, and the next
  //   press was taken for a second button and ignored.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 200, 200}, "press");
  auto* list = dynamic_cast<widgets::ListView*>(
      window.add_child(std::make_unique<widgets::ListView>(
          gfx::Rect{0, 0, 100, 100}, "list",
          widgets::ListViewType::single_selection)));
  for (const char* label : {"a", "b", "c"}) {
    list->add_item(std::make_unique<widgets::StringItem>(label));
  }

  // When
  list->mouse_down({10, 5});
  const std::vector<std::int32_t> pressed = selection(*list);
  std::unique_ptr<View> taken = list->remove_self();
  (void)window.add_child(std::move(taken));
  list->mouse_moved({10, 40}, MouseTransit::inside, nullptr);
  const std::vector<std::int32_t> moved = selection(*list);
  list->mouse_down({10, 22});
  const std::vector<std::int32_t> pressed_again = selection(*list);
  list->mouse_up({10, 22});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(pressed, std::vector<std::int32_t>{0});
  EXPECT_EQ(moved, std::vector<std::int32_t>{0});
  EXPECT_EQ(pressed_again, std::vector<std::int32_t>{1});
}

// A single selection list a b c that takes itself out of its parent, into
// *holder, when its selection changes. It counts its selection messages.
class LeavingList : public widgets::ListView {
 public:
  LeavingList()
      : widgets::ListView({0, 0, 100, 100}, "list",
                          widgets::ListViewType::single_selection) {
    for (const char* label : {"a", "b", "c"}) {
      add_item(std::make_unique<widgets::StringItem>(label));
    }
    set_selection_message(std::make_unique<Message>(msg_selected));
  }

  void selection_changed() override {
    if (holder != nullptr && parent() != nullptr) {
      *holder = remove_self();
    }
  }

  std::expected<void, Error> invoke(const Message* message) override {
    if (message != nullptr && message == selection_message()) {
      messages++;
    }
    return {};
  }

  std::unique_ptr<View>* holder = nullptr;
  int messages = 0;
};

TEST(ListViewTest, TheSelectionHookMayTakeTheListOutOfItsWindow) {
  // What is tested: A list a b c in a window whose selection_changed()
  //   takes the list out of the window and keeps it: pressed on b, then the
  //   mouse moved over c.
  // Success criteria: b is selected and the list is out of the window; the
  //   selection message is still sent, once; the mouse moving on changes
  //   nothing more.
  // Why it matters: A list that closes when an item is chosen may take
  //   itself out in the hook, as long as it stays alive: the list sends its
  //   message and finishes the press after the hook returns.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 200, 200}, "leaving");
  std::unique_ptr<View> taken;
  auto owned = std::make_unique<LeavingList>();
  owned->holder = &taken;
  auto* list = dynamic_cast<LeavingList*>(window.add_child(std::move(owned)));

  // When
  list->mouse_down({10, 22});
  const bool left = taken.get() == list && list->window() == nullptr;
  const int messages = list->messages;
  list->mouse_moved({10, 40}, MouseTransit::inside, nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(left);
  EXPECT_EQ(messages, 1);
  EXPECT_EQ(selection(*list), std::vector<std::int32_t>{1});
}

TEST(ListViewTest, ClicksBelowTheItemsSelectNothing) {
  // What is tested: In a single selection list of two items in 50 pixels:
  //   a click below the items; pressed below them, moved there and released
  //   on item 0;
  //   pressed below them and released outside the list.
  // Success criteria: A click or a move below the items changes nothing;
  //   released on
  //   item 0 it selects item 0 (Haiku's MouseUp() selects where the mouse
  //   is released); released outside nothing more happens.
  // Why it matters: The empty part of a list is not an item.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(2));

  // When
  list.click({20, 45});
  const std::vector<std::string> below = list.received();
  list.mouse(msg_mouse_down, {20, 45});
  list.mouse(msg_mouse_moved, {20, 40});
  const std::vector<std::int32_t> moved_below = list.selected();
  list.mouse(msg_mouse_up, {20, 8});
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.mouse(msg_mouse_down, {20, 45});
  list.mouse(msg_mouse_up, {20, 120});

  // Then
  EXPECT_TRUE(below.empty());
  EXPECT_TRUE(moved_below.empty());
  EXPECT_EQ(list.received(), std::vector<std::string>{"s0"});
  EXPECT_EQ(list.selected(), std::vector<std::int32_t>{0});
}

TEST(ListViewTest, ADoubleClickOnADisabledItemOnlyDeselects) {
  // What is tested: In a multiple selection list of four items with item 2
  //   disabled: item 0 clicked; item 2 clicked twice quickly; item 1
  //   clicked, then Command+clicked twice quickly; Shift+clicks on item 3,
  //   item 0 and item 1; in a single selection
  //   list, item 1 clicked and Command+clicked.
  // Success criteria: A click on the disabled item deselects all, the
  //   second one too and invokes nothing. Command+click toggles item 1 off;
  //   the quick second Command+click is no double click on a selected item
  //   (nothing is selected) and toggles it on again. Shift extends to item
  //   3 (leaving out the disabled item) and to item 0; Shift+click inside
  //   the selection cuts it back to item 1. In the single
  //   selection list Command+click deselects the selected item; its message
  //   names index -1, as Haiku's does.
  // Why it matters: A double click invokes only what is selected; disabled
  //   items never are.
  //
  // Given
  std::vector<std::string> multiple;
  std::vector<std::string> single;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(4, {2}),
                    102);
    list.click({20, 8});
    list.click({20, 42}, {}, 100ms);
    list.click({20, 42});
    list.click({20, 25});
    list.click({20, 25}, Modifier::command, 100ms);
    list.click({20, 25}, Modifier::command);
    list.click({20, 59}, Modifier::shift);
    list.click({20, 8}, Modifier::shift);
    list.click({20, 25}, Modifier::shift);
    multiple = list.received();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, numbered(4));
    list.click({20, 25});
    list.click({20, 25}, Modifier::command);
    single = list.received();
  }

  // Then
  EXPECT_EQ(multiple, (std::vector<std::string>{"s0", "s", "s1", "s", "s1",
                                                "s13", "s013", "s01"}));
  EXPECT_EQ(single, (std::vector<std::string>{"s1", "s-1"}));
}

TEST(ListViewTest, AListMayStartADragFromAnItem) {
  // What is tested: In a single selection list whose initiate_drag() starts
  //   drags: item 1 pressed, the mouse moved 3 pixels, then 10 pixels to
  //   item 2 and released there; item 2 pressed and moved 10 pixels.
  // Success criteria: A move of less than 5 pixels starts no drag; the
  //   move of 10 asks to drag item 1, which was not selected before the
  //   press ("1-"), once. While dragging the selection stays on item 1,
  //   and the release keeps it. The drag from item 2 says it was selected
  //   ("2+").
  // Why it matters: Lists are drag sources (Tracker, Mail's attachments);
  //   a drag must not change the selection.
  //
  // Given
  DrivenList list(widgets::ListViewType::single_selection, numbered(4), 50,
                  true);
  const auto drags = [&list] {
    return list
        .with([](widgets::ListView& view) {
          return dynamic_cast<DraggingList&>(view).drags;
        })
        .value_or(std::vector<std::string>{});
  };

  // When
  list.mouse(msg_mouse_down, {20, 25});
  list.mouse(msg_mouse_moved, {20, 28});
  const std::vector<std::string> small = drags();
  list.mouse(msg_mouse_moved, {20, 38});
  list.mouse(msg_mouse_moved, {20, 40});
  const std::vector<std::int32_t> dragging = list.selected();
  list.mouse(msg_mouse_up, {20, 40});
  const std::vector<std::int32_t> dropped = list.selected();
  ASSERT_TRUE(list.driver().advance(1s).has_value());
  list.click({20, 42});
  list.mouse(msg_mouse_down, {20, 42});
  list.mouse(msg_mouse_moved, {30, 42});
  list.mouse(msg_mouse_up, {30, 42});

  // Then
  EXPECT_TRUE(small.empty());
  EXPECT_EQ(dragging, std::vector<std::int32_t>{1});
  EXPECT_EQ(dropped, std::vector<std::int32_t>{1});
  EXPECT_EQ(drags(), (std::vector<std::string>{"1-", "2+"}));
}

TEST(ListViewTest, KeysAtTheEndsAndOtherKeysChangeNothing) {
  // What is tested: In a multiple selection list of six items with item 2
  //   disabled, all in view: item 3 clicked, Shift+Up three times (to
  //   item 0), Shift+Down twice; Up at the first item, Down at the last;
  //   the key "a". An empty list: Page Down.
  // Success criteria: Shift+Up extends past the disabled item: {0, 1, 3};
  //   at the top it does nothing more;
  //   Shift+Down then shrinks from the top, skipping the disabled item:
  //   {1, 3}, then {3}. Up at the first and Down at the last item keep
  //   them; "a" is not the list's and changes nothing. An empty list does
  //   not scroll.
  // Why it matters: Keyboard selection must stop at the ends and skip
  //   items that cannot be chosen.
  //
  // Given
  std::vector<std::string> received;
  std::vector<std::int32_t> first;
  std::vector<std::int32_t> last;
  float empty_scroll = -1;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(6, {2}),
                    102);
    list.click({20, 59});
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::up_arrow, Modifier::shift);
    list.key(keys::down_arrow, Modifier::shift);
    list.key(keys::down_arrow, Modifier::shift);
    received = list.received();
    list.key(keys::home);
    list.key(keys::up_arrow);
    first = list.selected();
    list.key(keys::end);
    list.key(keys::down_arrow);
    list.key('a');
    last = list.selected();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, {});
    list.key(keys::page_down);
    empty_scroll = list.scroll();
  }

  // Then
  EXPECT_EQ(received,
            (std::vector<std::string>{"s3", "s13", "s013", "s13", "s3"}));
  EXPECT_EQ(first, std::vector<std::int32_t>{0});
  EXPECT_EQ(last, std::vector<std::int32_t>{5});
  EXPECT_EQ(empty_scroll, 0);
}

TEST(ListViewTest, ScriptsSelectAndInvokeAWholeSelection) {
  // What is tested: Scripting a multiple selection list of four items:
  //   set "Selection" true (direct), execute "Selection", set it false; set
  //   "Selection" of the last item (reverse index 1) true; set "Selection"
  //   of item 1 and of all without data, and of item 9; get "Suites" and the
  //   supported suites. Then execute "Item" with a range of two in a single
  //   selection list.
  // Success criteria: All four are selected and invoked, then deselected;
  //   reverse index 1, counted from the end, selects item 3. Without data the
  //   reply is an error, item 9 is out_of_range. The suites begin with
  //   "suite/vnd.Be-list-view", then the view's. A range of two in a single
  //   selection list is invalid_argument.
  // Why it matters: Haiku's list scripting (specification 20.7) lets tests
  //   and remote scripts choose and invoke entries.
  //
  // Given
  std::vector<std::string> received;
  Message without_data;
  Message whole_without_data;
  Message beyond;
  Message suites;
  Message supported;
  Message two_in_single;
  std::vector<std::string> single_received;

  // When
  {
    DrivenList list(widgets::ListViewType::multiple_selection, numbered(4));
    const auto selection_set = [&list](bool on) {
      Message message(msg_set_property);
      (void)message.add_bool("data", on);
      (void)message.add_specifier("Selection");
      return list.script(message);
    };
    (void)selection_set(true);
    Message execute(msg_execute_property);
    (void)execute.add_specifier("Selection");
    (void)list.script(execute);
    (void)selection_set(false);
    Message reverse(reverse_index_specifier);
    (void)reverse.add_string("property", "Selection");
    (void)reverse.add_int32("index", 1);
    Message last(msg_set_property);
    (void)last.add_bool("data", true);
    (void)last.add_specifier(reverse);
    (void)list.script(last);
    Message no_data(msg_set_property);
    (void)no_data.add_specifier("Selection", 1);
    without_data = list.script(no_data);
    Message all_no_data(msg_set_property);
    (void)all_no_data.add_specifier("Selection");
    whole_without_data = list.script(all_no_data);
    Message nine(msg_set_property);
    (void)nine.add_bool("data", true);
    (void)nine.add_specifier("Selection", 9);
    beyond = list.script(nine);
    Message ask_suites(msg_get_property);
    (void)ask_suites.add_specifier("Suites");
    suites = list.script(ask_suites);
    supported = list.script(Message(msg_get_supported_suites));
    received = list.received();
  }
  {
    DrivenList list(widgets::ListViewType::single_selection, numbered(4));
    Message range(msg_execute_property);
    (void)range.add_specifier("Item", 0, 2);
    two_in_single = list.script(range);
    single_received = list.received();
  }

  // Then
  EXPECT_EQ(received, (std::vector<std::string>{"s0123", "i0123", "s", "s3"}));
  EXPECT_FALSE(scripting_result(without_data).has_value());
  EXPECT_FALSE(scripting_result(whole_without_data).has_value());
  ASSERT_FALSE(scripting_result(beyond).has_value());
  EXPECT_EQ(scripting_result(beyond).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-list-view");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""), "suite/vnd.Be-view");
  EXPECT_EQ(supported.get_string("suites", ""), "suite/vnd.Be-list-view");
  ASSERT_FALSE(scripting_result(two_in_single).has_value());
  EXPECT_EQ(scripting_result(two_in_single).error().code,
            ErrorCode::invalid_argument);
  EXPECT_TRUE(single_received.empty());
}

TEST(ListViewTest, AHorizontalBarCoversTheWidestItem) {
  // What is tested: A list of 100 x 50 in a scroll view with both bars, in
  //   a window: two short items; then a long item of 30 characters (210
  //   pixels); then the scroll view made 50 pixels wider; then the list
  //   emptied.
  // Success criteria: With the short items the horizontal bar has no range;
  //   with the long one its range is the item's width less the bar's
  //   (210 - 101) and its proportion the visible part. Wider, the list is
  //   laid out anew and the range shrinks by 50. Empty, the bars have no
  //   range.
  // Why it matters: Wide items are reached by scrolling sideways, as in
  //   Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 300, 200}, "wide");
  auto owned =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 100, 50}, "list");
  widgets::ListView& list = *owned;
  auto& scroll = dynamic_cast<widgets::ScrollView&>(
      *window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(owned), follow_left_top, ViewFlags{}, true,
          true)));
  widgets::ScrollBar* bar = scroll.scroll_bar(layout::Orientation::horizontal);
  const auto range = [bar] {
    const float max = bar->range().max;
    return max;
  };
  list.set_resizing_mode(follow_all);

  // When
  list.add_item(std::make_unique<widgets::StringItem>("a"));
  list.add_item(std::make_unique<widgets::StringItem>("b"));
  const float short_items = range();
  list.add_item(std::make_unique<widgets::StringItem>(std::string(30, 'x')));
  const float long_item = range();
  const float bar_width = bar->bounds().width();
  scroll.resize_by(50, 0);
  const float wider = range();
  list.make_empty();
  const float emptied = range();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(short_items, 0);
  EXPECT_EQ(
      long_item,
      std::round(210 + list.look().default_label_spacing(fixed) - bar_width));
  EXPECT_EQ(wider, long_item - 50);
  EXPECT_EQ(emptied, 0);
}

}  // namespace
