/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/list_view.hpp>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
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

constexpr std::uint32_t kAsk = FourCharCode("ASK ");
constexpr std::uint32_t kSelected = FourCharCode("sel ");
constexpr std::uint32_t kInvoked = FourCharCode("inv ");

std::string TextAt(const BListView& list, int32 index) {
  const auto* item = dynamic_cast<const BStringItem*>(list.ItemAt(index));
  return item != nullptr ? item->Text() : "?";
}

std::vector<int32> Selection(const BListView& list) {
  std::vector<int32> selection;
  for (int32 i = 0; list.CurrentSelection(i) >= 0; i++) {
    selection.push_back(list.CurrentSelection(i));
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
  // items lie one below the other, IndexOf() finds them by y, and the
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
  BWindow window({0, 0, 200, 100}, "lists");
  auto owned = std::make_unique<BListView>(gfx::Rect{0, 0, 100, 50}, "list",
                                           BListViewType::MultipleSelection);
  BListView& list = *owned;
  list.AddItem(std::make_unique<BStringItem>("zero"));
  list.AddItem(std::make_unique<BStringItem>("two"));

  // When
  window.AddChild(std::move(owned));
  list.AddItem(std::make_unique<BStringItem>("one"), 1);
  list.AddItem(std::make_unique<BStringItem>("three"));
  float width = 0;
  float height = 0;
  list.GetPreferredSize(&width, &height);
  const gfx::Rect second = list.ItemFrame(1);
  list.Select(1);
  list.Select(3, true);
  const std::vector<int32> selected = Selection(list);
  const std::unique_ptr<BListItem> removed = list.RemoveItem(0);
  const std::vector<int32> afterRemove = Selection(list);
  const bool moved = list.MoveItem(2, 0);
  const std::vector<int32> afterMove = Selection(list);
  const bool swapped = list.SwapItems(0, 2);
  const std::vector<int32> afterSwap = Selection(list);
  const std::string swappedFirst = TextAt(list, 0);
  const std::unique_ptr<BListItem> replaced =
      list.ReplaceItem(1, std::make_unique<BStringItem>("uno"));
  const std::vector<int32> afterReplace = Selection(list);
  list.SortItems([](const BListItem* a, const BListItem* b) {
    return std::strcmp(static_cast<const BStringItem*>(a)->Text().c_str(),
                       static_cast<const BStringItem*>(b)->Text().c_str());
  });
  const std::vector<std::string> sorted = {TextAt(list, 0), TextAt(list, 1),
                                           TextAt(list, 2)};
  const std::vector<int32> afterSort = Selection(list);
  const bool removedSome = list.RemoveItems(1, 5);
  const int32 left = list.CountItems();
  list.MakeEmpty();

  // Then
  EXPECT_EQ(second, (gfx::Rect{0, 17, 100, 34}));
  EXPECT_EQ(list.IsEmpty(), true);
  EXPECT_EQ(width, 7 * 5 + list.Look().default_label_spacing(fixed));
  EXPECT_EQ(height, 4 * 17);
  EXPECT_EQ(selected, (std::vector<int32>{1, 3}));
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(static_cast<BStringItem&>(*removed).Text(), "zero");
  EXPECT_EQ(afterRemove, (std::vector<int32>{0, 2}));
  EXPECT_TRUE(moved);
  EXPECT_EQ(afterMove, (std::vector<int32>{0, 1}));
  EXPECT_TRUE(swapped);
  EXPECT_EQ(swappedFirst, "two");
  EXPECT_EQ(afterSwap, (std::vector<int32>{1, 2}));
  ASSERT_NE(replaced, nullptr);
  EXPECT_EQ(static_cast<BStringItem&>(*replaced).Text(), "one");
  EXPECT_EQ(afterReplace, (std::vector<int32>{2}));
  EXPECT_EQ(sorted, (std::vector<std::string>{"three", "two", "uno"}));
  EXPECT_TRUE(afterSort.empty());
  EXPECT_TRUE(removedSome);
  EXPECT_EQ(left, 1);
  text::TextSystem::set_default(nullptr);
}

TEST(ListViewTest, ItemsAreFoundByTheirPlace) {
  // What is tested: IndexOf() of a list with three items of 17 pixels at
  // y 0, 16.5, 17, 50 and 51; IndexOf() of an item and of one not in the
  // list; ItemFrame() of an index out of range.
  // Success criteria: The frames are half-open: 16.5 is in item 0, 17 in
  // item 1, 51 below the last item (-1). An item not in the list has index
  // -1; an index out of range has an empty frame.
  // Why it matters: Clicks are mapped to items by IndexOf().
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 100}, "lists");
  BListView& list = static_cast<BListView&>(*window.AddChild(
      std::make_unique<BListView>(gfx::Rect{0, 0, 100, 50}, "list")));
  for (const char* text : {"a", "b", "c"}) {
    list.AddItem(std::make_unique<BStringItem>(text));
  }
  BStringItem stranger("x");

  // When / Then
  EXPECT_EQ(list.IndexOf(gfx::Point{5, 0}), 0);
  EXPECT_EQ(list.IndexOf(gfx::Point{5, 16.5f}), 0);
  EXPECT_EQ(list.IndexOf(gfx::Point{5, 17}), 1);
  EXPECT_EQ(list.IndexOf(gfx::Point{5, 50}), 2);
  EXPECT_EQ(list.IndexOf(gfx::Point{5, 51}), -1);
  EXPECT_EQ(list.IndexOf(list.ItemAt(2)), 2);
  EXPECT_EQ(list.IndexOf(&stranger), -1);
  EXPECT_EQ(list.ItemFrame(3).Height(), 0);
  EXPECT_EQ(list.ItemAt(3), nullptr);
  text::TextSystem::set_default(nullptr);
}

// A window with a list of 100 × 50 (100 × 102 if item 2 is disabled, with
// room for all) and six items "Item 0" to "Item 5" (item 2 disabled if
// asked). It records the selection (kSelected) and
// invocation (kInvoked) messages as "s" or "i" followed by the indices,
// and answers kAsk with them and the list's scroll offset.
class ListWindow : public BWindow {
 public:
  ListWindow(BListViewType type, bool disableItem2)
      : BWindow({0, 0, 200, 150}, "lists") {
    const float height = disableItem2 ? 102.0f : 50.0f;
    auto list =
        std::make_unique<BListView>(gfx::Rect{0, 0, 100, height}, "list", type);
    for (int i = 0; i < 6; i++) {
      auto item = std::make_unique<BStringItem>("Item " + std::to_string(i));
      if (disableItem2 && i == 2) {
        item->SetEnabled(false);
      }
      list->AddItem(std::move(item));
    }
    list->SetSelectionMessage(std::make_unique<BMessage>(kSelected));
    list->SetInvocationMessage(std::make_unique<BMessage>(kInvoked));
    fList = static_cast<BListView*>(AddChild(std::move(list)));
    fList->MakeFocus(true);
  }

  void MessageReceived(BMessage* message) override {
    if (message->what == kSelected || message->what == kInvoked) {
      std::string record = message->what == kSelected ? "s" : "i";
      for (std::int32_t i = 0; auto index = message->FindInt32("index", i);
           i++) {
        record += std::to_string(*index);
      }
      fReceived.push_back(record);
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    for (const std::string& record : fReceived) {
      (void)reply.AddString("received", record);
    }
    (void)reply.AddFloat("scroll", fList->Bounds().y0);
    (void)message->SendReply(reply);
  }

 private:
  BListView* fList = nullptr;
  std::vector<std::string> fReceived;
};

// A running ListWindow, activated, with a ManualClock and the fixed text
// system for the duration of a test.
class RunningList {
 public:
  RunningList(BListViewType type, bool disableItem2 = false) {
    Clock::SetDefault(&fClock);
    text::TextSystem::set_default(&fText);
    fWindow = *BLooper::Run(std::make_unique<ListWindow>(type, disableItem2));
    BMessage activated(kWindowActivated);
    (void)activated.AddBool("active", true);
    EXPECT_TRUE(fWindow.SendMessage(activated).has_value());
  }

  ~RunningList() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
    text::TextSystem::set_default(nullptr);
    Clock::SetDefault(nullptr);
  }

  void Key(std::string_view bytes, BModifierFlags modifiers = {}) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", bytes);
    (void)message.AddInt32("modifiers",
                           static_cast<std::int32_t>(modifiers.Raw()));
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Mouse(std::uint32_t what, int32 item, std::int32_t buttons,
             BModifierFlags modifiers = {}) {
    BMessage message(what);
    (void)message.AddPoint("where", {20, static_cast<float>(item) * 17 + 8});
    (void)message.AddInt32("buttons", buttons);
    (void)message.AddInt32("modifiers",
                           static_cast<std::int32_t>(modifiers.Raw()));
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Click(int32 item, BModifierFlags modifiers = {}) {
    Mouse(kMouseDown, item, 1, modifiers);
    Mouse(kMouseUp, item, 0, modifiers);
    fClock.Advance(1s);
  }

  // The records so far, and the scroll offset.
  std::vector<std::string> Received(float* scroll = nullptr) {
    // the list posts its messages to the window: the first answer may
    // come before them
    BMessage reply;
    (void)fWindow.SendMessage(BMessage(kAsk), &reply);
    (void)fWindow.SendMessage(BMessage(kAsk), &reply);
    std::vector<std::string> received;
    for (std::int32_t i = 0; auto record = reply.FindString("received", i);
         i++) {
      received.emplace_back(*record);
    }
    if (scroll != nullptr) {
      *scroll = reply.GetFloat("scroll", -1);
    }
    return received;
  }

  ManualClock& Time() { return fClock; }

 private:
  ManualClock fClock;
  test::FixedTextSystem fText;
  BMessenger fWindow;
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
  RunningList list(BListViewType::SingleSelection);

  // When
  list.Mouse(kMouseDown, 1, 1);
  list.Mouse(kMouseUp, 1, 0);
  list.Click(1);
  const std::vector<std::string> clicked = list.Received();
  list.Mouse(kMouseDown, 0, 1);
  list.Mouse(kMouseMoved, 2, 1);
  const std::vector<std::string> pressed = list.Received();
  list.Mouse(kMouseUp, 2, 0);
  const std::vector<std::string> released = list.Received();
  list.Key(std::string(1, keys::kDownArrow));
  float down = -1;
  const std::vector<std::string> keyed = list.Received(&down);
  list.Key(std::string(1, keys::kHome));
  float home = -1;
  (void)list.Received(&home);
  list.Key(std::string(1, keys::kEnd));
  list.Key(std::string(1, keys::kEnter));
  float end = -1;
  const std::vector<std::string> all = list.Received(&end);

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
  RunningList list(BListViewType::MultipleSelection, true);

  // When
  list.Click(0);
  list.Click(3, BModifier::Shift);
  list.Click(1, BModifier::Command);
  list.Click(2);
  const std::vector<std::string> clicked = list.Received();
  list.Key(std::string(1, keys::kDownArrow));
  list.Key(std::string(1, keys::kDownArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kDownArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kUpArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kEnter));
  const std::vector<std::string> all = list.Received();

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
  RunningList list(BListViewType::MultipleSelection);
  const auto scrolled = [&] {
    float scroll = -1;
    (void)list.Received(&scroll);
    return scroll;
  };

  // When
  list.Key(std::string(1, keys::kPageDown));
  const float page = scrolled();
  list.Key(std::string(1, keys::kPageDown));
  const float last = scrolled();
  list.Key(std::string(1, keys::kPageUp));
  const float back = scrolled();
  list.Key(std::string(1, keys::kPageUp));
  const float top = scrolled();
  list.Click(1);
  list.Key(std::string(1, keys::kDownArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kUpArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kUpArrow), BModifier::Shift);
  list.Key(std::string(1, keys::kSpace));
  list.Click(2);
  list.Key(std::string(1, keys::kHome), BModifier::Shift);
  list.Key(std::string(1, keys::kEnd), BModifier::Shift);
  const std::vector<std::string> all = list.Received();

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
  // items added before it with AddList(), one list at the end; lists
  // with an empty entry or at an index past the end.
  // Success criteria: The selected item stays selected and its index
  // moves by two, to 3; the list counts six items in order. A list with
  // an empty entry and one past the end are refused and change nothing.
  // Why it matters: Applications fill lists in batches; the selection
  // must follow its item.
  //
  // Given
  BListView view({0, 0, 100, 100}, "list", BListViewType::MultipleSelection);
  for (const char* label : {"c", "d", "e"}) {
    view.AddItem(std::make_unique<BStringItem>(label));
  }
  view.Select(1);
  const auto items = [](std::initializer_list<const char*> labels) {
    std::vector<std::unique_ptr<BListItem>> list;
    for (const char* label : labels) {
      list.push_back(std::make_unique<BStringItem>(label));
    }
    return list;
  };

  // When
  const bool before = view.AddList(items({"a", "b"}), 0);
  const bool after = view.AddList(items({"f"}));
  std::vector<std::unique_ptr<BListItem>> broken = items({"x"});
  broken.push_back(nullptr);
  const bool withEmpty = view.AddList(std::move(broken));
  const bool pastTheEnd = view.AddList(items({"y"}), 7);

  // Then
  EXPECT_TRUE(before);
  EXPECT_TRUE(after);
  EXPECT_FALSE(withEmpty);
  EXPECT_FALSE(pastTheEnd);
  ASSERT_EQ(view.CountItems(), 6);
  std::string order;
  for (int32 i = 0; i < view.CountItems(); i++) {
    order += static_cast<BStringItem*>(view.ItemAt(i))->Text();
  }
  EXPECT_EQ(order, "abcdef");
  EXPECT_EQ(view.CurrentSelection(), 3);
  EXPECT_EQ(view.CurrentSelection(1), -1);
  EXPECT_TRUE(view.IsItemSelected(3));
}

TEST(ListViewTest, ListsAddedAtTheSelectionKeepIt) {
  // What is tested: A multiple selection list a, b with b selected:
  // AddList() of x at index 1, the index of b; DeselectAll(); then b
  // selected again, y added at its index, and the list emptied.
  // Success criteria: b stays the selection, now at index 2, and is the
  // only selected item; DeselectAll() deselects it. After MakeEmpty() no
  // selection is reported.
  // Why it matters: AddList(items, CurrentSelection()) inserts before the
  // selected item; the selection must follow it (as with AddItem()), or
  // the list reports and sends the wrong item and reads past its end
  // once emptied.
  //
  // Given
  BListView view({0, 0, 100, 100}, "list", BListViewType::MultipleSelection);
  for (const char* label : {"a", "b"}) {
    view.AddItem(std::make_unique<BStringItem>(label));
  }
  view.Select(1);
  const auto items = [](const char* label) {
    std::vector<std::unique_ptr<BListItem>> list;
    list.push_back(std::make_unique<BStringItem>(label));
    return list;
  };

  // When
  const bool added = view.AddList(items("x"), 1);
  const std::vector<int32> afterAdding = Selection(view);
  view.DeselectAll();
  const bool stillSelected = view.IsItemSelected(2);
  view.Select(2);
  (void)view.AddList(items("y"), 2);
  view.MakeEmpty();

  // Then
  EXPECT_TRUE(added);
  EXPECT_EQ(afterAdding, std::vector<int32>{2});
  EXPECT_FALSE(stillSelected);
  EXPECT_EQ(view.CurrentSelection(), -1);
  EXPECT_EQ(view.CurrentSelection(1), -1);
}

// A multiple selection list of the items a, b, c ... whose
// SelectionChanged() runs a change once.
class ChangingList : public BListView {
 public:
  explicit ChangingList(std::string_view labels)
      : BListView({0, 0, 100, 100}, "list", BListViewType::MultipleSelection) {
    for (char label : labels) {
      AddItem(std::make_unique<BStringItem>(std::string(1, label)));
    }
  }

  void SelectionChanged() override {
    std::function<void(BListView&)> change = std::move(fChange);
    fChange = nullptr;
    if (change) {
      change(*this);
    }
  }

  std::string Labels() const {
    std::string labels;
    for (int32 i = 0; i < CountItems(); i++) {
      labels += TextAt(*this, i);
    }
    return labels;
  }

  std::function<void(BListView&)> fChange;
};

TEST(ListViewTest, TheSelectionHookMayChangeTheList) {
  // What is tested: Lists whose SelectionChanged() changes them while
  // they change the selection: RemoveItem() of the selected c in a b c d
  // when the hook removes a; RemoveItems() of two items from 0 in
  // a b c d e (a selected) when the hook selects e, and of two items
  // from 1 in a b c (a selected) when the hook empties the list;
  // SwapItems() of the selected a with c in a b c when the hook empties
  // the list; DoForEach() whose function removes the last item.
  // Success criteria: RemoveItem() still takes out c, not the item now
  // at its old index; RemoveItems() reports the selection where e now
  // is (2) and takes out nothing more once the list is empty; SwapItems()
  // succeeds and leaves the empty list; DoForEach() visits the items
  // still in the list, a b c.
  // Why it matters: The hook and the function are application code and
  // may change the list; the list must not then remove the wrong item,
  // read past its end or use removed items.
  //
  // Given
  ChangingList removing("abcd");
  removing.Select(2);
  removing.fChange = [](BListView& list) { (void)list.RemoveItem(0); };
  ChangingList selecting("abcde");
  selecting.Select(0);
  selecting.fChange = [](BListView& list) { list.Select(4, true); };
  ChangingList emptying("abc");
  emptying.Select(0);
  emptying.fChange = [](BListView& list) { list.MakeEmpty(); };
  ChangingList swapping("abc");
  swapping.Select(0);
  swapping.fChange = [](BListView& list) { list.MakeEmpty(); };
  ChangingList walked("abcd");

  // When
  const std::unique_ptr<BListItem> removed = removing.RemoveItem(2);
  const bool removedTwo = selecting.RemoveItems(0, 2);
  const bool removedFromEmpty = emptying.RemoveItems(1, 2);
  const bool swapped = swapping.SwapItems(0, 2);
  std::string visited;
  walked.DoForEach([&](BListItem* item) {
    const auto* string = dynamic_cast<const BStringItem*>(item);
    visited += string != nullptr ? string->Text() : "?";
    if (visited.size() == 1) {
      (void)walked.RemoveItem(walked.CountItems() - 1);
    }
    return false;
  });

  // Then
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(static_cast<BStringItem*>(removed.get())->Text(), "c");
  EXPECT_EQ(removing.Labels(), "bd");
  EXPECT_TRUE(removedTwo);
  EXPECT_EQ(selecting.Labels(), "cde");
  EXPECT_EQ(Selection(selecting), std::vector<int32>{2});
  EXPECT_TRUE(removedFromEmpty);
  EXPECT_EQ(emptying.CountItems(), 0);
  EXPECT_TRUE(swapped);
  EXPECT_EQ(swapping.CountItems(), 0);
  EXPECT_EQ(visited, "abc");
}

// A string item in the one slot of OneSlot: a new one takes the address of
// the one destroyed last.
class SlotStringItem : public BStringItem {
 public:
  using BStringItem::BStringItem;

  static void* operator new(std::size_t size) {
    return test::OneSlot<SlotStringItem>::Allocate(size);
  }

  static void operator delete(void* item) {
    test::OneSlot<SlotStringItem>::Free(item);
  }
};

static_assert(sizeof(SlotStringItem) <= test::OneSlot<SlotStringItem>::kSize);

TEST(ListViewTest, AnItemThatLeftIsNotMistakenForANewOneAtItsAddress) {
  // What is tested: RemoveItem() of the selected c in a b c d when
  // SelectionChanged() removes c itself and adds x at the front, which
  // gets the address c had (SlotStringItem, as MSVC's allocator may do).
  // Success criteria: x had the address of c (the case is really made);
  // RemoveItem() gives nothing back, and the list is x a b d.
  // Why it matters: RemoveItem() looked c up again by its pointer after
  // the hook and found x there: it removed the wrong item (and compared
  // a pointer to a destroyed object).
  //
  // Given
  ChangingList list("abd");
  auto c = std::make_unique<SlotStringItem>("c");
  const auto cAddress = reinterpret_cast<std::uintptr_t>(c.get());
  (void)list.AddItem(std::move(c), 2);
  list.Select(2);
  bool sameAddress = false;
  list.fChange = [&](BListView& changed) {
    (void)changed.RemoveItem(2);
    auto x = std::make_unique<SlotStringItem>("x");
    sameAddress = reinterpret_cast<std::uintptr_t>(x.get()) == cAddress;
    (void)changed.AddItem(std::move(x), 0);
  };

  // When
  const std::unique_ptr<BListItem> removed = list.RemoveItem(2);

  // Then
  EXPECT_TRUE(sameAddress);
  EXPECT_EQ(removed, nullptr);
  EXPECT_EQ(list.Labels(), "xabd");
}

// A multiple selection list of the items a, b, c ... whose
// SelectionChanged() keeps an item selected: with nothing selected, it
// selects the first item. It counts its calls.
class KeepingList : public BListView {
 public:
  explicit KeepingList(std::string_view labels)
      : BListView({0, 0, 100, 100}, "list", BListViewType::MultipleSelection) {
    for (char label : labels) {
      AddItem(std::make_unique<BStringItem>(std::string(1, label)));
    }
  }

  void SelectionChanged() override {
    fCalls++;
    if (CurrentSelection() < 0 && CountItems() > 0) {
      Select(0);
    }
  }

  int fCalls = 0;
};

TEST(ListViewTest, TheSelectionHookMaySelectTheItemBeingRemoved) {
  // What is tested: Lists whose SelectionChanged() selects the first item
  // while nothing is selected: RemoveItem() of the selected a in a and in
  // a b.
  // Success criteria: Both give a back, deselected. The list of a is
  // empty: CurrentSelection() is -1 for the first and the second
  // selected item. In a b, the hook runs once more after a is out and
  // selects b: CurrentSelection() is 0 and b is selected.
  // Why it matters: The hook may change the list; one that keeps a
  // selection selects the item again that is being removed. The removed
  // item's index then stayed the first selected one, past the end of the
  // list (CurrentSelection(1) and Enter read a null item) or on an item
  // that is not selected.
  //
  // Given
  KeepingList single("a");
  single.Select(0);
  KeepingList pair("ab");
  pair.Select(0);

  // When
  const std::unique_ptr<BListItem> removedSingle = single.RemoveItem(0);
  const std::unique_ptr<BListItem> removedFirst = pair.RemoveItem(0);

  // Then
  ASSERT_NE(removedSingle, nullptr);
  EXPECT_FALSE(removedSingle->IsSelected());
  EXPECT_EQ(single.CountItems(), 0);
  EXPECT_EQ(single.CurrentSelection(), -1);
  EXPECT_EQ(single.CurrentSelection(1), -1);
  ASSERT_NE(removedFirst, nullptr);
  EXPECT_EQ(static_cast<BStringItem*>(removedFirst.get())->Text(), "a");
  EXPECT_FALSE(removedFirst->IsSelected());
  EXPECT_EQ(pair.CountItems(), 1);
  EXPECT_EQ(Selection(pair), std::vector<int32>{0});
  EXPECT_TRUE(pair.IsItemSelected(0));
}

// A running window with a ChangingList a .. f, b .. e selected with the
// anchor on b, whose SelectionChanged() removes all items after b. It
// answers kAsk with the list's labels and its selection.
class ShrinkingWindow : public BWindow {
 public:
  ShrinkingWindow() : BWindow({0, 0, 200, 150}, "lists") {
    fList = static_cast<ChangingList*>(
        AddChild(std::make_unique<ChangingList>("abcdef")));
    fList->MakeFocus(true);
    fList->Select(2, 4);
    fList->Select(1, true);
    fList->fChange = [](BListView& changed) {
      (void)changed.RemoveItems(2, 4);
    };
  }

  void MessageReceived(BMessage* message) override {
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    (void)reply.AddString("labels", fList->Labels());
    for (int32 index : Selection(*fList)) {
      (void)reply.AddInt32("selected", index);
    }
    (void)message->SendReply(reply);
  }

 private:
  ChangingList* fList = nullptr;
};

TEST(ListViewTest, ShrinkingTheSelectionByKeyMayChangeTheList) {
  // What is tested: A running window with a multiple selection list
  // a .. f, b .. e selected with the anchor on b; its SelectionChanged()
  // removes all items after b. Shift+Down, then Shift+Up and Shift+Down.
  // Success criteria: Shift+Down deselects b, the hook leaves a b, and
  // the key ends there: nothing is selected, a and b are left. The window
  // handles the keys after it too.
  // Why it matters: The hook may change the list. Shift+Down went on to
  // the items after the anchor up to the old end of the list and read a
  // null item.
  //
  // Given
  const BMessenger window = *BLooper::Run(std::make_unique<ShrinkingWindow>());
  BMessage activated(kWindowActivated);
  (void)activated.AddBool("active", true);
  EXPECT_TRUE(window.SendMessage(activated).has_value());
  const auto key = [&window](char byte) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    (void)message.AddInt32(
        "modifiers",
        static_cast<std::int32_t>(BModifierFlags(BModifier::Shift).Raw()));
    EXPECT_TRUE(window.SendMessage(message).has_value());
  };
  const auto ask = [&window] {
    BMessage reply;
    EXPECT_TRUE(window.SendMessage(BMessage(kAsk), &reply).has_value());
    return reply;
  };

  // When
  key(keys::kDownArrow);
  const BMessage afterDown = ask();
  key(keys::kUpArrow);
  key(keys::kDownArrow);
  const BMessage afterMore = ask();
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);

  // Then
  EXPECT_EQ(afterDown.GetString("labels", ""), "ab");
  EXPECT_FALSE(afterDown.HasInt32("selected"));
  EXPECT_EQ(afterMore.GetString("labels", ""), "ab");
}

TEST(ListViewTest, TheScrollBarCoversAllItems) {
  // What is tested: A list of 100 × 50 in a BScrollView with a vertical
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
  BWindow window({0, 0, 200, 100}, "lists");
  auto owned = std::make_unique<BListView>(gfx::Rect{0, 0, 100, 50}, "list");
  BListView& list = *owned;
  auto& scroll = static_cast<BScrollView&>(*window.AddChild(
      std::make_unique<BScrollView>("scroll", std::move(owned), kFollowLeftTop,
                                    BViewFlags{}, false, true)));

  // When
  for (int i = 0; i < 6; i++) {
    list.AddItem(std::make_unique<BStringItem>("Item " + std::to_string(i)));
  }
  list.MakeFocus(true);
  BScrollBar* bar = scroll.ScrollBar(BOrientation::Vertical);
  ASSERT_NE(bar, nullptr);
  float min = -1;
  float max = -1;
  bar->GetRange(&min, &max);
  float smallStep = -1;
  float largeStep = -1;
  bar->GetSteps(&smallStep, &largeStep);

  // Then
  EXPECT_EQ(list.Bounds().Height(), 50);
  EXPECT_EQ(min, 0);
  EXPECT_EQ(max, 102 - 50);
  EXPECT_FLOAT_EQ(bar->Proportion(), 50.0f / 102);
  EXPECT_EQ(smallStep, 17);
  EXPECT_EQ(largeStep, 50);
  EXPECT_TRUE(scroll.IsBorderHighlighted());
  text::TextSystem::set_default(nullptr);
}

}  // namespace
