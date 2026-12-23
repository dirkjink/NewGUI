/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/outline_list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");

std::string text_of(const widgets::ListItem* item) {
  const auto* string_item = dynamic_cast<const widgets::StringItem*>(item);
  return string_item != nullptr ? string_item->text() : "?";
}

// The texts of the visible items.
std::vector<std::string> visible(const widgets::OutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.count_items()));
  for (std::int32_t i = 0; i < list.count_items(); i++) {
    texts.push_back(text_of(list.item_at(i)));
  }
  return texts;
}

// The texts of all items.
std::vector<std::string> full(const widgets::OutlineListView& list) {
  std::vector<std::string> texts;
  texts.reserve(static_cast<std::size_t>(list.full_list_count_items()));
  for (std::int32_t i = 0; i < list.full_list_count_items(); i++) {
    texts.push_back(text_of(list.full_list_item_at(i)));
  }
  return texts;
}

// Kits > (Support), Interface > (BView, Window), Storage; Apps: the
// outline the tests begin with, Support added under Kits by add_under().
void add_kits(widgets::OutlineListView& list) {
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
  // by add_under()), Interface (with BView and Window) and Storage; Apps.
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
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 200}, "outline");
  auto& list = dynamic_cast<widgets::OutlineListView&>(
      *window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));

  // When
  add_kits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);
  widgets::ListItem* interface = list.full_list_item_at(2);
  const std::vector<std::string> all = visible(list);
  const std::uint32_t support_level =
      list.full_list_item_at(1)->outline_level();
  widgets::ListItem* super_of_b_view =
      list.superitem(list.full_list_item_at(3));
  const std::int32_t direct = list.count_items_under(kits, true);
  const std::int32_t under = list.count_items_under(kits, false);
  widgets::ListItem* second = list.item_under_at(kits, true, 1);
  list.collapse(interface);
  const std::vector<std::string> interface_collapsed = visible(list);
  const gfx::Rect storage_frame = list.item_frame(3);
  list.collapse(kits);
  const std::vector<std::string> kits_collapsed = visible(list);
  list.expand(kits);
  const std::vector<std::string> expanded = visible(list);
  const std::unique_ptr<widgets::ListItem> removed =
      list.remove_item(interface);

  // Then
  EXPECT_EQ(all,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(support_level, 1U);
  EXPECT_EQ(super_of_b_view, interface);
  EXPECT_EQ(direct, 3);
  EXPECT_EQ(under, 5);
  EXPECT_EQ(second, interface);
  EXPECT_EQ(interface_collapsed,
            (std::vector<std::string>{"Kits", "Support", "Interface", "Storage",
                                      "Apps"}));
  EXPECT_EQ(storage_frame, (gfx::Rect{0, 3 * 17, 150, 4 * 17}));
  EXPECT_EQ(kits_collapsed, (std::vector<std::string>{"Kits", "Apps"}));
  EXPECT_EQ(expanded, interface_collapsed);
  EXPECT_EQ(removed.get(), interface);
  EXPECT_EQ(full(list),
            (std::vector<std::string>{"Kits", "Support", "Storage", "Apps"}));
  EXPECT_EQ(visible(list), full(list));
  EXPECT_EQ(list.count_items_under(kits, false), 2);
}

TEST(OutlineListViewTest, SubtreesAreWalkedAndRemoved) {
  // What is tested: The outline of the previous test in a window, with
  // the fixed text system: each_item_under() of Kits one level deep, all
  // levels deep and stopping at BView; full_list_do_for_each() stopping at
  // Storage; full_list_index_of() of a point in the fourth row with
  // Interface collapsed; the preferred size; remove_items() of two items
  // from Storage, and past the end; make_empty().
  // Success criteria: One level deep visits Support, Interface, Storage;
  // all levels adds BView and Window; the walk returns the item the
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
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 200}, "outline");
  auto& list = dynamic_cast<widgets::OutlineListView&>(
      *window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  add_kits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);
  const auto walk = [&](bool one_level_only, std::string_view stop_at) {
    std::vector<std::string> visited;
    widgets::ListItem* stopped = list.each_item_under(
        kits, one_level_only, [&](widgets::ListItem* item) {
          visited.push_back(text_of(item));
          return text_of(item) == stop_at ? item : nullptr;
        });
    return std::pair{visited, text_of(stopped)};
  };

  // When
  const auto one_level = walk(true, "");
  const auto all_levels = walk(false, "");
  const auto stopped = walk(false, "BView");
  std::vector<std::string> for_each;
  list.full_list_do_for_each([&](widgets::ListItem* item) {
    for_each.push_back(text_of(item));
    return text_of(item) == "Storage";
  });
  list.collapse(list.full_list_item_at(2));
  const std::int32_t fourth_row =
      list.full_list_index_of(gfx::Point{20, (3 * 17) + 8});
  float width = 0;
  float height = 0;
  list.get_preferred_size(&width, &height);
  const bool removed = list.remove_items(5, 2);
  const std::vector<std::string> after_removing = full(list);
  const bool past_the_end = list.remove_items(9, 1);
  list.make_empty();

  // Then
  EXPECT_EQ(one_level.first,
            (std::vector<std::string>{"Support", "Interface", "Storage"}));
  EXPECT_EQ(all_levels.first,
            (std::vector<std::string>{"Support", "Interface", "BView",
                                      "BWindow", "Storage"}));
  EXPECT_EQ(all_levels.second, "?");
  EXPECT_EQ(stopped.first,
            (std::vector<std::string>{"Support", "Interface", "BView"}));
  EXPECT_EQ(stopped.second, "BView");
  EXPECT_EQ(for_each,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow", "Storage"}));
  EXPECT_EQ(fourth_row, 5);
  EXPECT_FLOAT_EQ(width, 103);
  EXPECT_FLOAT_EQ(height, 5 * 17);
  EXPECT_TRUE(removed);
  EXPECT_EQ(after_removing,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow"}));
  EXPECT_FALSE(past_the_end);
  EXPECT_EQ(list.full_list_count_items(), 0);
  EXPECT_EQ(list.count_items(), 0);
}

TEST(OutlineListViewTest, ASubtreeComesBackWhole) {
  // What is tested: The outline of add_kits() with Interface collapsed and
  // selected: remove_subtree() of Interface, then add_list() of what it
  // gave back at Interface's old place; remove_subtree() of nothing and of
  // an item not in the outline.
  // Success criteria: remove_subtree() gives back Interface, BView and
  // BWindow in this order, at their levels (1, 2, 2), deselected; the
  // outline keeps Kits, Support, Storage and Apps, nothing selected.
  // add_list() puts the subtree back as it was. Nothing and a stranger
  // give back an empty vector and change nothing.
  // Why it matters: remove_item() destroys the subitems, while
  // ColumnListView::remove_row() gives a row back with its subrows; moving
  // a subtree needs the whole of it (ADR-138).
  //
  // Given
  widgets::OutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  add_kits(list);
  widgets::ListItem* interface = list.full_list_item_at(2);
  list.collapse(interface);
  list.select(list.index_of(interface));
  widgets::StringItem stranger("stranger");

  // When
  std::vector<std::unique_ptr<widgets::ListItem>> subtree =
      list.remove_subtree(interface);
  const std::vector<std::string> after_removing = full(list);
  const std::int32_t selection = list.current_selection();
  std::vector<std::string> texts;
  std::vector<std::uint32_t> levels;
  bool any_selected = false;
  for (const std::unique_ptr<widgets::ListItem>& item : subtree) {
    texts.push_back(text_of(item.get()));
    levels.push_back(item->outline_level());
    any_selected = any_selected || item->is_selected();
  }
  const bool added = list.add_list(std::move(subtree), 2);
  const std::vector<std::string> after_adding = full(list);
  const bool nothing = list.remove_subtree(nullptr).empty();
  const bool from_stranger = list.remove_subtree(&stranger).empty();

  // Then
  EXPECT_EQ(texts, (std::vector<std::string>{"Interface", "BView", "BWindow"}));
  EXPECT_EQ(levels, (std::vector<std::uint32_t>{1, 2, 2}));
  EXPECT_FALSE(any_selected);
  EXPECT_EQ(after_removing,
            (std::vector<std::string>{"Kits", "Support", "Storage", "Apps"}));
  EXPECT_EQ(selection, -1);
  EXPECT_TRUE(added);
  EXPECT_EQ(after_adding,
            (std::vector<std::string>{"Kits", "Support", "Interface", "BView",
                                      "BWindow", "Storage", "Apps"}));
  EXPECT_TRUE(nothing);
  EXPECT_TRUE(from_stranger);
  EXPECT_EQ(list.full_list_count_items(), 7);
}

TEST(OutlineListViewTest, CollapsingPassesTheSelectionUp) {
  // What is tested: In the outline of the first test, BView selected,
  // then Kits collapsed; an item of level 1 inserted at full list index
  // 2, collapsed, before Interface (level 1) and before BView (level 2)
  // once Kits is expanded again.
  // Success criteria: A selected subitem that is hidden passes its
  // selection to the collapsed item: Kits is selected. An item inserted
  // before deeper items becomes their superitem: inserted collapsed
  // before BView, it hides BView and Window.
  // Why it matters: The selection never stays on an item that cannot be
  // seen, and the outline follows the levels wherever items are added.
  //
  // Given
  test::FixedTextSystem fixed;
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 200}, "outline");
  auto& list = dynamic_cast<widgets::OutlineListView&>(
      *window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  add_kits(list);
  widgets::ListItem* kits = list.full_list_item_at(0);

  // When
  list.select(3);
  const std::string selected = text_of(list.item_at(list.current_selection()));
  list.collapse(kits);
  const std::int32_t after_collapse = list.current_selection();
  const std::int32_t full_after_collapse = list.full_list_current_selection();
  list.expand(kits);
  (void)list.add_item(std::make_unique<widgets::StringItem>("Group", 1, false),
                      3);

  // Then
  EXPECT_EQ(selected, "BView");
  EXPECT_EQ(after_collapse, 0);
  EXPECT_EQ(full_after_collapse, 0);
  EXPECT_FALSE(list.full_list_item_at(4)->is_selected());
  EXPECT_EQ(full(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "BView", "BWindow", "Storage", "Apps"}));
  EXPECT_EQ(visible(list),
            (std::vector<std::string>{"Kits", "Support", "Interface", "Group",
                                      "Storage", "Apps"}));
  EXPECT_EQ(list.superitem(list.full_list_item_at(4)),
            list.full_list_item_at(3));
}

TEST(OutlineListViewTest, SortingAndSwappingKeepTheSubitems) {
  // What is tested: The outline of the first test sorted by text; then
  // the visible Apps and Kits swapped, and Support with Apps (which are
  // not siblings); then move_item().
  // Success criteria: Sorting orders the items of each level among
  // themselves, each with its subitems: Apps before Kits, under Kits
  // Interface, Storage, Support, under Interface BView before Window.
  // Swapping moves each item with its subitems, in the full list and
  // among the visible items; items under different superitems are not
  // swapped, nor are items moved.
  // Why it matters: The tree stays whole through every reordering.
  //
  // Given
  test::FixedTextSystem fixed;
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 200, 200}, "outline");
  auto& list = dynamic_cast<widgets::OutlineListView&>(
      *window.add_child(std::make_unique<widgets::OutlineListView>(
          gfx::Rect{0, 0, 150, 150}, "outline")));
  add_kits(list);

  // When
  list.full_list_sort_items(
      [](const widgets::ListItem* a, const widgets::ListItem* b) {
        return text_of(a).compare(text_of(b));
      });
  const std::vector<std::string> sorted = full(list);
  const bool swapped = list.swap_items(0, 1);
  const bool not_siblings = list.swap_items(1, 2);
  const bool moved = list.move_item(0, 3);

  // Then
  EXPECT_EQ(sorted,
            (std::vector<std::string>{"Apps", "Kits", "Interface", "BView",
                                      "BWindow", "Storage", "Support"}));
  EXPECT_TRUE(swapped);
  EXPECT_FALSE(not_siblings);
  EXPECT_FALSE(moved);
  EXPECT_EQ(full(list),
            (std::vector<std::string>{"Kits", "Interface", "BView", "BWindow",
                                      "Storage", "Support", "Apps"}));
  EXPECT_EQ(visible(list), full(list));
  EXPECT_EQ(list.item_frame(6).y0, 6 * 17);
}

// An outline whose selection_changed() records the full list.
class RecordingOutline : public widgets::OutlineListView {
 public:
  RecordingOutline()
      : widgets::OutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    std::string seen;
    full_list_do_for_each([&](widgets::ListItem* item) {
      seen += text_of(item) + std::to_string(item->outline_level()) + " ";
      return false;
    });
    seen_texts.push_back(seen);
  }

  std::vector<std::string> seen_texts;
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
  add_kits(list);
  list.select(0);
  list.seen_texts.clear();

  // When
  const std::unique_ptr<widgets::ListItem> removed =
      list.remove_item(list.full_list_item_at(0));

  // Then
  EXPECT_EQ(list.seen_texts, std::vector<std::string>{"Apps0 "});
  EXPECT_EQ(text_of(removed.get()), "Kits");
  EXPECT_EQ(full(list), std::vector<std::string>{"Apps"});
  EXPECT_EQ(visible(list), std::vector<std::string>{"Apps"});
}

// An outline whose selection_changed() runs a change once.
class ChangingOutline : public widgets::OutlineListView {
 public:
  ChangingOutline()
      : widgets::OutlineListView(gfx::Rect{0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    const std::function<void(widgets::OutlineListView&)> change =
        std::move(pending_change);
    pending_change = nullptr;
    if (change) {
      change(*this);
    }
  }

  std::function<void(widgets::OutlineListView&)> pending_change;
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
  add_kits(emptying);
  emptying.select(3);
  emptying.pending_change = [](widgets::OutlineListView& list) {
    list.make_empty();
  };
  ChangingOutline sorting;
  add_kits(sorting);
  sorting.select(3);
  sorting.pending_change = [](widgets::OutlineListView& list) {
    list.full_list_sort_items(
        [](const widgets::ListItem* a, const widgets::ListItem* b) {
          return text_of(a).compare(text_of(b));
        });
  };

  // When
  const std::unique_ptr<widgets::ListItem> emptied =
      emptying.remove_item(emptying.full_list_item_at(0));
  const std::unique_ptr<widgets::ListItem> sorted =
      sorting.remove_item(sorting.full_list_item_at(0));

  // Then
  EXPECT_EQ(text_of(emptied.get()), "Kits");
  EXPECT_TRUE(full(emptying).empty());
  EXPECT_TRUE(visible(emptying).empty());
  EXPECT_EQ(text_of(sorted.get()), "Kits");
  EXPECT_EQ(full(sorting), std::vector<std::string>{"Apps"});
  EXPECT_EQ(visible(sorting), std::vector<std::string>{"Apps"});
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
  list.pending_change = [](widgets::OutlineListView& changed) {
    (void)changed.remove_item(changed.full_list_item_at(0));
  };

  // When
  const std::unique_ptr<widgets::ListItem> old =
      list.replace_item(2, std::make_unique<widgets::StringItem>("x"));

  // Then
  EXPECT_EQ(text_of(old.get()), "c");
  EXPECT_EQ(full(list), (std::vector<std::string>{"b", "x", "d"}));
  EXPECT_EQ(visible(list), (std::vector<std::string>{"b", "x", "d"}));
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
  add_kits(list);

  // When
  const bool minus_one = list.remove_items(0, -1);
  const bool smallest =
      list.remove_items(0, std::numeric_limits<std::int32_t>::min());
  const std::int32_t count = list.full_list_count_items();
  std::vector<std::string> visited;
  list.full_list_do_for_each([&](widgets::ListItem* item) {
    visited.push_back(text_of(item));
    if (visited.size() == 1) {
      (void)list.remove_item(list.full_list_count_items() - 1);
    }
    return false;
  });

  // Then
  EXPECT_FALSE(minus_one);
  EXPECT_FALSE(smallest);
  EXPECT_EQ(count, 7);
  EXPECT_EQ(visited, (std::vector<std::string>{"Kits", "Support", "Interface",
                                               "BView", "BWindow", "Storage"}));
}

TEST(OutlineListViewTest, DeepOutlinesAreSorted) {
  // What is tested: An outline of depth items, each collapsed and one
  // level below the one before, and a second item of level 0 before
  // them; sorted by text.
  // Success criteria: Sorting finishes and puts the chain (its top item
  // "a") before the second item ("b"), the chain in order below it.
  // Why it matters: Levels are not limited; sorting once recursed per
  // level and ran out of stack on deep outlines.
  //
  // Given
  constexpr std::int32_t depth = 100000;
  widgets::OutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  (void)list.add_item(std::make_unique<widgets::StringItem>("b"));
  for (std::int32_t level = 0; level < depth; level++) {
    (void)list.add_item(std::make_unique<widgets::StringItem>(
        level == 0 ? "a" : "x", static_cast<std::uint32_t>(level), false));
  }

  // When
  list.full_list_sort_items(
      [](const widgets::ListItem* a, const widgets::ListItem* b) {
        return text_of(a).compare(text_of(b));
      });

  // Then
  ASSERT_EQ(list.full_list_count_items(), depth + 1);
  EXPECT_EQ(text_of(list.full_list_item_at(0)), "a");
  EXPECT_EQ(list.full_list_item_at(depth - 1)->outline_level(),
            static_cast<std::uint32_t>(depth - 1));
  EXPECT_EQ(text_of(list.full_list_item_at(depth)), "b");
  EXPECT_EQ(visible(list), (std::vector<std::string>{"a", "b"}));
}

// A window with an outline of the first test, Interface collapsed. It
// answers msg_ask with the visible items and the selected one.
class OutlineWindow : public Window {
 public:
  OutlineWindow() : Window({0, 0, 200, 200}, "outline") {
    auto list = std::make_unique<widgets::OutlineListView>(
        gfx::Rect{0, 0, 150, 150}, "outline");
    add_kits(*list);
    list->collapse(list->full_list_item_at(2));
    list_ = dynamic_cast<widgets::OutlineListView*>(add_child(std::move(list)));
    list_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& text : visible(*list_)) {
      (void)reply.add_string("visible", text);
    }
    const std::int32_t selection = list_->current_selection();
    (void)reply.add_string(
        "selected", selection >= 0 ? text_of(list_->item_at(selection)) : "");
    (void)message->send_reply(reply);
  }

 private:
  widgets::OutlineListView* list_ = nullptr;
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
  const test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Messenger window = *Looper::run(std::make_unique<OutlineWindow>());
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  (void)window.send_message(activated);
  const widgets::OutlineListView probe("probe");
  const float indent = probe.look().default_item_spacing(fixed);
  const auto click = [&](float x, std::int32_t item) {
    for (const std::uint32_t what : {msg_mouse_down, msg_mouse_up}) {
      Message message(what);
      (void)message.add_point("where",
                              {x, (static_cast<float>(item) * 17) + 8});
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
    (void)window.send_message(Message(msg_ask), &reply);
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
  key(keys::left_arrow);
  const auto collapsed = ask();
  key(keys::left_arrow);
  const auto up = ask();
  key(keys::right_arrow);
  const auto down = ask();
  key(keys::right_arrow);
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
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

// An outline of 150 × 150 in a window, with the fixed text system for the
// duration of a test.
class OutlineFixture {
 public:
  OutlineFixture() : window_({0, 0, 200, 200}, "outline") {
    text::TextSystem::set_default(&text_);
    list_ = dynamic_cast<widgets::OutlineListView*>(
        window_.add_child(std::make_unique<widgets::OutlineListView>(
            gfx::Rect{0, 0, 150, 150}, "outline")));
  }

  ~OutlineFixture() { text::TextSystem::set_default(nullptr); }
  OutlineFixture(const OutlineFixture&) = delete;
  OutlineFixture& operator=(const OutlineFixture&) = delete;
  OutlineFixture(OutlineFixture&&) = delete;
  OutlineFixture& operator=(OutlineFixture&&) = delete;

  widgets::OutlineListView& list() { return *list_; }

 private:
  test::FixedTextSystem text_;
  Window window_;
  widgets::OutlineListView* list_ = nullptr;
};

// Whether the visible \a item shows a latch (has subitems), as assistive
// technology learns it.
bool has_latch(const widgets::OutlineListView& list,
               const widgets::ListItem* item) {
  std::vector<accessibility::AccessibleItem> items;
  list.get_accessible_items(&items);
  const auto index = static_cast<std::size_t>(list.index_of(item));
  if (index >= items.size()) {
    return false;
  }
  const accessibility::AccessibleStates states = items[index].info.states;
  return states.has(accessibility::AccessibleState::expanded) ||
         states.has(accessibility::AccessibleState::collapsed);
}

// A list of string items with the texts \a texts at \a level.
std::vector<std::unique_ptr<widgets::ListItem>> items_of(
    std::initializer_list<std::string_view> texts, std::uint32_t level = 0) {
  std::vector<std::unique_ptr<widgets::ListItem>> items;
  for (const std::string_view text : texts) {
    items.push_back(std::make_unique<widgets::StringItem>(text, level));
  }
  return items;
}

// An outline view that records both counts whenever its selection changes.
class CountingOutline : public widgets::OutlineListView {
 public:
  CountingOutline() : OutlineListView({0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    counts.emplace_back(full_list_count_items(), count_items());
  }

  std::vector<std::pair<std::int32_t, std::int32_t>> counts;
};

TEST(OutlineListViewTest, MakeEmptyNotifiesWhenBothListsAreEmpty) {
  // What is tested: An outline of Kits with the subitem Interface and of
  //   Apps, Apps selected, then emptied.
  // Success criteria: The selection is notified once, when the full list
  //   and the visible one are both empty.
  // Why it matters: A change of the selection is notified last (ADR-140),
  //   and never while only one of the two lists is cleared (API consistency
  //   analysis 2026-12-16T15-02-14, finding 34).
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  CountingOutline list;
  (void)list.add_list(items_of({"Kits", "Apps"}));
  (void)list.add_item(std::make_unique<widgets::StringItem>("Interface", 1), 1);
  list.select(2);
  list.counts.clear();

  // When
  list.make_empty();

  // Then
  EXPECT_EQ(list.counts,
            (std::vector<std::pair<std::int32_t, std::int32_t>>{{0, 0}}));
  EXPECT_EQ(list.full_list_count_items(), 0);
  EXPECT_EQ(list.count_items(), 0);
}

// An outline view that records the hook and the selection message.
class NotifyingOutline : public widgets::OutlineListView {
 public:
  NotifyingOutline() : OutlineListView({0, 0, 150, 150}, "outline") {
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

TEST(OutlineListViewTest, ASwapThatMovesTheSelectionNotifiesOnce) {
  // What is tested: An outline of Kits with the subitem Interface, of Apps
  //   and of Docs, Apps selected: swap_items() of Apps and Docs, which
  //   moves the selected item; then, Docs selected, of Kits and Apps, a
  //   block of two and one of one, which moves Docs between them; then of
  //   Apps and Kits with nothing selected.
  // Success criteria: The first two swaps notify once each, hook then
  //   message, and the selected item is at its new index (3, then 1); the
  //   third swap moves no selected item and notifies nothing.
  // Why it matters: ListView::swap_items() promises a notification when the
  //   selection changed (ADR-140). The outline view, which swaps an item with
  //   its subitems, never notified, so a program that keeps the selected
  //   index from the selection message acted on another item.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  NotifyingOutline list;
  (void)list.add_list(items_of({"Kits", "Apps", "Docs"}));
  (void)list.add_item(std::make_unique<widgets::StringItem>("Interface", 1), 1);
  list.select(2);
  list.events.clear();
  const std::vector<std::string> once{"hook", "message"};

  // When
  (void)list.swap_items(2, 3);
  const std::vector<std::string> moved = std::exchange(list.events, {});
  const std::int32_t selected_after_first = list.current_selection();
  list.select(2);
  list.events.clear();
  (void)list.swap_items(0, 3);
  const std::vector<std::string> shifted = std::exchange(list.events, {});
  const std::int32_t selected_after_second = list.current_selection();
  list.deselect_all();
  list.events.clear();
  (void)list.swap_items(0, 2);

  // Then
  EXPECT_EQ(moved, once);
  EXPECT_EQ(selected_after_first, 3);
  EXPECT_EQ(shifted, once);
  EXPECT_EQ(selected_after_second, 1);
  EXPECT_TRUE(list.events.empty());
  EXPECT_EQ(visible(list),
            (std::vector<std::string>{"Kits", "Interface", "Docs", "Apps"}));
}

TEST(OutlineListViewTest, ASortThatMovesTheSelectionNotifiesOnce) {
  // What is tested: An outline of Kits with the subitem Interface, of Apps
  //   and of Docs, Apps selected (index 2): sort_items() by name, which
  //   moves Apps to the top; then the same sort again; then swap_items() of
  //   an index with itself, in range and out of range.
  // Success criteria: The first sort notifies once, hook then message, and
  //   Apps stays selected, at 0; the second sort moves nothing and notifies
  //   nothing. swap_items(1, 1) succeeds, swap_items(7, 7) fails, as
  //   ListView's does.
  // Why it matters: The outline's sort keeps the selected items selected at
  //   their new indices; without a notification a program that keeps the
  //   selected index from the selection message acts on another item (as
  //   for a swap, ADR-140).
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  NotifyingOutline list;
  (void)list.add_list(items_of({"Kits", "Apps", "Docs"}));
  (void)list.add_item(std::make_unique<widgets::StringItem>("Interface", 1), 1);
  list.select(2);
  list.events.clear();
  const auto by_name = [](const widgets::ListItem* a,
                          const widgets::ListItem* b) {
    return text_of(a).compare(text_of(b));
  };

  // When
  list.sort_items(by_name);
  const std::vector<std::string> sorted = std::exchange(list.events, {});
  const std::int32_t selected = list.current_selection();
  list.sort_items(by_name);
  const bool same_in_range = list.swap_items(1, 1);
  const bool same_out_of_range = list.swap_items(7, 7);

  // Then
  EXPECT_EQ(sorted, (std::vector<std::string>{"hook", "message"}));
  EXPECT_EQ(selected, 0);
  EXPECT_TRUE(list.events.empty());
  EXPECT_EQ(visible(list),
            (std::vector<std::string>{"Apps", "Docs", "Kits", "Interface"}));
  EXPECT_TRUE(same_in_range);
  EXPECT_FALSE(same_out_of_range);
}

// An outline view that records both counts whenever its selection changes
// and selects its first item while nothing is selected.
class ReselectingOutline : public widgets::OutlineListView {
 public:
  ReselectingOutline() : OutlineListView({0, 0, 150, 150}, "outline") {}

  void selection_changed() override {
    counts.emplace_back(full_list_count_items(), count_items());
    if (current_selection() < 0 && count_items() > 0) {
      select(0);
    }
  }

  std::vector<std::pair<std::int32_t, std::int32_t>> counts;
};

TEST(OutlineListViewTest,
     AHookThatSelectsWhileTheOutlineEmptiesSeesWholeLists) {
  // What is tested: An outline of Kits with the subitem Interface and of
  //   Apps, Apps selected, whose selection_changed() selects the first item
  //   while nothing is selected; then emptied.
  // Success criteria: The hook is called once, when both lists are empty,
  //   and finds nothing to select.
  // Why it matters: Called while the outline emptied, it saw 3 visible items
  //   of an outline with no item, and an item it added then stayed in the
  //   full list after it was destroyed.
  //
  // Given
  test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  ReselectingOutline list;
  (void)list.add_list(items_of({"Kits", "Apps"}));
  (void)list.add_item(std::make_unique<widgets::StringItem>("Interface", 1), 1);
  list.select(2);
  list.counts.clear();

  // When
  list.make_empty();

  // Then
  EXPECT_EQ(list.counts,
            (std::vector<std::pair<std::int32_t, std::int32_t>>{{0, 0}}));
  EXPECT_EQ(list.full_list_count_items(), 0);
  EXPECT_EQ(list.count_items(), 0);
}

TEST(OutlineListViewTest, AnEmptyCallableIsRefusedBeforeAnythingChanges) {
  // What is tested: The outline of the first test: full_list_do_for_each()
  //   and each_item_under() with an empty std::function, sort_items(),
  //   full_list_sort_items() and sort_items_under() with an empty compare
  //   function.
  // Success criteria: In a release build none throws, each_item_under()
  //   gives nullptr and the order stays; in a debug build each asserts.
  // Why it matters: std::bad_function_call crossed the API, against N2.2.
  //   A programming error asserts and is ignored (ADR-138).
  //
  // Given
  widgets::OutlineListView list(gfx::Rect{0, 0, 150, 150}, "outline");
  add_kits(list);
  const std::vector<std::string> before = full(list);
  const widgets::ListItemCompare no_compare;
  const std::function<bool(widgets::ListItem*)> no_function;
  const std::function<widgets::ListItem*(widgets::ListItem*)> no_visitor;

  // When / Then
#ifdef NDEBUG
  EXPECT_NO_THROW({
    list.full_list_do_for_each(no_function);
    EXPECT_EQ(list.each_item_under(nullptr, false, no_visitor), nullptr);
    list.sort_items(no_compare);
    list.full_list_sort_items(no_compare);
    list.sort_items_under(nullptr, true, no_compare);
  });
  EXPECT_EQ(full(list), before);
#else
  EXPECT_DEATH(list.full_list_do_for_each(no_function), "without a function");
  EXPECT_DEATH((void)list.each_item_under(nullptr, false, no_visitor),
               "without a function");
  EXPECT_DEATH(list.sort_items(no_compare), "without a compare function");
  EXPECT_DEATH(list.full_list_sort_items(no_compare),
               "without a compare function");
  EXPECT_DEATH(list.sort_items_under(nullptr, true, no_compare),
               "without a compare function");
#endif
}

TEST(OutlineListViewTest, TheFullListGrowsAtItsEdgesAndRefusesStrangers) {
  // What is tested: An empty outline: its first and last item and its
  //   preferred size; add_list() of nothing, of Kits and Apps, and of
  //   Interface and Storage (level 1) at 1, of A, nothing and B at 0;
  //   add_item() of nothing, of X at -5 and of Y at 99, then of X at 0 and of
  //   Y at the end; is_expanded() of Kits and of 99; add_under() of
  //   nothing and below an item not in the list; Kits collapsed, then Z
  //   added under it and W (level 0) added before Apps; the full list
  //   index of nothing, of a stranger and of a point below the items; the
  //   full list selection without one; the superitem of a stranger; a
  //   stranger collapsed; the hidden Interface collapsed.
  // Success criteria: An empty outline has no first or last item and
  //   reports its frame as preferred size. add_list() of an empty list
  //   succeeds, as ListView's does (ADR-138), refuses a list holding nothing,
  //   adding none of it, and inserts the items one after the other; add_item()
  //   refuses nothing and an index out of the full list, as ListView does
  //   (ADR-138; API consistency analysis 2026-12-16T15-02-14, finding 29).
  //   Strangers and nothing are refused or not found; a stranger stays
  //   expanded. Z under the collapsed Kits stays hidden; W shows right after
  //   Kits, the last visible item before it. Collapsing the hidden Interface
  //   changes only its own state.
  // Why it matters: The full list must stay one tree whatever the
  //   application adds where; refusing strangers keeps it whole.
  //
  // Given
  OutlineFixture fixture;
  widgets::OutlineListView& list = fixture.list();
  widgets::StringItem stranger("stranger");
  float empty_width = 0;
  float empty_height = 0;

  // When
  const bool no_first = list.full_list_first_item() == nullptr;
  const bool no_last = list.full_list_last_item() == nullptr;
  const bool was_empty = list.full_list_is_empty();
  list.get_preferred_size(&empty_width, &empty_height);
  const bool added_nothing = list.add_list({});
  const bool added_two = list.add_list(items_of({"Kits", "Apps"}));
  const bool added_at = list.add_list(items_of({"Interface", "Storage"}, 1), 1);
  std::vector<std::unique_ptr<widgets::ListItem>> with_null;
  with_null.push_back(std::make_unique<widgets::StringItem>("A"));
  with_null.push_back(nullptr);
  with_null.push_back(std::make_unique<widgets::StringItem>("B"));
  const bool added_with_null = list.add_list(std::move(with_null), 0);
  const bool added_null = list.add_item(nullptr);
  const bool added_before =
      list.add_item(std::make_unique<widgets::StringItem>("X"), -5);
  const bool added_beyond =
      list.add_item(std::make_unique<widgets::StringItem>("Y"), 99);
  list.add_item(std::make_unique<widgets::StringItem>("X"), 0);
  list.add_item(std::make_unique<widgets::StringItem>("Y"),
                list.full_list_count_items());
  const std::vector<std::string> after_adding = full(list);
  const bool kits_expanded = list.is_expanded(1);
  const bool beyond_expanded = list.is_expanded(99);
  widgets::ListItem* kits = list.full_list_item_at(1);
  const bool under_null = list.add_under(nullptr, kits);
  const bool under_stranger =
      list.add_under(std::make_unique<widgets::StringItem>("S"), &stranger);
  list.collapse(kits);
  const bool under_collapsed =
      list.add_under(std::make_unique<widgets::StringItem>("Z"), kits);
  list.add_item(std::make_unique<widgets::StringItem>("W"), 5);
  const std::int32_t index_of_null = list.full_list_index_of(nullptr);
  const std::int32_t index_of_stranger = list.full_list_index_of(&stranger);
  const std::int32_t index_below = list.full_list_index_of(gfx::Point{5, 140});
  const std::int32_t no_selection = list.full_list_current_selection();
  const bool no_superitem = list.superitem(&stranger) == nullptr;
  list.collapse(&stranger);
  widgets::ListItem* interface = list.full_list_item_at(3);
  list.collapse(interface);

  // Then
  EXPECT_TRUE(no_first);
  EXPECT_TRUE(no_last);
  EXPECT_TRUE(was_empty);
  EXPECT_EQ(empty_width, 150);
  EXPECT_EQ(empty_height, 150);
  EXPECT_TRUE(added_nothing);
  EXPECT_TRUE(added_two);
  EXPECT_TRUE(added_at);
  EXPECT_FALSE(added_with_null);
  EXPECT_FALSE(added_null);
  EXPECT_FALSE(added_before);
  EXPECT_FALSE(added_beyond);
  EXPECT_EQ(after_adding, (std::vector<std::string>{"X", "Kits", "Interface",
                                                    "Storage", "Apps", "Y"}));
  EXPECT_TRUE(kits_expanded);
  EXPECT_FALSE(beyond_expanded);
  EXPECT_FALSE(under_null);
  EXPECT_FALSE(under_stranger);
  EXPECT_TRUE(under_collapsed);
  EXPECT_EQ(full(list),
            (std::vector<std::string>{"X", "Kits", "Z", "Interface", "Storage",
                                      "W", "Apps", "Y"}));
  EXPECT_EQ(visible(list),
            (std::vector<std::string>{"X", "Kits", "W", "Apps", "Y"}));
  EXPECT_EQ(text_of(list.full_list_first_item()), "X");
  EXPECT_EQ(text_of(list.full_list_last_item()), "Y");
  EXPECT_FALSE(list.full_list_is_empty());
  EXPECT_EQ(index_of_null, -1);
  EXPECT_EQ(index_of_stranger, -1);
  EXPECT_EQ(index_below, -1);
  EXPECT_EQ(no_selection, -1);
  EXPECT_TRUE(no_superitem);
  EXPECT_FALSE(interface->is_expanded());
  EXPECT_TRUE(stranger.is_expanded());
}

// An item that counts the items of its kind that still exist.
class CountedItem final : public widgets::StringItem {
 public:
  CountedItem(std::string_view text, std::uint32_t level, int* count)
      : StringItem(text, level), count_(count) {
    ++*count_;
  }
  CountedItem(const CountedItem&) = delete;
  CountedItem& operator=(const CountedItem&) = delete;
  CountedItem(CountedItem&&) = delete;
  CountedItem& operator=(CountedItem&&) = delete;
  ~CountedItem() override { --*count_; }

 private:
  int* count_;
};

TEST(OutlineListViewTest, TheListOwnsTheHiddenItemsToo) {
  // What is tested: Two outlines of a superitem with two subitems, whose
  //   items count themselves. In the first the superitem is collapsed and
  //   expanded, collapsed again, a hidden subitem removed and the list
  //   emptied. The second is destroyed while its superitem is collapsed.
  // Success criteria: items() names the visible items only, in order, and
  //   expanding shows the same objects again. Collapsing destroys nothing,
  //   the removed subitem belongs to the caller, and emptying or destroying
  //   the list destroys the hidden items with the visible ones.
  // Why it matters: Whether an item is visible must not decide who owns
  //   it: two defects came from items that changed their owner on
  //   collapsing.
  //
  // Given
  int count = 0;
  const auto fill = [&count](widgets::OutlineListView& list) {
    list.add_item(std::make_unique<CountedItem>("super", 0, &count));
    list.add_item(std::make_unique<CountedItem>("a", 1, &count));
    list.add_item(std::make_unique<CountedItem>("b", 1, &count));
  };
  OutlineFixture fixture;
  widgets::OutlineListView& list = fixture.list();
  fill(list);
  auto second = std::make_unique<widgets::OutlineListView>(
      gfx::Rect{0, 0, 150, 150}, "second");
  fill(*second);
  const auto shown = [&list] {
    return std::vector<widgets::ListItem*>(list.items().begin(),
                                           list.items().end());
  };
  const std::vector<widgets::ListItem*> before = shown();

  // When
  list.collapse(before.at(0));
  const std::vector<widgets::ListItem*> collapsed = shown();
  const int count_collapsed = count;
  list.expand(before.at(0));
  const std::vector<widgets::ListItem*> expanded = shown();
  list.collapse(before.at(0));
  std::unique_ptr<widgets::ListItem> removed = list.remove_item(before.at(1));
  const int count_removed = count;
  removed.reset();
  const int count_dropped = count;
  list.make_empty();
  const int count_emptied = count;
  second->collapse(second->full_list_item_at(0));
  second.reset();

  // Then
  EXPECT_EQ(before.size(), 3U);
  EXPECT_EQ(collapsed, std::vector<widgets::ListItem*>{before.at(0)});
  EXPECT_EQ(count_collapsed, 6);
  EXPECT_EQ(expanded, before);
  EXPECT_EQ(count_removed, 6);
  EXPECT_EQ(count_dropped, 5);
  EXPECT_EQ(count_emptied, 3);
  EXPECT_EQ(count, 0);
}

TEST(OutlineListViewTest, SubtreesEndAtTheirLastItemAndStrangersHaveNone) {
  // What is tested: The outline of the first test: count_items_under(),
  //   each_item_under() and item_under_at() of a stranger, of Apps (the
  //   last item, without subitems) and of Interface beyond its two
  //   subitems; the subitems of Kits sorted one level deep, descending;
  //   swap_items() of an item with itself and with indices outside;
  //   move_item(); replace_item() with nothing and at -1; remove_item() of
  //   -1 and of a stranger; Q added under Apps and removed, BWindow and
  //   BView removed; the preferred size into nothing.
  // Success criteria: A stranger has no subtree. Apps has none either;
  //   past the subitems of Interface item_under_at() finds nothing. Kits'
  //   subitems are sorted Support, Storage, Interface, each with its own
  //   subitems. Swapping an item with itself succeeds, outside it fails,
  //   moving is refused, replacing with nothing or outside fails, and
  //   removing -1 or a stranger takes nothing. Removing the last subitem
  //   leaves Apps and Interface without subitems.
  // Why it matters: Walks and edits at the ends of subtrees and of the
  //   list are where outlines break.
  //
  // Given
  OutlineFixture fixture;
  widgets::OutlineListView& list = fixture.list();
  add_kits(list);
  widgets::StringItem stranger("stranger");
  widgets::ListItem* kits = list.full_list_item_at(0);
  widgets::ListItem* interface = list.full_list_item_at(2);
  widgets::ListItem* apps = list.full_list_item_at(6);
  const auto none = [](widgets::ListItem* /*item*/) -> widgets::ListItem* {
    return nullptr;
  };
  const auto descending = [](const widgets::ListItem* a,
                             const widgets::ListItem* b) {
    return text_of(b).compare(text_of(a));
  };

  // When
  const std::int32_t stranger_count = list.count_items_under(&stranger, false);
  const bool stranger_walk =
      list.each_item_under(&stranger, false, none) == nullptr;
  const bool stranger_at = list.item_under_at(&stranger, false, 0) == nullptr;
  const std::int32_t apps_count = list.count_items_under(apps, false);
  const bool apps_walk = list.each_item_under(apps, false, none) == nullptr;
  const bool apps_at = list.item_under_at(apps, false, 0) == nullptr;
  const bool past_interface =
      list.item_under_at(interface, false, 5) == nullptr;
  list.sort_items_under(kits, true, descending);
  const std::vector<std::string> sorted = full(list);
  const bool swapped_itself = list.swap_items(1, 1);
  const bool swapped_negative = list.swap_items(-1, 0);
  const bool swapped_beyond = list.swap_items(0, 99);
  const bool moved = list.move_item(0, 1);
  const bool replaced_nothing = list.replace_item(0, nullptr) == nullptr;
  const bool replaced_outside =
      list.replace_item(-1, std::make_unique<widgets::StringItem>("R")) ==
      nullptr;
  const bool removed_negative = list.remove_item(-1) == nullptr;
  const bool removed_stranger = list.remove_item(&stranger) == nullptr;
  list.add_under(std::make_unique<widgets::StringItem>("Q"), apps);
  const bool apps_had_subitems = has_latch(list, apps);
  (void)list.remove_item(list.full_list_count_items() - 1);
  (void)list.remove_item(list.full_list_index_of(interface) + 2);
  (void)list.remove_item(list.full_list_index_of(interface) + 1);
  list.get_preferred_size(nullptr, nullptr);

  // Then
  EXPECT_EQ(stranger_count, 0);
  EXPECT_TRUE(stranger_walk);
  EXPECT_TRUE(stranger_at);
  EXPECT_EQ(apps_count, 0);
  EXPECT_TRUE(apps_walk);
  EXPECT_TRUE(apps_at);
  EXPECT_TRUE(past_interface);
  EXPECT_EQ(sorted,
            (std::vector<std::string>{"Kits", "Support", "Storage", "Interface",
                                      "BView", "BWindow", "Apps"}));
  EXPECT_TRUE(swapped_itself);
  EXPECT_FALSE(swapped_negative);
  EXPECT_FALSE(swapped_beyond);
  EXPECT_FALSE(moved);
  EXPECT_TRUE(replaced_nothing);
  EXPECT_TRUE(replaced_outside);
  EXPECT_TRUE(removed_negative);
  EXPECT_TRUE(removed_stranger);
  EXPECT_TRUE(apps_had_subitems);
  EXPECT_FALSE(has_latch(list, apps));
  EXPECT_FALSE(has_latch(list, interface));
  EXPECT_EQ(full(list), (std::vector<std::string>{"Kits", "Support", "Storage",
                                                  "Interface", "Apps"}));
}

TEST(OutlineListViewTest, KeysAndAssistiveActionsWorkOnTheVisibleItems) {
  // What is tested: The outline of the first test, multiple selection,
  //   Interface collapsed; the keys sent to it directly: Apps selected,
  //   Interface expanded and collapsed again above it; Interface selected
  //   and Right; Down; a key of two bytes; then BView selected and a
  //   collapsed item New (level 1) inserted before it; assistive actions:
  //   items asked into nothing, a click on Kits, expand on index 99 and on
  //   Apps.
  // Success criteria: The selected Apps stays selected while items above
  //   it collapse and expand. Right expands the selected collapsed
  //   Interface; Down selects the next item, BView; other keys go to the
  //   list. New becomes the collapsed superitem of BView and BWindow,
  //   which hide and lose the selection. The click selects Kits; expand
  //   is refused for a missing item and for one without subitems.
  // Why it matters: Selections must follow their items through changes
  //   of the outline; assistive technology acts on the visible items.
  //
  // Given
  OutlineFixture fixture;
  widgets::OutlineListView& list = fixture.list();
  add_kits(list);
  list.set_selection_mode(widgets::ListViewType::multiple_selection);
  widgets::ListItem* interface = list.full_list_item_at(2);
  list.collapse(interface);
  const Message data;
  auto error_of = [&list, &data](std::int32_t index,
                                 accessibility::AccessibleAction action) {
    const std::expected<void, Error> result =
        list.perform_accessible_item_action(index, action, data);
    return std::string(
        result.has_value() ? "ok" : error_code_name(result.error().code));
  };

  // When
  list.select(list.index_of(list.full_list_item_at(6)));
  list.expand(interface);
  const std::string after_expand =
      text_of(list.item_at(list.current_selection()));
  list.collapse(interface);
  const std::string after_collapse =
      text_of(list.item_at(list.current_selection()));
  list.select(list.index_of(interface));
  list.key_down(std::string(1, keys::right_arrow));
  const bool expanded_by_key = interface->is_expanded();
  list.key_down(std::string(1, keys::down_arrow));
  const std::string after_down =
      text_of(list.item_at(list.current_selection()));
  list.key_down("ab");
  list.add_item(std::make_unique<widgets::StringItem>("New", 1, false), 3);
  const std::int32_t selection_after_new = list.current_selection();
  const std::vector<std::string> shown_after_new = visible(list);
  list.get_accessible_items(nullptr);
  const std::string click = error_of(0, accessibility::AccessibleAction::click);
  const std::string selected_by_click =
      text_of(list.item_at(list.current_selection()));
  const std::string missing =
      error_of(99, accessibility::AccessibleAction::expand);
  const std::string leaf =
      error_of(list.count_items() - 1, accessibility::AccessibleAction::expand);

  // Then
  EXPECT_EQ(after_expand, "Apps");
  EXPECT_EQ(after_collapse, "Apps");
  EXPECT_TRUE(expanded_by_key);
  EXPECT_EQ(after_down, "BView");
  EXPECT_EQ(selection_after_new, -1);
  EXPECT_EQ(shown_after_new,
            (std::vector<std::string>{"Kits", "Support", "Interface", "New",
                                      "Storage", "Apps"}));
  EXPECT_EQ(click, "ok");
  EXPECT_EQ(selected_by_click, "Kits");
  EXPECT_EQ(missing, "NotFound");
  EXPECT_EQ(leaf, "NotSupported");
}

}  // namespace
