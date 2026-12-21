/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The selection of a ListView and its hooks: what a hook may do to the
// list while the selection changes, how often and in which order
// changes are notified, and lists that keep one item.

#include "api/list_view_items.hpp"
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
using namespace ngui::test;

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

TEST(ListViewSelectionTest, TheSelectionHookMayChangeTheList) {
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

TEST(ListViewSelectionTest, ASingleSelectionListKeepsOneItem) {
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

TEST(ListViewSelectionTest, EveryChangeOfTheSelectionNotifiesOnceLast) {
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

TEST(ListViewSelectionTest, AnItemThatLeftIsNotMistakenForANewOneAtItsAddress) {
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

TEST(ListViewSelectionTest, TheSelectionHookMaySelectTheItemBeingRemoved) {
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

TEST(ListViewSelectionTest, ItemsTheHookSelectsWhileTheyLeaveAreNotifiedLast) {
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

TEST(ListViewSelectionTest, SortingFollowsAnItemTheHookSelects) {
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

TEST(ListViewSelectionTest, AnEmptyCallableIsRefusedBeforeAnythingChanges) {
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

TEST(ListViewSelectionTest, ShrinkingTheSelectionByKeyMayChangeTheList) {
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
    (void)add_modifiers(message, ModifierFlags(Modifier::shift));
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

TEST(ListViewSelectionTest, TheSelectionHookMayTakeTheListOutOfItsWindow) {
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

}  // namespace
