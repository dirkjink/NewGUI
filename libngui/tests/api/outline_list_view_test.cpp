/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/outline_list_view.hpp>

#include <chrono>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t kAsk = FourCharCode("ASK ");

std::string TextOf(const BListItem* item) {
  const auto* stringItem = dynamic_cast<const BStringItem*>(item);
  return stringItem != nullptr ? stringItem->Text() : "?";
}

// The texts of the visible items.
std::vector<std::string> Visible(const BOutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.CountItems()));
  for (int32 i = 0; i < list.CountItems(); i++) {
    texts.push_back(TextOf(list.ItemAt(i)));
  }
  return texts;
}

// The texts of all items.
std::vector<std::string> Full(const BOutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.FullListCountItems()));
  for (int32 i = 0; i < list.FullListCountItems(); i++) {
    texts.push_back(TextOf(list.FullListItemAt(i)));
  }
  return texts;
}

// Kits > (Support), Interface > (BView, BWindow), Storage; Apps: the
// outline the tests begin with, Support added under Kits by AddUnder().
void AddKits(BOutlineListView& list) {
  list.AddItem(std::make_unique<BStringItem>("Kits"));
  list.AddItem(std::make_unique<BStringItem>("Interface", 1));
  list.AddItem(std::make_unique<BStringItem>("BView", 2));
  list.AddItem(std::make_unique<BStringItem>("BWindow", 2));
  list.AddItem(std::make_unique<BStringItem>("Storage", 1));
  list.AddItem(std::make_unique<BStringItem>("Apps"));
  list.AddUnder(std::make_unique<BStringItem>("Support"),
                list.FullListItemAt(0));
}

TEST(OutlineListViewTest, SubitemsAreShownAndHidden) {
  // What is tested: With the fixed text system (items of 17 pixels): an
  // outline of seven items in a window: Kits with Support (added under it
  // by AddUnder()), Interface (with BView and BWindow) and Storage; Apps.
  // Then Interface collapsed, Kits collapsed and expanded again, and
  // Interface removed.
  // Success criteria: AddUnder() makes Support the first subitem of Kits,
  // one level deeper. Superitem(), CountItemsUnder() and ItemUnderAt()
  // follow the levels. Collapsing hides the subitems from the visible
  // items, which close up; expanding Kits shows Interface again but not
  // its subitems, as Interface stays collapsed. Removing Interface takes
  // its subitems with it.
  // Why it matters: The outline view keeps the full list and the visible
  // items in step, as Haiku's does.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 200}, "outline");
  auto& list = static_cast<BOutlineListView&>(
      *window.AddChild(std::make_unique<BOutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));

  // When
  AddKits(list);
  BListItem* kits = list.FullListItemAt(0);
  BListItem* interface = list.FullListItemAt(2);
  const std::vector<std::string> all = Visible(list);
  const uint32 supportLevel = list.FullListItemAt(1)->OutlineLevel();
  BListItem* superOfBView = list.Superitem(list.FullListItemAt(3));
  const int32 direct = list.CountItemsUnder(kits, true);
  const int32 under = list.CountItemsUnder(kits, false);
  BListItem* second = list.ItemUnderAt(kits, true, 1);
  list.Collapse(interface);
  const std::vector<std::string> interfaceCollapsed = Visible(list);
  const gfx::Rect storageFrame = list.ItemFrame(3);
  list.Collapse(kits);
  const std::vector<std::string> kitsCollapsed = Visible(list);
  list.Expand(kits);
  const std::vector<std::string> expanded = Visible(list);
  const std::unique_ptr<BListItem> removed = list.RemoveItem(interface);

  // Then
  EXPECT_EQ(all,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(supportLevel, 1u);
  EXPECT_EQ(superOfBView, interface);
  EXPECT_EQ(direct, 3);
  EXPECT_EQ(under, 5);
  EXPECT_EQ(second, interface);
  EXPECT_EQ(interfaceCollapsed,
            (std::vector<std::string>{"Kits", "Support", "Interface", "Storage",
                                      "Apps"}));
  EXPECT_EQ(storageFrame, (gfx::Rect{0, 3 * 17, 150, 4 * 17}));
  EXPECT_EQ(kitsCollapsed, (std::vector<std::string>{"Kits", "Apps"}));
  EXPECT_EQ(expanded, interfaceCollapsed);
  EXPECT_EQ(removed.get(), interface);
  EXPECT_EQ(Full(list),
            (std::vector<std::string>{"Kits", "Support", "Storage", "Apps"}));
  EXPECT_EQ(Visible(list), Full(list));
  EXPECT_EQ(list.CountItemsUnder(kits, false), 2);
  text::TextSystem::set_default(nullptr);
}

TEST(OutlineListViewTest, SubtreesAreWalkedAndRemoved) {
  // What is tested: The outline of the previous test in a window, with
  // the fixed text system: EachItemUnder() of Kits one level deep, all
  // levels deep and stopping at BView; FullListDoForEach() stopping at
  // Storage; FullListIndexOf() of a point in the fourth row with
  // Interface collapsed; the preferred size; RemoveItems() of two items
  // from Storage, and past the end; MakeEmpty().
  // Success criteria: One level deep visits Support, Interface, Storage;
  // all levels adds BView and BWindow; the walk returns the item the
  // function returns. FullListDoForEach() stops after the item it
  // accepts. The fourth row is Storage, index 5 in the full list. The
  // preferred width is the widest item plus the font size (12) and the
  // indent for its level and the latch (11 each): Interface, 63 + 6
  // (label spacing) + 12 + 2 · 11 = 103; the height the visible rows
  // (5 · 17). RemoveItems() takes Storage and Apps; past
  // the end it does nothing. MakeEmpty() empties both lists.
  // Why it matters: Applications walk and prune outlines (Haiku's
  // Tracker, Debugger); the full list and the visible one stay in step.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 200}, "outline");
  auto& list = static_cast<BOutlineListView&>(
      *window.AddChild(std::make_unique<BOutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);
  BListItem* kits = list.FullListItemAt(0);
  const auto walk = [&](bool oneLevelOnly, std::string_view stopAt) {
    std::vector<std::string> visited;
    BListItem* stopped =
        list.EachItemUnder(kits, oneLevelOnly, [&](BListItem* item) {
          visited.push_back(TextOf(item));
          return TextOf(item) == stopAt ? item : nullptr;
        });
    return std::pair{visited, TextOf(stopped)};
  };

  // When
  const auto oneLevel = walk(true, "");
  const auto allLevels = walk(false, "");
  const auto stopped = walk(false, "BView");
  std::vector<std::string> forEach;
  list.FullListDoForEach([&](BListItem* item) {
    forEach.push_back(TextOf(item));
    return TextOf(item) == "Storage";
  });
  list.Collapse(list.FullListItemAt(2));
  const int32 fourthRow = list.FullListIndexOf(gfx::Point{20, 3 * 17 + 8});
  float width = 0;
  float height = 0;
  list.GetPreferredSize(&width, &height);
  const bool removed = list.RemoveItems(5, 2);
  const std::vector<std::string> afterRemoving = Full(list);
  const bool pastTheEnd = list.RemoveItems(9, 1);
  list.MakeEmpty();

  // Then
  EXPECT_EQ(oneLevel.first,
            (std::vector<std::string>{"Support", "Interface", "Storage"}));
  EXPECT_EQ(allLevels.first,
            (std::vector<std::string>{"Support", "Interface", "BView",
                                      "BWindow", "Storage"}));
  EXPECT_EQ(allLevels.second, "?");
  EXPECT_EQ(stopped.first,
            (std::vector<std::string>{"Support", "Interface", "BView"}));
  EXPECT_EQ(stopped.second, "BView");
  EXPECT_EQ(forEach, (std::vector<std::string>{"Kits", "Support", "Interface",
                                               "BView", "BWindow", "Storage"}));
  EXPECT_EQ(fourthRow, 5);
  EXPECT_FLOAT_EQ(width, 103);
  EXPECT_FLOAT_EQ(height, 5 * 17);
  EXPECT_TRUE(removed);
  EXPECT_EQ(afterRemoving,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow"}));
  EXPECT_FALSE(pastTheEnd);
  EXPECT_EQ(list.FullListCountItems(), 0);
  EXPECT_EQ(list.CountItems(), 0);
  text::TextSystem::set_default(nullptr);
}

TEST(OutlineListViewTest, CollapsingPassesTheSelectionUp) {
  // What is tested: In the outline of the first test, BView selected,
  // then Kits collapsed; an item of level 1 inserted at full list index
  // 2, collapsed, before Interface (level 1) and before BView (level 2)
  // once Kits is expanded again.
  // Success criteria: A selected subitem that is hidden passes its
  // selection to the collapsed item: Kits is selected. An item inserted
  // before deeper items becomes their superitem: inserted collapsed
  // before BView, it hides BView and BWindow.
  // Why it matters: The selection never stays on an item that cannot be
  // seen, and the outline follows the levels wherever items are added.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 200}, "outline");
  auto& list = static_cast<BOutlineListView&>(
      *window.AddChild(std::make_unique<BOutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);
  BListItem* kits = list.FullListItemAt(0);

  // When
  list.Select(3);
  const std::string selected = TextOf(list.ItemAt(list.CurrentSelection()));
  list.Collapse(kits);
  const int32 afterCollapse = list.CurrentSelection();
  const int32 fullAfterCollapse = list.FullListCurrentSelection();
  list.Expand(kits);
  (void)list.AddItem(std::make_unique<BStringItem>("Group", 1, false), 3);

  // Then
  EXPECT_EQ(selected, "BView");
  EXPECT_EQ(afterCollapse, 0);
  EXPECT_EQ(fullAfterCollapse, 0);
  EXPECT_FALSE(list.FullListItemAt(4)->IsSelected());
  EXPECT_EQ(Full(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "BView", "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(Visible(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "Storage", "Apps"}));
  EXPECT_EQ(list.Superitem(list.FullListItemAt(4)), list.FullListItemAt(3));
  text::TextSystem::set_default(nullptr);
}

TEST(OutlineListViewTest, SortingAndSwappingKeepTheSubitems) {
  // What is tested: The outline of the first test sorted by text; then
  // the visible Apps and Kits swapped, and Support with Apps (which are
  // not siblings); then MoveItem().
  // Success criteria: Sorting orders the items of each level among
  // themselves, each with its subitems: Apps before Kits, under Kits
  // Interface, Storage, Support, under Interface BView before BWindow.
  // Swapping moves each item with its subitems, in the full list and
  // among the visible items; items under different superitems are not
  // swapped, nor are items moved.
  // Why it matters: The tree stays whole through every reordering.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 200}, "outline");
  auto& list = static_cast<BOutlineListView&>(
      *window.AddChild(std::make_unique<BOutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);

  // When
  list.FullListSortItems([](const BListItem* a, const BListItem* b) {
    return TextOf(a).compare(TextOf(b));
  });
  const std::vector<std::string> sorted = Full(list);
  const bool swapped = list.SwapItems(0, 1);
  const bool notSiblings = list.SwapItems(1, 2);
  const bool moved = list.MoveItem(0, 3);

  // Then
  EXPECT_EQ(sorted,
            (std::vector<std::string>{"Apps", "Kits", "Interface", "BView",
                                      "BWindow", "Storage", "Support"}));
  EXPECT_TRUE(swapped);
  EXPECT_FALSE(notSiblings);
  EXPECT_FALSE(moved);
  EXPECT_EQ(Full(list),
            (std::vector<std::string>{"Kits", "Interface", "BView", "BWindow",
                                      "Storage", "Support", "Apps"}));
  EXPECT_EQ(Visible(list), Full(list));
  EXPECT_EQ(list.ItemFrame(6).y0, 6 * 17);
  text::TextSystem::set_default(nullptr);
}

// An outline whose SelectionChanged() records the full list.
class RecordingOutline : public BOutlineListView {
 public:
  RecordingOutline() : BOutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void SelectionChanged() override {
    std::string seen;
    FullListDoForEach([&](BListItem* item) {
      seen += TextOf(item) + std::to_string(item->OutlineLevel()) + " ";
      return false;
    });
    fSeen.push_back(seen);
  }

  std::vector<std::string> fSeen;
};

TEST(OutlineListViewTest, RemovingASelectedItemKeepsTheFullListWhole) {
  // What is tested: The outline of the first test in a list whose
  // SelectionChanged() walks the full list: Kits selected, then removed
  // with its subitems.
  // Success criteria: The hook runs once for the removal and sees only
  // Apps; RemoveItem() gives back Kits, and Apps is all that is left.
  // Why it matters: A hook that reads the full list (a status line
  // counting items) must not meet subitems that are already destroyed.
  //
  // Given
  RecordingOutline list;
  AddKits(list);
  list.Select(0);
  list.fSeen.clear();

  // When
  const std::unique_ptr<BListItem> removed =
      list.RemoveItem(list.FullListItemAt(0));

  // Then
  EXPECT_EQ(list.fSeen, std::vector<std::string>{"Apps0 "});
  EXPECT_EQ(TextOf(removed.get()), "Kits");
  EXPECT_EQ(Full(list), std::vector<std::string>{"Apps"});
  EXPECT_EQ(Visible(list), std::vector<std::string>{"Apps"});
}

// An outline whose SelectionChanged() runs a change once.
class ChangingOutline : public BOutlineListView {
 public:
  ChangingOutline() : BOutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void SelectionChanged() override {
    std::function<void(BOutlineListView&)> change = std::move(fChange);
    fChange = nullptr;
    if (change) {
      change(*this);
    }
  }

  std::function<void(BOutlineListView&)> fChange;
};

TEST(OutlineListViewTest,
     TheSelectionHookMayChangeTheOutlineWhileASubtreeLeaves) {
  // What is tested: Two outlines of the first test, BView (a subitem of
  // Interface under Kits) selected; Kits removed with its subitems. The
  // first outline's SelectionChanged() empties the list, the second's
  // sorts it by text.
  // Success criteria: Both give back Kits. The first is empty afterwards,
  // the second holds Apps alone, in the full list and among the visible
  // items.
  // Why it matters: The hook may change the outline. It ran while the
  // subtree was half removed: emptying the list destroyed the subitems
  // and Kits, which the removal then read (a use-after-free); sorting met
  // visible items that had left the full list and threw out of the API.
  //
  // Given
  ChangingOutline emptying;
  AddKits(emptying);
  emptying.Select(3);
  emptying.fChange = [](BOutlineListView& list) { list.MakeEmpty(); };
  ChangingOutline sorting;
  AddKits(sorting);
  sorting.Select(3);
  sorting.fChange = [](BOutlineListView& list) {
    list.FullListSortItems([](const BListItem* a, const BListItem* b) {
      return TextOf(a).compare(TextOf(b));
    });
  };

  // When
  const std::unique_ptr<BListItem> emptied =
      emptying.RemoveItem(emptying.FullListItemAt(0));
  const std::unique_ptr<BListItem> sorted =
      sorting.RemoveItem(sorting.FullListItemAt(0));

  // Then
  EXPECT_EQ(TextOf(emptied.get()), "Kits");
  EXPECT_TRUE(Full(emptying).empty());
  EXPECT_TRUE(Visible(emptying).empty());
  EXPECT_EQ(TextOf(sorted.get()), "Kits");
  EXPECT_EQ(Full(sorting), std::vector<std::string>{"Apps"});
  EXPECT_EQ(Visible(sorting), std::vector<std::string>{"Apps"});
}

TEST(OutlineListViewTest,
     TheSelectionHookMayChangeTheOutlineWhileAnItemIsReplaced) {
  // What is tested: An outline a, b, c, d with c selected, whose
  // SelectionChanged() removes a; c replaced by x (not selected).
  // Success criteria: ReplaceItem() gives back c; the full list and the
  // visible items are b, x, d.
  // Why it matters: The hook may change the outline. The replacement was
  // written into the full list at c's old index after the hook: over d,
  // while c, which the caller destroys, stayed in the full list.
  //
  // Given
  ChangingOutline list;
  for (const char* text : {"a", "b", "c", "d"}) {
    list.AddItem(std::make_unique<BStringItem>(text));
  }
  list.Select(2);
  list.fChange = [](BOutlineListView& changed) {
    (void)changed.RemoveItem(changed.FullListItemAt(0));
  };

  // When
  const std::unique_ptr<BListItem> old =
      list.ReplaceItem(2, std::make_unique<BStringItem>("x"));

  // Then
  EXPECT_EQ(TextOf(old.get()), "c");
  EXPECT_EQ(Full(list), (std::vector<std::string>{"b", "x", "d"}));
  EXPECT_EQ(Visible(list), (std::vector<std::string>{"b", "x", "d"}));
}

TEST(OutlineListViewTest, NegativeCountsAndChangingWalksAreSafe) {
  // What is tested: The outline of the first test: RemoveItems() of -1
  // and of the smallest int32 items; FullListDoForEach() whose function
  // removes the last item (Apps) at the first one.
  // Success criteria: RemoveItems() refuses negative counts, as the
  // BListView does, and removes nothing. The walk visits the items still
  // in the full list, without Apps.
  // Why it matters: A negative count must not overflow the countdown,
  // and the function of a walk may change the outline.
  //
  // Given
  BOutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  AddKits(list);

  // When
  const bool minusOne = list.RemoveItems(0, -1);
  const bool smallest = list.RemoveItems(0, std::numeric_limits<int32>::min());
  const int32 count = list.FullListCountItems();
  std::vector<std::string> visited;
  list.FullListDoForEach([&](BListItem* item) {
    visited.push_back(TextOf(item));
    if (visited.size() == 1) {
      (void)list.RemoveItem(list.FullListCountItems() - 1);
    }
    return false;
  });

  // Then
  EXPECT_FALSE(minusOne);
  EXPECT_FALSE(smallest);
  EXPECT_EQ(count, 7);
  EXPECT_EQ(visited, (std::vector<std::string>{"Kits", "Support", "Interface",
                                               "BView", "BWindow", "Storage"}));
}

TEST(OutlineListViewTest, DeepOutlinesAreSorted) {
  // What is tested: An outline of kDepth items, each collapsed and one
  // level below the one before, and a second item of level 0 before
  // them; sorted by text.
  // Success criteria: Sorting finishes and puts the chain (its top item
  // "a") before the second item ("b"), the chain in order below it.
  // Why it matters: Levels are not limited; sorting once recursed per
  // level and ran out of stack on deep outlines.
  //
  // Given
  constexpr int32 kDepth = 100000;
  BOutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  (void)list.AddItem(std::make_unique<BStringItem>("b"));
  for (int32 level = 0; level < kDepth; level++) {
    (void)list.AddItem(std::make_unique<BStringItem>(
        level == 0 ? "a" : "x", static_cast<uint32>(level), false));
  }

  // When
  list.FullListSortItems([](const BListItem* a, const BListItem* b) {
    return TextOf(a).compare(TextOf(b));
  });

  // Then
  ASSERT_EQ(list.FullListCountItems(), kDepth + 1);
  EXPECT_EQ(TextOf(list.FullListItemAt(0)), "a");
  EXPECT_EQ(list.FullListItemAt(kDepth - 1)->OutlineLevel(),
            static_cast<uint32>(kDepth - 1));
  EXPECT_EQ(TextOf(list.FullListItemAt(kDepth)), "b");
  EXPECT_EQ(Visible(list), (std::vector<std::string>{"a", "b"}));
}

// A window with an outline of the first test, Interface collapsed. It
// answers kAsk with the visible items and the selected one.
class OutlineWindow : public BWindow {
 public:
  OutlineWindow() : BWindow({0, 0, 200, 200}, "outline") {
    auto list = std::make_unique<BOutlineListView>(gfx::Rect{0, 0, 150, 150},
                                                   "outline");
    AddKits(*list);
    list->Collapse(list->FullListItemAt(2));
    fList = static_cast<BOutlineListView*>(AddChild(std::move(list)));
    fList->MakeFocus(true);
  }

  void MessageReceived(BMessage* message) override {
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    for (const std::string& text : Visible(*fList)) {
      (void)reply.AddString("visible", text);
    }
    const int32 selection = fList->CurrentSelection();
    (void)reply.AddString(
        "selected", selection >= 0 ? TextOf(fList->ItemAt(selection)) : "");
    (void)message->SendReply(reply);
  }

 private:
  BOutlineListView* fList = nullptr;
};

TEST(OutlineListViewTest, LatchesAndArrowsExpandAndCollapse) {
  // What is tested: In a running window, the outline of the first test
  // with Interface collapsed (items of 17 pixels, the latch 13 pixels
  // from the indentation on): a click on Interface's latch; a click on
  // Interface's text; Left, Left, Right, Right, Right.
  // Success criteria: The latch click expands Interface without selecting
  // it; the text click selects it. Left collapses the selected Interface,
  // a second Left selects its superitem Kits; Right on the expanded Kits
  // selects its first subitem Support; Right on Support, which has no
  // subitems, does nothing.
  // Why it matters: Outlines are opened and walked with mouse and
  // keyboard as in Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BMessenger window = *BLooper::Run(std::make_unique<OutlineWindow>());
  BMessage activated(kWindowActivated);
  (void)activated.AddBool("active", true);
  (void)window.SendMessage(activated);
  BOutlineListView probe("probe");
  const float indent = probe.Look().default_item_spacing(fixed);
  const auto click = [&](float x, int32 item) {
    for (std::uint32_t what : {kMouseDown, kMouseUp}) {
      BMessage message(what);
      (void)message.AddPoint("where", {x, static_cast<float>(item) * 17 + 8});
      (void)message.AddInt32("buttons", what == kMouseDown ? 1 : 0);
      (void)window.SendMessage(message);
    }
  };
  const auto key = [&](char byte) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    (void)window.SendMessage(message);
  };
  const auto ask = [&] {
    BMessage reply;
    (void)window.SendMessage(BMessage(kAsk), &reply);
    std::vector<std::string> visible;
    for (std::int32_t i = 0; auto text = reply.FindString("visible", i); i++) {
      visible.emplace_back(*text);
    }
    return std::make_pair(visible,
                          std::string(reply.GetString("selected", "?")));
  };

  // When
  click(indent + 5, 2);
  const auto latched = ask();
  click(indent + 40, 2);
  const auto selected = ask();
  key(keys::kLeftArrow);
  const auto collapsed = ask();
  key(keys::kLeftArrow);
  const auto up = ask();
  key(keys::kRightArrow);
  const auto down = ask();
  key(keys::kRightArrow);
  const auto leaf = ask();

  // Then
  EXPECT_EQ(latched.first,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(latched.second, "");
  EXPECT_EQ(selected.second, "Interface");
  EXPECT_EQ(collapsed.first,
            (std::vector<std::string>{"Kits", "Support", "Interface", "Storage",
                                      "Apps"}));
  EXPECT_EQ(collapsed.second, "Interface");
  EXPECT_EQ(up.second, "Kits");
  EXPECT_EQ(down.second, "Support");
  EXPECT_EQ(leaf.second, "Support");
  EXPECT_EQ(leaf.first, collapsed.first);

  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
