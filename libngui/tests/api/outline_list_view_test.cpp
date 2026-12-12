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

constexpr std::uint32_t kAsk = four_char_code("ASK ");

std::string TextOf(const widgets::ListItem* item) {
  const auto* stringItem = dynamic_cast<const widgets::StringItem*>(item);
  return stringItem != nullptr ? stringItem->text() : "?";
}

// The texts of the visible items.
std::vector<std::string> Visible(const widgets::OutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.count_items()));
  for (std::int32_t i = 0; i < list.count_items(); i++) {
    texts.push_back(TextOf(list.item_at(i)));
  }
  return texts;
}

// The texts of all items.
std::vector<std::string> Full(const widgets::OutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.full_list_count_items()));
  for (std::int32_t i = 0; i < list.full_list_count_items(); i++) {
    texts.push_back(TextOf(list.full_list_item_at(i)));
  }
  return texts;
}

// Kits > (Support), Interface > (BView, BWindow), Storage; Apps: the
// outline the tests begin with, Support added under Kits by add_under().
void AddKits(widgets::OutlineListView& list) {
  list.add_item(std::make_unique<widgets::StringItem>("Kits"));
  list.add_item(std::make_unique<widgets::StringItem>("Interface", 1));
  list.add_item(std::make_unique<widgets::StringItem>("BView", 2));
  list.add_item(std::make_unique<widgets::StringItem>("BWindow", 2));
  list.add_item(std::make_unique<widgets::StringItem>("Storage", 1));
  list.add_item(std::make_unique<widgets::StringItem>("Apps"));
  list.add_under(std::make_unique<widgets::StringItem>("Support"),
                 list.full_list_item_at(0));
}

TEST(OutlineListViewTest, SubitemsAreShownAndHidden) {
  // What is tested: With the fixed text system (items of 17 pixels): an
  // outline of seven items in a window: Kits with Support (added under it
  // by add_under()), Interface (with BView and BWindow) and Storage; Apps.
  // Then Interface collapsed, Kits collapsed and expanded again, and
  // Interface removed.
  // Success criteria: add_under() makes Support the first subitem of Kits,
  // one level deeper. superitem(), count_items_under() and item_under_at()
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
  auto& list = static_cast<widgets::OutlineListView&>(
      *window.AddChild(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));

  // When
  AddKits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);
  widgets::ListItem* interface = list.full_list_item_at(2);
  const std::vector<std::string> all = Visible(list);
  const std::uint32_t supportLevel = list.full_list_item_at(1)->outline_level();
  widgets::ListItem* superOfBView = list.superitem(list.full_list_item_at(3));
  const std::int32_t direct = list.count_items_under(kits, true);
  const std::int32_t under = list.count_items_under(kits, false);
  widgets::ListItem* second = list.item_under_at(kits, true, 1);
  list.collapse(interface);
  const std::vector<std::string> interfaceCollapsed = Visible(list);
  const gfx::Rect storageFrame = list.item_frame(3);
  list.collapse(kits);
  const std::vector<std::string> kitsCollapsed = Visible(list);
  list.expand(kits);
  const std::vector<std::string> expanded = Visible(list);
  const std::unique_ptr<widgets::ListItem> removed =
      list.remove_item(interface);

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
  EXPECT_EQ(list.count_items_under(kits, false), 2);
  text::TextSystem::set_default(nullptr);
}

TEST(OutlineListViewTest, SubtreesAreWalkedAndRemoved) {
  // What is tested: The outline of the previous test in a window, with
  // the fixed text system: each_item_under() of Kits one level deep, all
  // levels deep and stopping at BView; full_list_do_for_each() stopping at
  // Storage; full_list_index_of() of a point in the fourth row with
  // Interface collapsed; the preferred size; remove_items() of two items
  // from Storage, and past the end; make_empty().
  // Success criteria: One level deep visits Support, Interface, Storage;
  // all levels adds BView and BWindow; the walk returns the item the
  // function returns. full_list_do_for_each() stops after the item it
  // accepts. The fourth row is Storage, index 5 in the full list. The
  // preferred width is the widest item plus the font size (12) and the
  // indent for its level and the latch (11 each): Interface, 63 + 6
  // (label spacing) + 12 + 2 · 11 = 103; the height the visible rows
  // (5 · 17). remove_items() takes Storage and Apps; past
  // the end it does nothing. make_empty() empties both lists.
  // Why it matters: Applications walk and prune outlines (Haiku's
  // Tracker, Debugger); the full list and the visible one stay in step.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  BWindow window({0, 0, 200, 200}, "outline");
  auto& list = static_cast<widgets::OutlineListView&>(
      *window.AddChild(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);
  const auto walk = [&](bool oneLevelOnly, std::string_view stopAt) {
    std::vector<std::string> visited;
    widgets::ListItem* stopped =
        list.each_item_under(kits, oneLevelOnly, [&](widgets::ListItem* item) {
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
  list.full_list_do_for_each([&](widgets::ListItem* item) {
    forEach.push_back(TextOf(item));
    return TextOf(item) == "Storage";
  });
  list.collapse(list.full_list_item_at(2));
  const std::int32_t fourthRow =
      list.full_list_index_of(gfx::Point{20, 3 * 17 + 8});
  float width = 0;
  float height = 0;
  list.GetPreferredSize(&width, &height);
  const bool removed = list.remove_items(5, 2);
  const std::vector<std::string> afterRemoving = Full(list);
  const bool pastTheEnd = list.remove_items(9, 1);
  list.make_empty();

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
  EXPECT_EQ(list.full_list_count_items(), 0);
  EXPECT_EQ(list.count_items(), 0);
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
  auto& list = static_cast<widgets::OutlineListView&>(
      *window.AddChild(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);

  // When
  list.select(3);
  const std::string selected = TextOf(list.item_at(list.current_selection()));
  list.collapse(kits);
  const std::int32_t afterCollapse = list.current_selection();
  const std::int32_t fullAfterCollapse = list.full_list_current_selection();
  list.expand(kits);
  (void)list.add_item(std::make_unique<widgets::StringItem>("Group", 1, false),
                      3);

  // Then
  EXPECT_EQ(selected, "BView");
  EXPECT_EQ(afterCollapse, 0);
  EXPECT_EQ(fullAfterCollapse, 0);
  EXPECT_FALSE(list.full_list_item_at(4)->is_selected());
  EXPECT_EQ(Full(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "BView", "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(Visible(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "Storage", "Apps"}));
  EXPECT_EQ(list.superitem(list.full_list_item_at(4)),
            list.full_list_item_at(3));
  text::TextSystem::set_default(nullptr);
}

TEST(OutlineListViewTest, SortingAndSwappingKeepTheSubitems) {
  // What is tested: The outline of the first test sorted by text; then
  // the visible Apps and Kits swapped, and Support with Apps (which are
  // not siblings); then move_item().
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
  auto& list = static_cast<widgets::OutlineListView&>(
      *window.AddChild(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  AddKits(list);

  // When
  list.full_list_sort_items(
      [](const widgets::ListItem* a, const widgets::ListItem* b) {
        return TextOf(a).compare(TextOf(b));
      });
  const std::vector<std::string> sorted = Full(list);
  const bool swapped = list.swap_items(0, 1);
  const bool notSiblings = list.swap_items(1, 2);
  const bool moved = list.move_item(0, 3);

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
  EXPECT_EQ(list.item_frame(6).y0, 6 * 17);
  text::TextSystem::set_default(nullptr);
}

// An outline whose selection_changed() records the full list.
class RecordingOutline : public widgets::OutlineListView {
 public:
  RecordingOutline()
      : widgets::OutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    std::string seen;
    full_list_do_for_each([&](widgets::ListItem* item) {
      seen += TextOf(item) + std::to_string(item->outline_level()) + " ";
      return false;
    });
    fSeen.push_back(seen);
  }

  std::vector<std::string> fSeen;
};

TEST(OutlineListViewTest, RemovingASelectedItemKeepsTheFullListWhole) {
  // What is tested: The outline of the first test in a list whose
  // selection_changed() walks the full list: Kits selected, then removed
  // with its subitems.
  // Success criteria: The hook runs once for the removal and sees only
  // Apps; remove_item() gives back Kits, and Apps is all that is left.
  // Why it matters: A hook that reads the full list (a status line
  // counting items) must not meet subitems that are already destroyed.
  //
  // Given
  RecordingOutline list;
  AddKits(list);
  list.select(0);
  list.fSeen.clear();

  // When
  const std::unique_ptr<widgets::ListItem> removed =
      list.remove_item(list.full_list_item_at(0));

  // Then
  EXPECT_EQ(list.fSeen, std::vector<std::string>{"Apps0 "});
  EXPECT_EQ(TextOf(removed.get()), "Kits");
  EXPECT_EQ(Full(list), std::vector<std::string>{"Apps"});
  EXPECT_EQ(Visible(list), std::vector<std::string>{"Apps"});
}

// An outline whose selection_changed() runs a change once.
class ChangingOutline : public widgets::OutlineListView {
 public:
  ChangingOutline()
      : widgets::OutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    std::function<void(widgets::OutlineListView&)> change = std::move(fChange);
    fChange = nullptr;
    if (change) {
      change(*this);
    }
  }

  std::function<void(widgets::OutlineListView&)> fChange;
};

TEST(OutlineListViewTest,
     TheSelectionHookMayChangeTheOutlineWhileASubtreeLeaves) {
  // What is tested: Two outlines of the first test, BView (a subitem of
  // Interface under Kits) selected; Kits removed with its subitems. The
  // first outline's selection_changed() empties the list, the second's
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
  emptying.select(3);
  emptying.fChange = [](widgets::OutlineListView& list) { list.make_empty(); };
  ChangingOutline sorting;
  AddKits(sorting);
  sorting.select(3);
  sorting.fChange = [](widgets::OutlineListView& list) {
    list.full_list_sort_items(
        [](const widgets::ListItem* a, const widgets::ListItem* b) {
          return TextOf(a).compare(TextOf(b));
        });
  };

  // When
  const std::unique_ptr<widgets::ListItem> emptied =
      emptying.remove_item(emptying.full_list_item_at(0));
  const std::unique_ptr<widgets::ListItem> sorted =
      sorting.remove_item(sorting.full_list_item_at(0));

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
  // selection_changed() removes a; c replaced by x (not selected).
  // Success criteria: replace_item() gives back c; the full list and the
  // visible items are b, x, d.
  // Why it matters: The hook may change the outline. The replacement was
  // written into the full list at c's old index after the hook: over d,
  // while c, which the caller destroys, stayed in the full list.
  //
  // Given
  ChangingOutline list;
  for (const char* text : {"a", "b", "c", "d"}) {
    list.add_item(std::make_unique<widgets::StringItem>(text));
  }
  list.select(2);
  list.fChange = [](widgets::OutlineListView& changed) {
    (void)changed.remove_item(changed.full_list_item_at(0));
  };

  // When
  const std::unique_ptr<widgets::ListItem> old =
      list.replace_item(2, std::make_unique<widgets::StringItem>("x"));

  // Then
  EXPECT_EQ(TextOf(old.get()), "c");
  EXPECT_EQ(Full(list), (std::vector<std::string>{"b", "x", "d"}));
  EXPECT_EQ(Visible(list), (std::vector<std::string>{"b", "x", "d"}));
}

TEST(OutlineListViewTest, NegativeCountsAndChangingWalksAreSafe) {
  // What is tested: The outline of the first test: remove_items() of -1
  // and of the smallest int32 items; full_list_do_for_each() whose function
  // removes the last item (Apps) at the first one.
  // Success criteria: remove_items() refuses negative counts, as the
  // ListView does, and removes nothing. The walk visits the items still
  // in the full list, without Apps.
  // Why it matters: A negative count must not overflow the countdown,
  // and the function of a walk may change the outline.
  //
  // Given
  widgets::OutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  AddKits(list);

  // When
  const bool minusOne = list.remove_items(0, -1);
  const bool smallest =
      list.remove_items(0, std::numeric_limits<std::int32_t>::min());
  const std::int32_t count = list.full_list_count_items();
  std::vector<std::string> visited;
  list.full_list_do_for_each([&](widgets::ListItem* item) {
    visited.push_back(TextOf(item));
    if (visited.size() == 1) {
      (void)list.remove_item(list.full_list_count_items() - 1);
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
  constexpr std::int32_t kDepth = 100000;
  widgets::OutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  (void)list.add_item(std::make_unique<widgets::StringItem>("b"));
  for (std::int32_t level = 0; level < kDepth; level++) {
    (void)list.add_item(std::make_unique<widgets::StringItem>(
        level == 0 ? "a" : "x", static_cast<std::uint32_t>(level), false));
  }

  // When
  list.full_list_sort_items(
      [](const widgets::ListItem* a, const widgets::ListItem* b) {
        return TextOf(a).compare(TextOf(b));
      });

  // Then
  ASSERT_EQ(list.full_list_count_items(), kDepth + 1);
  EXPECT_EQ(TextOf(list.full_list_item_at(0)), "a");
  EXPECT_EQ(list.full_list_item_at(kDepth - 1)->outline_level(),
            static_cast<std::uint32_t>(kDepth - 1));
  EXPECT_EQ(TextOf(list.full_list_item_at(kDepth)), "b");
  EXPECT_EQ(Visible(list), (std::vector<std::string>{"a", "b"}));
}

// A window with an outline of the first test, Interface collapsed. It
// answers kAsk with the visible items and the selected one.
class OutlineWindow : public BWindow {
 public:
  OutlineWindow() : BWindow({0, 0, 200, 200}, "outline") {
    auto list = std::make_unique<widgets::OutlineListView>(
        gfx::Rect{0, 0, 150, 150}, "outline");
    AddKits(*list);
    list->collapse(list->full_list_item_at(2));
    fList = static_cast<widgets::OutlineListView*>(AddChild(std::move(list)));
    fList->MakeFocus(true);
  }

  void message_received(Message* message) override {
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    for (const std::string& text : Visible(*fList)) {
      (void)reply.add_string("visible", text);
    }
    const std::int32_t selection = fList->current_selection();
    (void)reply.add_string(
        "selected", selection >= 0 ? TextOf(fList->item_at(selection)) : "");
    (void)message->send_reply(reply);
  }

 private:
  widgets::OutlineListView* fList = nullptr;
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
  Messenger window = *Looper::run(std::make_unique<OutlineWindow>());
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  (void)window.send_message(activated);
  widgets::OutlineListView probe("probe");
  const float indent = probe.Look().default_item_spacing(fixed);
  const auto click = [&](float x, std::int32_t item) {
    for (std::uint32_t what : {msg_mouse_down, msg_mouse_up}) {
      Message message(what);
      (void)message.add_point("where", {x, static_cast<float>(item) * 17 + 8});
      (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
      (void)window.send_message(message);
    }
  };
  const auto key = [&](char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)window.send_message(message);
  };
  const auto ask = [&] {
    Message reply;
    (void)window.send_message(Message(kAsk), &reply);
    std::vector<std::string> visible;
    for (std::int32_t i = 0; auto text = reply.find_string("visible", i); i++) {
      visible.emplace_back(*text);
    }
    return std::make_pair(visible,
                          std::string(reply.get_string("selected", "?")));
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

  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
