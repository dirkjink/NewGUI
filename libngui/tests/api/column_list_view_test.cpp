/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "api/column_list_rows.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using namespace ngui::test::column_list_view;

TEST(ColumnListViewTest, RowsFormATreeBelowTheColumns) {
  // What is tested: With the fixed text system: a list with the columns
  // Name (100 pixels) and Size (60), the rows a (with the subrows a1 and
  // a2) and b; a expanded; the Size column moved first, then to 9 and to
  // -1, and hidden, Name taken out; a taken out, c added and swapped with b, a1
  // moved below b; then the list cleared. Success criteria: Rows are 17 pixels
  // high and lie one below the other from 0, subrows only while their parent is
  // expanded; row_at(), index_of() and find_parent() find them in the tree and
  // by y. The latch area takes the first 15 pixels; the first visible column of
  // a subrow starts 15 pixels further in; column_at() finds the visible columns
  // by x; a move to a place out of range is ignored (it was clamped; ADR-138).
  // A removed row comes back with its subrows; a row cannot be swapped below
  // itself.
  // Why it matters: Every drawing, click and key goes through this
  // geometry of rows and columns.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  ASSERT_TRUE(list.add_row(make_row({"a", "10"})));
  widgets::Row* a = list.row_at(0);
  ASSERT_TRUE(list.add_row(make_row({"a1", "1"}), a));
  ASSERT_TRUE(list.add_row(make_row({"a2", "2"}), a));
  ASSERT_TRUE(list.add_row(make_row({"b", "20"})));
  widgets::Row* a1 = list.row_at(0, a);
  widgets::Row* a2 = list.row_at(1, a);
  widgets::Row* b = list.row_at(1);

  // When
  gfx::Rect collapsed_b{};
  const bool collapsed_a1_shown = list.get_row_rect(a1, nullptr);
  (void)list.get_row_rect(b, &collapsed_b);
  list.expand_or_collapse(a, true);
  gfx::Rect expanded_a1{};
  gfx::Rect expanded_b{};
  (void)list.get_row_rect(a1, &expanded_a1);
  (void)list.get_row_rect(b, &expanded_b);
  widgets::Row* parent = nullptr;
  bool parent_visible = false;
  const bool has_parent = list.find_parent(a2, &parent, &parent_visible);
  const bool top_has_parent = list.find_parent(b, nullptr, nullptr);
  widgets::Row* at_y = list.row_at(gfx::Point{5, (2 * row_height) + 1});
  widgets::Row* below_rows = list.row_at(gfx::Point{5, 4 * row_height});
  const std::int32_t index_of_a2 = list.index_of(a2);
  const std::int32_t subrows_of_a = list.count_rows(a);
  const gfx::Rect a1_name = list.get_field_rect(a1, fixture.name());
  const gfx::Rect a1_size = list.get_field_rect(a1, fixture.size());
  widgets::Column* at_latch = list.column_at(gfx::Point{10, 0});
  widgets::Column* at_size = list.column_at(gfx::Point{120, 0});
  list.move_column(fixture.size(), 0);
  const gfx::Rect moved_a1_size = list.get_field_rect(a1, fixture.size());
  list.move_column(fixture.size(), 9);
  list.move_column(fixture.size(), -1);
  widgets::Column* first_after_beyond = list.column_at(0);
  list.set_column_visible(fixture.size(), false);
  widgets::Column* after_hiding = list.column_at(gfx::Point{20, 0});
  std::unique_ptr<widgets::Column> removed_column =
      list.remove_column(fixture.name());
  std::unique_ptr<widgets::Row> removed_a = list.remove_row(a);
  ASSERT_TRUE(list.add_row(make_row({"c", "30"})));
  const bool swapped = list.swap_rows(0, 1);
  const std::vector<std::string> after_swap = names(list);
  ASSERT_TRUE(list.add_row(std::move(removed_a), 0));
  widgets::Row* again = list.row_at(0);
  const std::int32_t subrows_again = list.count_rows(again);
  const bool swapped_below_itself = list.swap_rows(0, 0, nullptr, again);
  const bool moved_subrow = list.swap_rows(1, 0, nullptr, again);
  const std::vector<std::string> after_subrow_swap = names(list, again);
  const std::string again_name = name_of(again);
  list.make_empty();

  // Then
  EXPECT_FALSE(collapsed_a1_shown);
  EXPECT_EQ(collapsed_b.y0, row_height);
  EXPECT_EQ(collapsed_b.y1, 2 * row_height);
  EXPECT_EQ(expanded_a1.y0, row_height);
  EXPECT_EQ(expanded_b.y0, 3 * row_height);
  EXPECT_EQ(at_y, a2);
  EXPECT_EQ(below_rows, nullptr);
  EXPECT_EQ(index_of_a2, 1);
  EXPECT_EQ(subrows_of_a, 2);
  EXPECT_TRUE(has_parent);
  EXPECT_EQ(parent, a);
  EXPECT_TRUE(parent_visible);
  EXPECT_FALSE(top_has_parent);
  EXPECT_EQ(a1_name, (gfx::Rect{30, row_height, 115, 2 * row_height}));
  EXPECT_EQ(a1_size, (gfx::Rect{115, row_height, 175, 2 * row_height}));
  EXPECT_EQ(at_latch, nullptr);
  EXPECT_EQ(at_size, fixture.size());
  EXPECT_EQ(moved_a1_size, (gfx::Rect{30, row_height, 75, 2 * row_height}));
  EXPECT_EQ(first_after_beyond, fixture.size());
  EXPECT_EQ(after_hiding, fixture.name());
  ASSERT_NE(removed_column, nullptr);
  EXPECT_EQ(removed_column->logical_field_num(), 0);
  EXPECT_EQ(list.count_columns(), 1);
  EXPECT_TRUE(swapped);
  EXPECT_EQ(after_swap, (std::vector<std::string>{"c", "b"}));
  EXPECT_EQ(again_name, "a");
  EXPECT_EQ(subrows_again, 2);
  EXPECT_FALSE(swapped_below_itself);
  EXPECT_TRUE(moved_subrow);
  EXPECT_EQ(after_subrow_swap, (std::vector<std::string>{"c", "a2"}));
  EXPECT_EQ(list.count_rows(), 0);
}

TEST(ColumnListViewTest, RowsSortByTheSortColumns) {
  // What is tested: Rows b/2, A/3, c/1 and a/1 (Name/Size), b with the
  // subrows z and y; sorted by Name ascending, then by Size descending
  // alone, then by Name as a second column; d/2 and e (without a size)
  // added, a's name changed to f; then the sort columns cleared, g
  // appended and h inserted at 0 with sorting disabled.
  // Success criteria: Names sort without regard to case, then by bytes
  // (A before a); subrows are sorted too. A single sort column replaces
  // the others and sorting is stable; a second one decides between
  // equal rows. Added rows are sorted in, a row without the field sorts
  // last; update_row() sorts a changed row anew. Without sort columns the
  // order stays and rows go where they are put.
  // Why it matters: A click on a title must order the rows the way the
  // user expects, and keep them in order as rows come and change.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  auto rows = std::to_array<const std::pair<const char*, const char*>>(
      {{"b", "2"}, {"A", "3"}, {"c", "1"}, {"a", "1"}});
  for (const auto& [name, size] : rows) {
    ASSERT_TRUE(list.add_row(make_row({name, size})));
  }
  widgets::Row* b = list.row_at(0);
  ASSERT_TRUE(list.add_row(make_row({"z", "0"}), b));
  ASSERT_TRUE(list.add_row(make_row({"y", "0"}), b));

  // When
  list.set_sort_column(fixture.name(), false, true);
  const std::vector<std::string> by_name = names(list);
  const std::vector<std::string> subrows = names(list, b);
  list.set_sort_column(fixture.size(), false, false);
  const std::vector<std::string> by_size = names(list);
  list.set_sort_column(fixture.name(), true, true);
  const std::vector<std::string> by_size_and_name = names(list);
  ASSERT_TRUE(list.add_row(make_row({"d", "2"}), 0));
  ASSERT_TRUE(list.add_row(make_row({"e"})));
  const std::vector<std::string> after_adding = names(list);
  widgets::Row* a = list.row_at(3);
  (void)a->set_field(std::make_unique<widgets::StringField>("f"), 0);
  list.update_row(a);
  const std::vector<std::string> after_update = names(list);
  const std::int32_t sort_columns = list.count_sort_columns();
  const bool size_ascending =
      ngui::widgets::ColumnListView::is_sort_ascending(list.sort_column_at(0));
  list.clear_sort_columns();
  ASSERT_TRUE(list.add_row(make_row({"g", "9"})));
  list.set_sorting_enabled(false);
  ASSERT_TRUE(list.add_row(make_row({"h", "9"}), 0));

  // Then
  EXPECT_EQ(by_name, (std::vector<std::string>{"A", "a", "b", "c"}));
  EXPECT_EQ(subrows, (std::vector<std::string>{"y", "z"}));
  EXPECT_EQ(by_size, (std::vector<std::string>{"A", "b", "a", "c"}));
  EXPECT_EQ(by_size_and_name, (std::vector<std::string>{"A", "b", "a", "c"}));
  EXPECT_EQ(after_adding,
            (std::vector<std::string>{"A", "b", "d", "a", "c", "e"}));
  EXPECT_EQ(after_update,
            (std::vector<std::string>{"A", "b", "d", "c", "f", "e"}));
  EXPECT_EQ(sort_columns, 2);
  EXPECT_FALSE(size_ascending);
  EXPECT_EQ(names(list),
            (std::vector<std::string>{"h", "A", "b", "d", "c", "f", "e", "g"}));
}

// A ColumnListView whose selection_changed() records "hook" without
// calling the base, and which records "message" for the selection message.
class SilentHookList : public widgets::ColumnListView {
 public:
  SilentHookList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                follow_left_top, ViewFlags{}) {}

  void selection_changed() override { events.emplace_back("hook"); }

  std::expected<void, Error> invoke(const Message* message) override {
    if (message != nullptr && message == selection_message()) {
      events.emplace_back("message");
    }
    return {};
  }

  std::vector<std::string> events;
};

TEST(ColumnListViewTest, TheSelectionMessageFollowsTheHook) {
  // What is tested: A list with a selection message and rows a and b whose
  //   selection_changed() does not call the base: a added to the
  //   selection, then deselected.
  // Success criteria: Each change calls the hook, then sends the message:
  //   hook, message, hook, message.
  // Why it matters: The hook sent the message, so an override that did not
  //   call the base dropped it; in ListView the hook is a hook only
  //   (ADR-140).
  //
  // Given
  SilentHookList list;
  list.set_selection_message(std::make_unique<Message>(1));
  ASSERT_TRUE(list.add_row(make_row({"a"})));
  ASSERT_TRUE(list.add_row(make_row({"b"})));

  // When
  list.add_to_selection(list.row_at(0));
  list.deselect(list.row_at(0));

  // Then
  EXPECT_EQ(list.events,
            (std::vector<std::string>{"hook", "message", "hook", "message"}));
}

TEST(ColumnListViewTest, OnlyVisibleRowsAreSelected) {
  // What is tested: A multiple selection list of the rows r0 to r3, r1
  // with the subrow r1a (expanded): r0, r1a and r3 added to the
  // selection and r3 again; r1 collapsed; r3 deselected; the selection
  // mode set to single, then r2 added; r2 made the focus row and
  // removed; r1a added to the selection while hidden; the list cleared.
  // Success criteria: next_selected() goes through the selection in
  // the order of the rows; each real change calls selection_changed()
  // once, selecting a selected row does not. Collapsing deselects the
  // subrow; a single selection keeps the first row and replaces it; a
  // removed row is deselected and the focus moves to the row now in its
  // place; a hidden row cannot be selected; clearing deselects.
  // Why it matters: The selection is what the application acts on; it
  // must never contain rows the user cannot see.
  //
  // Given
  test::FixedTextSystem fixed;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&fixed);
  Window window({0, 0, 400, 300}, "columns");
  auto& list = dynamic_cast<CountingList&>(
      *window.add_child(std::make_unique<CountingList>()));
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  for (const char* name : {"r0", "r1", "r2", "r3"}) {
    ASSERT_TRUE(list.add_row(make_row({name})));
  }
  widgets::Row* r1 = list.row_at(1);
  ASSERT_TRUE(list.add_row(make_row({"r1a"}), r1));
  widgets::Row* r1a = list.row_at(0, r1);
  list.expand_or_collapse(r1, true);

  // When
  list.add_to_selection(list.row_at(0));
  list.add_to_selection(list.row_at(3));
  list.add_to_selection(r1a);
  list.add_to_selection(list.row_at(3));
  const std::string selected = selected_names(list);
  const int changes_after_selecting = list.changes();
  list.expand_or_collapse(r1, false);
  const std::string after_collapse = selected_names(list);
  list.deselect(list.row_at(3));
  list.set_selection_mode(widgets::ListViewType::single_selection);
  const std::string single = selected_names(list);
  list.add_to_selection(list.row_at(2));
  const std::string replaced = selected_names(list);
  list.set_focus_row(list.row_at(2));
  std::unique_ptr<widgets::Row> removed = list.remove_row(list.row_at(2));
  const std::string after_remove = selected_names(list);
  const std::string focus_after_remove = name_of(list.focus_row());
  list.add_to_selection(r1a);
  const std::string hidden = selected_names(list);
  list.add_to_selection(list.row_at(0));
  const int changes_before_clear = list.changes();
  list.make_empty();

  // Then
  EXPECT_EQ(selected, "r0,r1a,r3");
  EXPECT_EQ(changes_after_selecting, 3);
  EXPECT_EQ(after_collapse, "r0,r3");
  EXPECT_EQ(single, "r0");
  EXPECT_EQ(replaced, "r2");
  ASSERT_NE(removed, nullptr);
  EXPECT_FALSE(removed->is_selected());
  EXPECT_EQ(after_remove, "");
  EXPECT_EQ(focus_after_remove, "r3");
  EXPECT_EQ(hidden, "");
  EXPECT_EQ(changes_before_clear, 8);
  EXPECT_EQ(list.changes(), 9);
  EXPECT_EQ(list.next_selected(), nullptr);
  EXPECT_EQ(list.focus_row(), nullptr);
}

TEST(ColumnListViewTest, OnlyRealSelectionChangesAreReported) {
  // What is tested: A multiple selection list of r0 to r3, r1 with the
  //   subrow r1a (collapsed): r0 and r2 selected, then the list made single
  //   selection; r3 and a row of another list deselected though not
  //   selected, r0 added again; r0 made the focus row and selected again;
  //   the selection after the hidden r1a; a row "x" with the subrow "x1"
  //   taken out, expanded and added again; r1a scrolled to; r0 swapped into r1;
  //   r2 removed with remove_rows().
  // Success criteria: Going to single selection keeps the first selected
  //   row alone and reports it; deselecting an unselected row, adding a
  //   selected one and selecting the only selected row again report
  //   nothing; after a hidden row there is no selection; a row expanded
  //   outside the list shows its subrow when added; swapping the
  //   selected row under a collapsed row deselects it and reports it, and
  //   so does removing a selected row.
  // Why it matters: Applications update details panes on each report; a
  //   report without a change or a change without one leaves them wrong.
  //
  // Given
  const test::FixedTextSystem text;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&text);
  CountingList list;
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  for (const char* name : {"r0", "r1", "r2", "r3"}) {
    list.add_row(make_row({name}));
  }
  list.add_row(make_row({"r1a"}), list.row_at(1));
  widgets::Row* r1a = list.row_at(0, list.row_at(1));
  CountingList other;
  other.add_row(make_row({"x"}));
  list.set_selection_mode(widgets::ListViewType::multiple_selection);
  list.add_to_selection(list.row_at(0));
  list.add_to_selection(list.row_at(2));

  // When
  list.set_selection_mode(widgets::ListViewType::single_selection);
  const std::string single = selected_names(list);
  const int after_single = list.changes();
  list.set_selection_mode(widgets::ListViewType::single_selection);
  list.deselect(list.row_at(3));
  list.deselect(other.row_at(0));
  list.add_to_selection(list.row_at(0));
  list.set_focus_row(list.row_at(0), true);
  const int after_repeats = list.changes();
  const bool none_after_hidden = list.next_selected(r1a) == nullptr;
  list.add_row(make_row({"x"}));
  widgets::Row* x = list.row_at(4);
  list.add_row(make_row({"x1"}), x);
  std::unique_ptr<widgets::Row> loose = list.remove_row(x);
  list.expand_or_collapse(x, true);
  list.add_row(std::move(loose));
  gfx::Rect x1_rect{0, 0, 0, 0};
  const bool x1_shown = list.get_row_rect(list.row_at(0, x), &x1_rect);
  (void)list.remove_row(x);
  list.scroll_to(r1a);
  const bool swapped = list.swap_rows(0, 0, nullptr, list.row_at(1));
  const std::string after_swap = selected_names(list);
  const std::vector<std::string> swapped_names = names(list);
  const int after_swap_changes = list.changes();
  list.add_to_selection(list.row_at(1));
  const int before_remove = list.changes();
  const std::vector<std::unique_ptr<widgets::Row>> removed =
      list.remove_rows({list.row_at(1)});

  // Then
  EXPECT_EQ(single, "r0");
  EXPECT_EQ(after_single, 3);
  EXPECT_EQ(after_repeats, 3);
  EXPECT_TRUE(none_after_hidden);
  EXPECT_TRUE(x1_shown);
  EXPECT_TRUE(swapped);
  EXPECT_EQ(swapped_names, (std::vector<std::string>{"r1a", "r1", "r2", "r3"}));
  EXPECT_EQ(after_swap, "");
  EXPECT_EQ(after_swap_changes, 4);
  EXPECT_EQ(removed.size(), 1U);
  EXPECT_EQ(list.changes(), before_remove + 1);
  EXPECT_EQ(names(list), (std::vector<std::string>{"r1a", "r2", "r3"}));
}

TEST(ColumnListViewTest, AListLeavesTheRowsOfAnotherListAlone) {
  // What is tested: expand_or_collapse() of one list, called with a row of
  //   another list that has a collapsed subrow.
  // Success criteria: The row stays collapsed, and its subrow stays hidden
  //   in its own list.
  // Why it matters: The list changed the row's state without updating the
  //   other list, whose drawn rows then no longer matched its rows.
  //
  // Given
  const test::FixedTextSystem text;
  const ngui::test::ScopedDefault<text::TextSystem> scoped_text(&text);
  CountingList list;
  CountingList other;
  for (CountingList* each : {&list, &other}) {
    each->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
  }
  ASSERT_TRUE(other.add_row(make_row({"b"})));
  widgets::Row* b = other.row_at(0);
  ASSERT_TRUE(other.add_row(make_row({"b1"}), b));

  // When
  list.expand_or_collapse(b, true);

  // Then
  gfx::Rect b1_rect{0, 0, 0, 0};
  EXPECT_FALSE(b->is_expanded());
  EXPECT_FALSE(other.get_row_rect(other.row_at(0, b), &b1_rect));
}

TEST(ColumnListViewTest, SortingFocusAndTitlesHandleTheEdgeCases) {
  // What is tested: A list with the column Name: a field set at -1 and read
  //   at -1, a loose row's field 0 set twice and emptied; the rows "b", one
  //   with an integer field, "a" and two without a field, sorted by Name; the
  //   title view pressed and released on Name with sorting enabled and
  //   disabled; a point above the rows; the text position with all columns
  //   hidden; a list with a fancy border against one with a plain border; then,
  //   in a list of one focus row, the row removed and Up pressed.
  // Success criteria: A field at -1 is not set or found; each set_field()
  //   gives back the field it replaces (ADR-138; Haiku deleted it). Rows whose
  //   field the sort column does not take sort last, as do rows without it, in
  //   their order. A click on the title turns the order around, but not with
  //   sorting disabled. Above the rows there is no row; without a visible
  //   column there is no text position. A fancy border is one pixel wider on
  //   each side than a plain one. Removing the only row leaves no focus row,
  //   and Up on an empty list does nothing.
  // Why it matters: Real data has gaps and odd values, and lists change
  //   under the user's hands.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  (void)list.remove_column(fixture.size());
  auto mixed = std::make_unique<widgets::Row>();
  (void)mixed->set_field(std::make_unique<widgets::IntegerField>(5), 0);
  list.add_row(make_row({"b"}));
  list.add_row(std::move(mixed));
  list.add_row(make_row({"a"}));
  list.add_row(std::make_unique<widgets::Row>());
  list.add_row(std::make_unique<widgets::Row>());
  widgets::Row loose;
  View* titles = list.child_at(1);
  const gfx::Point on_name = {50, titles_height / 2};
  Window window({0, 0, 400, 300}, "borders");
  auto* fancy = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 200, 200}, "fancy", follow_left_top, ViewFlags{},
          BorderStyle::fancy)));
  auto* plain = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 200, 200}, "plain", follow_left_top, ViewFlags{},
          BorderStyle::plain)));
  ASSERT_NE(fancy, nullptr);
  ASSERT_NE(plain, nullptr);

  // When
  (void)loose.set_field(std::make_unique<widgets::StringField>("x"), -1);
  const widgets::Row& const_loose = loose;
  const bool none_at_negative = loose.get_field(-1) == nullptr &&
                                const_loose.get_field(-1) == nullptr &&
                                loose.count_fields() == 0;
  const bool nothing_at_first =
      loose.set_field(std::make_unique<widgets::StringField>("y"), 0) ==
      nullptr;
  const std::unique_ptr<widgets::Field> old_field =
      loose.set_field(std::make_unique<widgets::StringField>("z"), 0);
  const std::unique_ptr<widgets::Field> emptied = loose.set_field(nullptr, 0);
  list.set_sort_column(fixture.name(), false, true);
  const std::vector<std::string> ascending = names(list);
  titles->mouse_down(on_name);
  titles->mouse_up(on_name);
  const std::vector<std::string> descending = names(list);
  list.set_sorting_enabled(false);
  titles->mouse_down(on_name);
  titles->mouse_up(on_name);
  const bool still_descending =
      !widgets::ColumnListView::is_sort_ascending(fixture.name());
  const bool none_above = list.row_at(gfx::Point{20, -5}) == nullptr;
  list.set_column_visible(fixture.name(), false);
  const gfx::Point no_position = list.suggest_text_position(list.row_at(0));
  const gfx::Size fancy_min = fancy->min_size();
  const gfx::Size plain_min = plain->min_size();
  fancy->add_row(make_row({"only"}));
  fancy->set_focus_row(0);
  (void)fancy->remove_row(fancy->row_at(0));
  const bool no_focus = fancy->focus_row() == nullptr;
  fancy->key_down(std::string(1, keys::up_arrow));

  // Then
  EXPECT_TRUE(none_at_negative);
  EXPECT_TRUE(nothing_at_first);
  ASSERT_NE(old_field, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringField&>(*old_field).string(), "y");
  ASSERT_NE(emptied, nullptr);
  EXPECT_EQ(dynamic_cast<widgets::StringField&>(*emptied).string(), "z");
  EXPECT_EQ(ascending, (std::vector<std::string>{"a", "b", "?", "?", "?"}));
  EXPECT_EQ(descending, (std::vector<std::string>{"b", "a", "?", "?", "?"}));
  EXPECT_TRUE(still_descending);
  EXPECT_TRUE(none_above);
  EXPECT_EQ(no_position, (gfx::Point{0, 0}));
  EXPECT_EQ(fancy_min.w - plain_min.w, 2);
  EXPECT_EQ(fancy_min.h - plain_min.h, 2);
  EXPECT_TRUE(no_focus);
  EXPECT_EQ(fancy->focus_row(), nullptr);
}

TEST(ColumnListViewTest, ADeepTreeOfRowsIsTakenApartLevelByLevel) {
  // What is tested: A list with a chain of 100,000 collapsed rows, each the
  //   only subrow of the one before: the top row removed and destroyed; a
  //   second chain of that depth emptied with make_empty(); a third one
  //   left to the list's destructor.
  // Success criteria: All three finish, and the list is empty after the
  //   first two.
  // Why it matters: The depth of the tree is not limited. Destroying a row
  //   destroyed its subrows by recursion, one level of the stack per level
  //   of the tree, while every walk of the tree avoids just that.
  //
  // Given
  constexpr std::int32_t depth = 100000;
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  const auto add_chain = [&list] {
    widgets::Row* parent = nullptr;
    for (std::int32_t level = 0; level < depth; level++) {
      auto row = std::make_unique<widgets::Row>();
      widgets::Row* added = row.get();
      list.add_row(std::move(row), parent);
      parent = added;
    }
  };

  // When
  add_chain();
  std::unique_ptr<widgets::Row> removed = list.remove_row(list.row_at(0));
  const bool whole = removed != nullptr && removed->has_latch();
  removed.reset();
  const std::int32_t after_removal = list.count_rows();
  add_chain();
  list.make_empty();
  const std::int32_t after_emptying = list.count_rows();
  add_chain();

  // Then
  EXPECT_TRUE(whole);
  EXPECT_EQ(after_removal, 0);
  EXPECT_EQ(after_emptying, 0);
  EXPECT_EQ(list.count_rows(), 1);
}

// A column that orders its rows by the first letter and gives the least int
// for "less", as compare_fields() may.
class LeastIntColumn : public widgets::StringColumn {
 public:
  LeastIntColumn() : StringColumn("Name", 100.0F, 20.0F, 400.0F) {}

  int compare_fields(const widgets::Field* field1,
                     const widgets::Field* field2) override {
    const int order = StringColumn::compare_fields(field1, field2);
    return order < 0 ? std::numeric_limits<int>::min() : order;
  }
};

TEST(ColumnListViewTest, AColumnMayGiveTheLeastIntForLess) {
  // What is tested: The rows b, a and c sorted descending and ascending by a
  // column whose compare_fields() gives the least int for "less".
  // Success criteria: c b a, then a b c.
  // Why it matters: The hook may return any negative number; the descending
  // order negated it, which overflows for the least int and left the rows
  // unsorted (defect analysis 2026-12-21T19-10-20, finding 11).
  //
  // Given
  widgets::ColumnListView list("list", {});
  list.add_column(std::make_unique<LeastIntColumn>(), 0);
  for (const char* name : {"b", "a", "c"}) {
    ASSERT_TRUE(list.add_row(make_row({name})));
  }

  // When
  list.set_sort_column(list.column_at(0), false, false);
  const std::vector<std::string> descending = names(list);
  list.set_sort_column(list.column_at(0), false, true);
  const std::vector<std::string> ascending = names(list);

  // Then
  EXPECT_EQ(descending, (std::vector<std::string>{"c", "b", "a"}));
  EXPECT_EQ(ascending, (std::vector<std::string>{"a", "b", "c"}));
}

}  // namespace
