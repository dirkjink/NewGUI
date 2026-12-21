/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "api/column_list_rows.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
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
using namespace ngui::test;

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
  text::TextSystem::set_default(&fixed);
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
  text::TextSystem::set_default(nullptr);
}

TEST(ColumnListViewTest, ScrollBarsFollowRowsAndColumns) {
  // What is tested: A list of 300 × 100 with a horizontal scroll bar and
  // the columns Name and Size of 200 pixels each, then ten rows; the
  // rows scrolled to 30, 20; then all rows but one removed.
  // Success criteria: The vertical bar ranges over the rows beyond the
  // view, the horizontal one over the columns and the latch area beyond
  // it; the titles scroll horizontally with the rows. When the rows fit
  // again, the vertical range is 0 and the rows are back at the top.
  // Why it matters: Rows and titles must stay aligned, and no row may
  // be out of reach.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Window window({0, 0, 400, 300}, "columns");
  auto& list = dynamic_cast<widgets::ColumnListView&>(
      *window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 100}, "list", follow_left_top, ViewFlags{})));
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 200.0F, 20.0F, 400.0F),
      0);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Size", 200.0F, 20.0F, 400.0F),
      1);
  for (int i = 0; i < 10; i++) {
    ASSERT_TRUE(list.add_row(make_row({"r" + std::to_string(i), "1"})));
  }
  View* rows = list.scroll_view();
  View* titles = list.find_view("titles");
  ASSERT_NE(titles, nullptr);

  // When
  const float vertical_max =
      rows->scroll_bar(layout::Orientation::vertical)->range().max;
  const float horizontal_max =
      rows->scroll_bar(layout::Orientation::horizontal)->range().max;
  const float rows_height = rows->bounds().height();
  const float rows_width = rows->bounds().width();
  rows->scroll_to({30, 20});
  const float titles_left = titles->bounds().x0;
  std::vector<widgets::Row*> all;
  for (std::int32_t i = 1; i < list.count_rows(); i++) {
    all.push_back(list.row_at(i));
  }
  const std::vector<std::unique_ptr<widgets::Row>> removed =
      list.remove_rows(all);
  const float vertical_after =
      rows->scroll_bar(layout::Orientation::vertical)->range().max;

  // Then
  EXPECT_EQ(vertical_max, (10 * row_height) - rows_height);
  EXPECT_EQ(horizontal_max, 15 + 400 - rows_width);
  EXPECT_EQ(titles_left, 30);
  EXPECT_EQ(removed.size(), 9U);
  EXPECT_EQ(vertical_after, 0);
  EXPECT_EQ(rows->bounds().y0, 0);
  text::TextSystem::set_default(nullptr);
}

// A column list that records each call of draw_row_background() as "name
// shown_index top bottom selected focused" into #calls; it fills the rows
// that are not selected and have an odd shown index with #stripe and
// leaves the others to ColumnListView.
class StripedList : public widgets::ColumnListView {
 public:
  static constexpr gfx::Color stripe{0, 1, 0, 1};

  StripedList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                follow_left_top, ViewFlag::navigable) {}

  void draw_row_background(View* view, look::DrawContext& context,
                           gfx::Rect frame, widgets::Row* row,
                           std::int32_t shown_index,
                           look::ControlStateFlags state) override {
    calls.push_back(std::format("{} {} {} {} {} {}", name_of(row), shown_index,
                                frame.y0, frame.y1,
                                state.has(look::ControlState::activated),
                                state.has(look::ControlState::focused)));
    frames.push_back(frame);
    if (shown_index % 2 == 1 && !state.has(look::ControlState::activated)) {
      context.canvas.fill_rect(frame, gfx::Paint{.color = stripe});
      return;
    }
    widgets::ColumnListView::draw_row_background(view, context, frame, row,
                                                 shown_index, state);
  }

  std::vector<std::string> calls;
  std::vector<gfx::Rect> frames;
};

// The rows of \a list recorded anew, as a dump.
std::string recorded_rows(widgets::ColumnListView& list) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  list.scroll_view()->invalidate();
  return gfx::dump_text(*list.scroll_view()->record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
}

// How often the dump \a dump fills \a rect with \a color.
int fills(const std::string& dump, const gfx::Rect& rect,
          const gfx::Color& color) {
  const std::string needle = std::format(
      "FillRect rect=[{} {} {} {}] color=({} {} {} {})", rect.x0, rect.y0,
      rect.x1, rect.y1, color.r, color.g, color.b, color.a);
  int count = 0;
  for (std::size_t at = dump.find(needle); at != std::string::npos;
       at = dump.find(needle, at + needle.size())) {
    count++;
  }
  return count;
}

TEST(ColumnListViewTest, ASubclassDrawsTheBackgroundOfEachRow) {
  // What is tested: A StripedList of 300 x 200 with the column "Name" and
  //   the rows "a" (expanded, with the subrow "a1"), "b" and "c", "b"
  //   selected, focused in an active window; its rows recorded.
  // Success criteria: draw_row_background() is called once for each shown
  //   row, from the top, with the shown index 0 to 3 (the subrow counted),
  //   the row's frame across the whole width of the rows, and
  //   ControlState::activated only for "b", Focused for all. The rows with
  //   an odd index, "a1" and "c", are filled with the stripe; "b" (also
  //   odd, but selected) with the selection color, red, through the default.
  // Why it matters: An application colors rows by their data or lets them
  //   alternate (CapitalBe's register: reconciled and alternating rows);
  //   the colors the list offers apply to all rows alike.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 300}, "striped");
  auto* list = dynamic_cast<StripedList*>(
      window.add_child(std::make_unique<StripedList>()));
  list->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  auto a = make_row({"a"});
  widgets::Row* a_row = a.get();
  ASSERT_TRUE(list->add_row(std::move(a)));
  ASSERT_TRUE(list->add_row(make_row({"a1"}), a_row));
  list->expand_or_collapse(a_row, true);
  auto b = make_row({"b"});
  widgets::Row* b_row = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  ASSERT_TRUE(list->add_row(make_row({"c"})));
  list->add_to_selection(b_row);
  const gfx::Color red{1, 0, 0, 1};
  list->set_color(widgets::ColumnListViewColor::selection, red);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  list->make_focus(true);

  // When
  const std::string dump = recorded_rows(*list);

  // Then
  const gfx::Rect bounds = list->scroll_view()->bounds();
  EXPECT_EQ(list->calls, (std::vector<std::string>{
                             "a 0 0 17 false true", "a1 1 17 34 false true",
                             "b 2 34 51 true true", "c 3 51 68 false true"}));
  ASSERT_EQ(list->frames.size(), 4U);
  EXPECT_EQ(list->frames[3], (gfx::Rect{bounds.x0, 51, bounds.x1, 68}));
  EXPECT_EQ(fills(dump, list->frames[1], StripedList::stripe), 1) << dump;
  EXPECT_EQ(fills(dump, list->frames[3], StripedList::stripe), 1) << dump;
  EXPECT_EQ(fills(dump, list->frames[2], red), 1) << dump;
  EXPECT_EQ(fills(dump, list->frames[0], StripedList::stripe), 0) << dump;
  EXPECT_EQ(fills(dump, list->frames[2], StripedList::stripe), 0) << dump;

  text::TextSystem::set_default(nullptr);
}

TEST(ColumnListViewTest, TheRowBackgroundByDefaultFillsOnlyTheSelection) {
  // What is tested: A ColumnListView of 300 x 200 with the column
  //   "Name" and the rows "a", "b" and "c", "b" selected, with the colors
  //   Selection red and non_focus_selection blue; its rows recorded without
  //   the focus, then focused in an active window.
  // Success criteria: Without the focus "b"'s row is filled blue, with it
  //   red, across the whole width of the rows; "a" and "c" are not filled
  //   with either.
  // Why it matters: draw_row_background() took over the drawing of the
  //   selection; a list that does not override it looks as before.
  //
  // Given
  test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 300}, "plain");
  auto* list = dynamic_cast<widgets::ColumnListView*>(
      window.add_child(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
          ViewFlag::navigable)));
  list->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
      0);
  ASSERT_TRUE(list->add_row(make_row({"a"})));
  auto b = make_row({"b"});
  widgets::Row* b_row = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  ASSERT_TRUE(list->add_row(make_row({"c"})));
  list->add_to_selection(b_row);
  const gfx::Color red{1, 0, 0, 1};
  const gfx::Color blue{0, 0, 1, 1};
  list->set_color(widgets::ColumnListViewColor::selection, red);
  list->set_color(widgets::ColumnListViewColor::non_focus_selection, blue);
  const gfx::Rect bounds = list->scroll_view()->bounds();
  const gfx::Rect a_rect{bounds.x0, 0, bounds.x1, row_height};
  const gfx::Rect b_rect{bounds.x0, row_height, bounds.x1, 2 * row_height};

  // When
  const std::string unfocused = recorded_rows(*list);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  list->make_focus(true);
  const std::string focused = recorded_rows(*list);

  // Then
  EXPECT_EQ(fills(unfocused, b_rect, blue), 1) << unfocused;
  EXPECT_EQ(fills(unfocused, b_rect, red), 0) << unfocused;
  EXPECT_EQ(fills(focused, b_rect, red), 1) << focused;
  EXPECT_EQ(fills(focused, b_rect, blue), 0) << focused;
  EXPECT_EQ(fills(focused, a_rect, red) + fills(focused, a_rect, blue), 0)
      << focused;

  text::TextSystem::set_default(nullptr);
}

TEST(ColumnListViewTest, ChangesToRowsAndColumnsNotOfTheListAreRefused) {
  // What is tested: A list with rows "r0" and "r1" (with a subrow "r1a")
  //   and another list with a row: adding nothing and a row below a row of
  //   the other list; add_rows() of three rows of which one is refused,
  //   of one row at -1, past the end and at the end, add_row() at -1 and
  //   past the end; row_at(), index_of(),
  //   count_rows(), find_parent(), update_row(), swap_rows() and
  //   remove_row() with rows of the other list, nothing or indices beyond;
  //   add_column() of nothing, at field -1 and of a column already in the
  //   list; move_column(), remove_column() and set_column_visible() of a
  //   column not in the list; column_at(-1); is_column_visible(9).
  // Success criteria: Every refused change returns false, nothing, -1 or 0
  //   and leaves the rows and columns as they were; add_rows() adds none of
  //   a batch with a refused row and refuses an index out of range, as
  //   add_row() does; at count_rows() it appends. A column in no list is
  //   shown or hidden by itself; one of the other list is left visible, as a
  //   row of the other list is left as it is.
  // Why it matters: Rows and columns belong to one list; a pointer from
  //   another list must not corrupt this one. A batch is all or nothing and
  //   an index out of range is refused, as by ListView (ADR-138; add_rows()
  //   skipped the refused row, and an index out of range appended).
  //
  // Given
  ListFixture fixture;
  ListFixture other_fixture;
  widgets::ColumnListView& list = fixture.list();
  widgets::ColumnListView& other = other_fixture.list();
  list.add_row(make_row({"r0"}));
  list.add_row(make_row({"r1"}));
  widgets::Row* r1 = list.row_at(1);
  list.add_row(make_row({"r1a"}), r1);
  other.add_row(make_row({"x"}));
  widgets::Row* foreign = other.row_at(0);
  widgets::Column foreign_column(50.0F, 10.0F, 100.0F,
                                 layout::HorizontalAlignment::left);
  auto in_other =
      std::make_unique<widgets::StringColumn>("Other", 50.0F, 10.0F, 100.0F);
  widgets::Column* other_column = in_other.get();
  other.add_column(std::move(in_other), 2);

  // When
  const bool added_nothing = list.add_row(nullptr);
  const bool added_below_foreign = list.add_row(make_row({"y"}), foreign);
  std::vector<std::unique_ptr<widgets::Row>> batch;
  batch.push_back(make_row({"b0"}));
  batch.push_back(nullptr);
  batch.push_back(make_row({"b1"}));
  const bool batch_added = list.add_rows(std::move(batch), 0);
  std::vector<std::unique_ptr<widgets::Row>> tail;
  tail.push_back(make_row({"t0"}));
  const bool tail_before = list.add_rows(std::move(tail), -1);
  tail.clear();
  tail.push_back(make_row({"t0"}));
  const bool tail_beyond = list.add_rows(std::move(tail), 9);
  tail.clear();
  tail.push_back(make_row({"t0"}));
  const bool tail_added = list.add_rows(std::move(tail), list.count_rows());
  const bool row_before = list.add_row(make_row({"z"}), -1);
  const bool row_past = list.add_row(make_row({"z"}), 9);
  const std::vector<std::string> after_batches = names(list);
  const bool row_beyond = list.row_at(9) == nullptr;
  const bool row_below_foreign = list.row_at(0, foreign) == nullptr;
  const std::int32_t index_of_foreign = list.index_of(foreign);
  const std::int32_t index_of_nothing = list.index_of(nullptr);
  const std::int32_t count_below_foreign = list.count_rows(foreign);
  widgets::Row* parent = nullptr;
  bool parent_visible = true;
  const bool found_parent =
      list.find_parent(list.row_at(0, r1), &parent, &parent_visible);
  const bool found_only =
      list.find_parent(list.row_at(0, r1), nullptr, nullptr);
  const bool top_has_parent = list.find_parent(r1, &parent, nullptr);
  list.update_row(nullptr);
  list.update_row(foreign);
  const bool swapped_foreign = list.swap_rows(0, 0, foreign, nullptr);
  const bool swapped_foreign_second = list.swap_rows(0, 0, nullptr, foreign);
  const bool swapped_beyond = list.swap_rows(0, 9);
  const bool swapped_negative = list.swap_rows(-1, 0);
  const bool removed_foreign = list.remove_row(foreign) == nullptr;
  const bool removed_nothing = list.remove_rows({nullptr, foreign}).empty();
  const std::int32_t columns_before = list.count_columns();
  list.add_column(nullptr, 0);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Bad", 50.0F, 10.0F, 100.0F), -1);
  list.move_column(&foreign_column, 0);
  const bool removed_column = list.remove_column(&foreign_column) == nullptr;
  list.set_column_visible(static_cast<widgets::Column*>(nullptr), false);
  list.set_column_visible(&foreign_column, false);
  list.set_column_visible(fixture.name(), true);
  const bool column_at_negative = list.column_at(-1) == nullptr;
  const bool visible_beyond = list.is_column_visible(9);
  list.set_column_visible(other_column, false);

  // Then
  EXPECT_FALSE(added_nothing);
  EXPECT_FALSE(added_below_foreign);
  EXPECT_FALSE(batch_added);
  EXPECT_FALSE(tail_before);
  EXPECT_FALSE(tail_beyond);
  EXPECT_TRUE(tail_added);
  EXPECT_FALSE(row_before);
  EXPECT_FALSE(row_past);
  EXPECT_EQ(after_batches, (std::vector<std::string>{"r0", "r1", "t0"}));
  EXPECT_TRUE(row_beyond);
  EXPECT_TRUE(row_below_foreign);
  EXPECT_EQ(index_of_foreign, -1);
  EXPECT_EQ(index_of_nothing, -1);
  EXPECT_EQ(count_below_foreign, 0);
  EXPECT_TRUE(found_parent);
  EXPECT_EQ(parent, r1);
  EXPECT_TRUE(parent_visible);
  EXPECT_TRUE(found_only);
  EXPECT_FALSE(top_has_parent);
  EXPECT_FALSE(swapped_foreign);
  EXPECT_FALSE(swapped_foreign_second);
  EXPECT_FALSE(swapped_beyond);
  EXPECT_FALSE(swapped_negative);
  EXPECT_TRUE(removed_foreign);
  EXPECT_TRUE(removed_nothing);
  EXPECT_EQ(list.count_columns(), columns_before);
  EXPECT_TRUE(removed_column);
  EXPECT_FALSE(foreign_column.is_visible());
  EXPECT_TRUE(column_at_negative);
  EXPECT_FALSE(visible_beyond);
  EXPECT_TRUE(other_column->is_visible());
  EXPECT_EQ(names(other), std::vector<std::string>{"x"});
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
  text::TextSystem::set_default(&text);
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
  text::TextSystem::set_default(nullptr);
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
  text::TextSystem::set_default(&text);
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
  text::TextSystem::set_default(nullptr);
}

TEST(ColumnListViewTest, AssistiveTechnologyIsRefusedWhatTheListLacks) {
  // What is tested: A list with the columns Name and Size and the rows "a"
  //   and "b" (with the subrow "b1"): the accessible info and items asked
  //   into nothing; item actions on index -1, on the titles' row, a focus
  //   on a header, a click on a header with sorting disabled, a row beyond
  //   the rows, expand on a row without subrows, increment on a row; then
  //   expand and collapse on "b", focus on "a".
  // Success criteria: Nothing is filled into nothing; each refused action
  //   fails with not_found or not_supported and changes nothing; expand
  //   and collapse show and hide the subrow; focus makes "a" the focus
  //   row.
  // Why it matters: Screen readers send actions by index from a tree they
  //   read earlier; stale or wrong ones must fail cleanly.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  list.add_row(make_row({"a", "1"}));
  list.add_row(make_row({"b", "2"}));
  list.add_row(make_row({"b1", "3"}), list.row_at(1));
  const Message data;
  // per row: the row and a cell per column
  constexpr std::int32_t per_row = 3;
  auto error_of = [&list, &data](std::int32_t index,
                                 accessibility::AccessibleAction action) {
    const std::expected<void, Error> result =
        list.perform_accessible_item_action(index, action, data);
    return std::string(
        result.has_value() ? "ok" : error_code_name(result.error().code));
  };

  // When
  list.get_accessible_info(nullptr);
  list.get_accessible_items(nullptr);
  const std::string negative =
      error_of(-1, accessibility::AccessibleAction::click);
  const std::string titles =
      error_of(0, accessibility::AccessibleAction::click);
  const std::string header_focus =
      error_of(1, accessibility::AccessibleAction::focus);
  list.set_sorting_enabled(false);
  const std::string header_unsorted =
      error_of(1, accessibility::AccessibleAction::click);
  const std::string beyond =
      error_of(per_row * 9, accessibility::AccessibleAction::click);
  const std::string leaf =
      error_of(per_row, accessibility::AccessibleAction::expand);
  const std::string increment =
      error_of(per_row, accessibility::AccessibleAction::increment);
  const std::string expand =
      error_of(2 * per_row, accessibility::AccessibleAction::expand);
  gfx::Rect subrow{0, 0, 0, 0};
  const bool subrow_shown =
      list.get_row_rect(list.row_at(0, list.row_at(1)), &subrow);
  const bool expanded = list.row_at(1)->is_expanded();
  const std::string collapse =
      error_of(2 * per_row, accessibility::AccessibleAction::collapse);
  const bool collapsed = !list.row_at(1)->is_expanded();
  const std::string focus =
      error_of(per_row, accessibility::AccessibleAction::focus);

  // Then
  EXPECT_EQ(negative, "NotFound");
  EXPECT_EQ(titles, "NotSupported");
  EXPECT_EQ(header_focus, "NotSupported");
  EXPECT_EQ(header_unsorted, "NotSupported");
  EXPECT_EQ(beyond, "NotFound");
  EXPECT_EQ(leaf, "NotSupported");
  EXPECT_EQ(increment, "NotSupported");
  EXPECT_EQ(expand, "ok");
  EXPECT_TRUE(subrow_shown);
  EXPECT_EQ(subrow.y0, 2 * row_height);
  EXPECT_TRUE(expanded);
  EXPECT_EQ(collapse, "ok");
  EXPECT_TRUE(collapsed);
  EXPECT_EQ(focus, "ok");
  EXPECT_EQ(name_of(list.focus_row()), "a");
  EXPECT_EQ(selected_names(list), "");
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

// The glyphs of \a text as the dump writes them with the fixed text
// system: each byte its own glyph, 7 pixels after the one before.
std::string glyphs_of(const std::string& text) {
  std::string run = "glyphs=";
  for (std::size_t i = 0; i < text.size(); i++) {
    run += std::format("{}{}@({} 0)", i == 0 ? "" : ",",
                       static_cast<unsigned char>(text[i]), 7 * i);
  }
  return run + "\n";
}

TEST(ColumnListViewTest, OnlyWhatIsInViewIsDrawn) {
  // What is tested: A list of 300 × 200 with the columns Name, Size and
  //   Kind (300 wide, title hidden), sorted by Name and then by Size, and 30
  //   rows, the first with a subrow: the titles drawn; the latch of the first
  //   row drawn, then drawn while pressed, and released; then the rows
  //   scrolled 130 pixels right and 25 down and rows and titles drawn
  //   again.
  // Success criteria: The titles show Name and Size but not Kind. The
  //   pressed latch is drawn differently and the release expands the row.
  //   Scrolled, neither the title Name nor the fields of Name are drawn,
  //   as they lie left of the view, while the fields of Size are; the
  //   first row, above the view, is left out.
  // Why it matters: A table draws only its visible part, so that long
  //   and wide tables stay fast.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  auto kind =
      std::make_unique<widgets::StringColumn>("Kind", 300.0F, 20.0F, 400.0F);
  kind->set_show_heading(false);
  list.add_column(std::move(kind), 2);
  for (int i = 0; i < 30; i++) {
    list.add_row(make_row({std::format("r{:02}", i), std::format("s{:02}", i),
                           std::format("k{:02}", i)}));
  }
  list.add_row(make_row({"sub", "s", "k"}), list.row_at(0));
  list.set_sort_column(fixture.name(), false, true);
  list.set_sort_column(fixture.size(), true, true);
  View* titles = list.child_at(1);
  View* rows = list.scroll_view();
  auto* vertical = dynamic_cast<widgets::ScrollBar*>(list.child_at(2));
  auto* horizontal = dynamic_cast<widgets::ScrollBar*>(list.child_at(3));
  ASSERT_NE(vertical, nullptr);
  ASSERT_NE(horizontal, nullptr);
  const gfx::Point latch = {7, row_height / 2};

  // When
  const std::string titles_drawn = recorded(*titles);
  const std::string latch_closed = recorded(*rows);
  rows->mouse_down(latch);
  const std::string latch_pressed = recorded(*rows);
  rows->mouse_up(latch);
  const bool expanded = list.row_at(0)->is_expanded();
  horizontal->set_value(130);
  vertical->set_value(25);
  const std::string scrolled_rows = recorded(*rows);
  const std::string scrolled_titles = recorded(*titles);

  // Then
  EXPECT_NE(titles_drawn.find(glyphs_of("Name")), std::string::npos);
  EXPECT_NE(titles_drawn.find(glyphs_of("Size")), std::string::npos);
  EXPECT_EQ(titles_drawn.find(glyphs_of("Kind")), std::string::npos);
  EXPECT_NE(latch_pressed, latch_closed);
  EXPECT_TRUE(expanded);
  EXPECT_EQ(scrolled_titles.find(glyphs_of("Name")), std::string::npos);
  EXPECT_NE(scrolled_titles.find(glyphs_of("Size")), std::string::npos);
  EXPECT_EQ(scrolled_rows.find(glyphs_of("r02")), std::string::npos);
  EXPECT_NE(scrolled_rows.find(glyphs_of("s02")), std::string::npos);
  EXPECT_EQ(scrolled_rows.find(glyphs_of("s00")), std::string::npos);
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

TEST(ColumnListViewTest, SizesThatAreNoNumbersChangeNothing) {
  // What is tested: A row and columns made with NaN sizes; in a list with
  //   the columns Name (100) and Size (60): set_width() and
  //   set_latch_width() with NaN and with infinity, and a state loaded
  //   whose width for Name is NaN.
  // Success criteria: In a constructor NaN counts as 0, like a negative
  //   size: the row is 0 high, the column 0 wide between 0 and 0, and a
  //   column with a NaN width starts at its minimum. The setters and the
  //   loaded state keep the old width (100) and latch width (15).
  // Why it matters: NaN keeps the old value (ADR-138). It passed the
  //   clamps, which are comparisons, and was stored: a column or a latch
  //   area of NaN pixels places every field after it nowhere.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  Message state;
  (void)state.add_int32("columnID", 0);
  (void)state.add_float("columnWidth", nan);
  (void)state.add_bool("columnVisible", true);

  // When
  const widgets::Row row(nan);
  const widgets::StringColumn nowhere("Nowhere", nan, nan, nan);
  const widgets::StringColumn bounded("Bounded", nan, 20.0F, 400.0F);
  fixture.name()->set_width(nan);
  fixture.name()->set_width(infinity);
  const float width_after_setter = fixture.name()->width();
  list.set_latch_width(nan);
  list.set_latch_width(infinity);
  list.load_state(state);

  // Then
  EXPECT_EQ(row.height(), 0);
  EXPECT_EQ(nowhere.width(), 0);
  EXPECT_EQ(nowhere.min_width(), 0);
  EXPECT_EQ(nowhere.max_width(), 0);
  EXPECT_EQ(bounded.width(), 20);
  EXPECT_EQ(width_after_setter, 100);
  EXPECT_EQ(list.latch_width(), 15);
  EXPECT_EQ(fixture.name()->width(), 100);
}

TEST(ColumnListViewTest, AColorOutsideTheEnumerationIsRefused) {
  // What is tested: set_color() and color() of a list with a
  //   ColumnListViewColor made by a cast from a value past the last
  //   enumerator.
  // Success criteria: In a release build neither throws, set_color() sets
  //   no color and color() gives transparent black; in a debug build both
  //   assert.
  // Why it matters: .at() threw std::out_of_range across the API, against
  //   N2.2. A programming error asserts and is ignored (ADR-138).
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  const gfx::Color red{1, 0, 0, 1};
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto beyond = static_cast<widgets::ColumnListViewColor>(
      widgets::column_list_view_color_count + 3);

  // When / Then
#ifdef NDEBUG
  const gfx::Color text = list.color(widgets::ColumnListViewColor::text);
  EXPECT_NO_THROW({
    list.set_color(beyond, red);
    EXPECT_EQ(list.color(beyond), (gfx::Color{0, 0, 0, 0}));
  });
  EXPECT_EQ(list.color(widgets::ColumnListViewColor::text), text);
#else
  EXPECT_DEATH(list.set_color(beyond, red), "unknown color");
  EXPECT_DEATH((void)list.color(beyond), "unknown color");
#endif
}

}  // namespace
