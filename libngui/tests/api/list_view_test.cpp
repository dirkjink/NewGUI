/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>

#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/one_slot.hpp"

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
  RunningList(widgets::ListViewType type, bool disable_item2 = false) {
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
  // follows the mouse without a message and is reported when it is
  // released on item 2. Down selects item 3 and scrolls it into view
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
  EXPECT_EQ(pressed, (std::vector<std::string>{"s1", "i1", "s0"}));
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
  float min = -1;
  float max = -1;
  bar->get_range(&min, &max);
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

}  // namespace
