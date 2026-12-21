/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a ColumnListView draws and refuses: scroll bars that follow rows
// and columns, row backgrounds, only what is in view, and changes, sizes,
// colors and requests of assistive technology it does not take.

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

TEST(ColumnListViewDrawingTest, ScrollBarsFollowRowsAndColumns) {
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

TEST(ColumnListViewDrawingTest, ASubclassDrawsTheBackgroundOfEachRow) {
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

TEST(ColumnListViewDrawingTest,
     TheRowBackgroundByDefaultFillsOnlyTheSelection) {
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

TEST(ColumnListViewDrawingTest, ChangesToRowsAndColumnsNotOfTheListAreRefused) {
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

TEST(ColumnListViewDrawingTest, AssistiveTechnologyIsRefusedWhatTheListLacks) {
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

TEST(ColumnListViewDrawingTest, OnlyWhatIsInViewIsDrawn) {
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

TEST(ColumnListViewDrawingTest, SizesThatAreNoNumbersChangeNothing) {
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

TEST(ColumnListViewDrawingTest, AColorOutsideTheEnumerationIsRefused) {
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
