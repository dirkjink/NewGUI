/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The columns of a ColumnListView: their titles, the menu of columns,
// the state that keeps their arrangement, the defaults of the base column
// and the settings of the list.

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

// A running window with a list at 0, 0 of 300 × 200 (no border, no
// horizontal scroll bar) with the columns Name (100 pixels), Size (60) and
// Kind (80), each at least 20 wide, and the rows b/10/x and a/1/y. msg_ask is
// answered with each column as "name width" (or "name hidden") in order,
// the number of sort columns, the number of popups and the selected rows;
// msg_flags sets the column flags, msg_move_first_last moves the first column
// behind the others.
class TitleWindow : public Window {
 public:
  TitleWindow() : Window({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", follow_left_top, ViewFlag::navigable,
        BorderStyle::none, false);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Size", 60.0F, 20.0F, 400.0F),
        1);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Kind", 80.0F, 20.0F, 400.0F),
        2);
    list->add_row(make_row({"b", "10", "x"}));
    list->add_row(make_row({"a", "1", "y"}));
    list_ = dynamic_cast<widgets::ColumnListView*>(add_child(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_flags) {
      list_->set_column_flags(widgets::ColumnFlags::from_raw(
          static_cast<std::uint32_t>(message->get_int32("flags", 0))));
      return;
    }
    if (message->what == msg_move_first_last) {
      list_->move_column(list_->column_at(0), list_->count_columns() - 1);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (std::int32_t i = 0; i < list_->count_columns(); i++) {
      const widgets::Column* column = list_->column_at(i);
      std::string name;
      column->get_column_name(&name);
      (void)reply.add_string(
          "column", name + " " +
                        (column->is_visible()
                             ? std::to_string(static_cast<int>(column->width()))
                             : std::string("hidden")));
    }
    (void)reply.add_int32("sorted", list_->count_sort_columns());
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_string("selected", selected_names(*list_));
    (void)message->send_reply(reply);
  }

  static constexpr std::uint32_t msg_flags = four_char_code("flgs");
  static constexpr std::uint32_t msg_move_first_last = four_char_code("mvfl");

 private:
  widgets::ColumnListView* list_ = nullptr;
};

// A running TitleWindow with a ManualClock and the fixed text system.
class RunningTitles {
 public:
  RunningTitles() {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<TitleWindow>());
  }

  ~RunningTitles() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }
  RunningTitles(const RunningTitles&) = delete;
  RunningTitles& operator=(const RunningTitles&) = delete;
  RunningTitles(RunningTitles&&) = delete;
  RunningTitles& operator=(RunningTitles&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  // Pressed at x on the titles, moved to \a to and released there.
  void drag(float x, gfx::Point to) {
    mouse(msg_mouse_down, {x, titles_height / 2}, 1);
    mouse(msg_mouse_moved, to, 1);
    mouse(msg_mouse_up, to, 0);
    // the window must have seen the drag before the time moves on
    (void)columns();
    clock_.advance(1s);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void set_flags(widgets::ColumnFlags flags) {
    Message message(TitleWindow::msg_flags);
    (void)message.add_int32("flags", static_cast<std::int32_t>(flags.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void move_first_column_last() {
    EXPECT_TRUE(window_.send_message(Message(TitleWindow::msg_move_first_last))
                    .has_value());
  }

  // The selected rows.
  std::string selected() {
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    return std::string(reply.get_string("selected", "?"));
  }

  std::vector<std::string> columns(std::int32_t* sorted = nullptr,
                                   std::int32_t* popups = nullptr) {
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    (void)window_.send_message(Message(msg_ask), &reply);
    std::vector<std::string> columns;
    for (std::int32_t i = 0; auto column = reply.find_string("column", i);
         i++) {
      columns.emplace_back(*column);
    }
    if (sorted != nullptr) {
      *sorted = reply.get_int32("sorted", -1);
    }
    if (popups != nullptr) {
      *popups = reply.get_int32("popups", -1);
    }
    return columns;
  }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Messenger window_;
};

TEST(ColumnListViewColumnsTest, TitlesResizeMoveAndHideColumns) {
  // What is tested: In a running list with the columns Name (100), Size
  // (60) and Kind (80) after the latch area of 15: the right edge of Name
  // (x 115) dragged 30 pixels right, then to x 0; two quick clicks on the
  // right edge of Size; the title Kind dragged left onto the right half of
  // Size, then onto the left half; the title Size dragged far below the
  // titles; a click on the title Name.
  // Success criteria: Dragging an edge sets the width (130), at least the
  // minimum (20); a double click on an edge fits the column to its title
  // and fields ("Size" and the margins: 4 × 7 + 16 = 44). A title moves
  // past a neighbor only beyond the neighbor's middle, and is not sorted
  // by then; dragged off the titles, a column is hidden. A plain click
  // still sorts.
  // Why it matters: Users arrange the columns of a table to their needs;
  // this is how they do it.
  //
  // Given
  RunningTitles titles;

  // When
  titles.drag(115, {145, titles_height / 2});
  const std::vector<std::string> wider = titles.columns();
  titles.drag(145, {0, titles_height / 2});
  const std::vector<std::string> narrowest = titles.columns();
  titles.drag(35, {125, titles_height / 2});
  const float size_edge = 15 + 110 + 60;
  titles.mouse(msg_mouse_down, {size_edge, titles_height / 2}, 1);
  titles.mouse(msg_mouse_up, {size_edge, titles_height / 2}, 0);
  titles.mouse(msg_mouse_down, {size_edge, titles_height / 2}, 1);
  titles.mouse(msg_mouse_up, {size_edge, titles_height / 2}, 0);
  const std::vector<std::string> fitted = titles.columns();
  // Name 15–125, Size 125–169 (middle 147), Kind 169–249
  titles.drag(200, {150, titles_height / 2});
  const std::vector<std::string> not_past = titles.columns();
  titles.drag(200, {140, titles_height / 2});
  std::int32_t sorted_after_move = -1;
  const std::vector<std::string> moved = titles.columns(&sorted_after_move);
  // Name 15–125, Kind 125–205, Size 205–249
  titles.drag(230, {230, 120});
  const std::vector<std::string> hidden = titles.columns();
  titles.drag(50, {50, titles_height / 2});
  std::int32_t sorted_after_click = -1;
  (void)titles.columns(&sorted_after_click);

  // Then
  EXPECT_EQ(wider,
            (std::vector<std::string>{"Name 130", "Size 60", "Kind 80"}));
  EXPECT_EQ(narrowest,
            (std::vector<std::string>{"Name 20", "Size 60", "Kind 80"}));
  EXPECT_EQ(fitted,
            (std::vector<std::string>{"Name 110", "Size 44", "Kind 80"}));
  EXPECT_EQ(not_past, fitted);
  EXPECT_EQ(moved,
            (std::vector<std::string>{"Name 110", "Kind 80", "Size 44"}));
  EXPECT_EQ(sorted_after_move, 0);
  EXPECT_EQ(hidden,
            (std::vector<std::string>{"Name 110", "Kind 80", "Size hidden"}));
  EXPECT_EQ(sorted_after_click, 1);
}

TEST(ColumnListViewColumnsTest, TheMenuOfColumnsShowsAndHidesThem) {
  // What is tested: In a running list with the columns Name, Size and
  // Kind, a quick secondary click on the titles, then Down and Enter;
  // the same again; then the column flags without pop_up and a secondary
  // click.
  // Success criteria: The click opens a menu of the columns that stays
  // open; with the first item (Name) under the mouse, Down and Enter
  // choose Size, which is hidden, and the menu closes; chosen again, Size
  // is shown again. Without the flag no menu opens.
  // Why it matters: The menu is how a hidden column comes back.
  //
  // Given
  RunningTitles titles;

  // When
  auto choose = [&titles](std::int32_t* popups) {
    titles.mouse(msg_mouse_down, {50, titles_height / 2}, 2);
    titles.mouse(msg_mouse_up, {50, titles_height / 2}, 0);
    (void)titles.columns(nullptr, popups);
    titles.key(keys::down_arrow);
    titles.key(keys::enter);
    return titles.columns();
  };
  std::int32_t opened = 0;
  const std::vector<std::string> hidden = choose(&opened);
  std::int32_t closed = -1;
  (void)titles.columns(nullptr, &closed);
  const std::vector<std::string> shown = choose(nullptr);
  titles.set_flags(widgets::ColumnFlag::move | widgets::ColumnFlag::resize);
  titles.mouse(msg_mouse_down, {50, titles_height / 2}, 2);
  titles.mouse(msg_mouse_up, {50, titles_height / 2}, 0);
  std::int32_t without_flag = -1;
  (void)titles.columns(nullptr, &without_flag);

  // Then
  EXPECT_EQ(opened, 1);
  EXPECT_EQ(closed, 0);
  EXPECT_EQ(hidden,
            (std::vector<std::string>{"Name 100", "Size hidden", "Kind 80"}));
  EXPECT_EQ(shown,
            (std::vector<std::string>{"Name 100", "Size 60", "Kind 80"}));
  EXPECT_EQ(without_flag, 0);
}

TEST(ColumnListViewColumnsTest, TheMenuOfColumnsNamesColumnsNotPlaces) {
  // What is tested: In a running list with the columns Name, Size and
  //   Kind: the menu of columns opened with a secondary click; while it is
  //   open, Name moved behind the other columns; then Down and Enter.
  // Success criteria: Size, the item chosen, is hidden; Kind and Name stay
  //   shown, in their new order.
  // Why it matters: The items of the menu named the place a column had
  //   when the menu opened. A program that rearranged its columns in the
  //   meantime had the column toggled that had come to lie there (Kind).
  //
  // Given
  RunningTitles titles;

  // When
  titles.mouse(msg_mouse_down, {50, titles_height / 2}, 2);
  titles.mouse(msg_mouse_up, {50, titles_height / 2}, 0);
  std::int32_t opened = 0;
  (void)titles.columns(nullptr, &opened);
  titles.move_first_column_last();
  titles.key(keys::down_arrow);
  titles.key(keys::enter);
  const std::vector<std::string> chosen = titles.columns();

  // Then
  EXPECT_EQ(opened, 1);
  EXPECT_EQ(chosen,
            (std::vector<std::string>{"Size hidden", "Kind 80", "Name 100"}));
}

TEST(ColumnListViewColumnsTest, StateKeepsTheArrangementOfTheColumns) {
  // What is tested: A list with the columns Name, Size and Kind and the
  // rows b and a: Kind moved first and 50 wide, Size hidden, sorted by
  // Name descending; its state saved and loaded into a second list with
  // the columns in their first order (and one with a field index the
  // first does not have), sorted by Kind; then the columns of the second
  // list fitted to their contents, with a subrow abcdef/333/xxxxxx below
  // a.
  // Success criteria: The second list takes the order, widths and
  // visibility of the saved columns, the unknown column stays behind
  // them; it sorts as saved and its rows follow (b before a). Fitting
  // gives each column the widest of its title and fields with the
  // margins (16); the first column counts the subrow's indentation (15)
  // even while it is hidden.
  // Why it matters: Applications keep the user's arrangement of a table
  // across runs with these messages.
  //
  // Given
  ListFixture first;
  auto kind =
      std::make_unique<widgets::StringColumn>("Kind", 80.0F, 20.0F, 400.0F);
  widgets::Column* first_kind = kind.get();
  first.list().add_column(std::move(kind), 2);
  first.list().move_column(first_kind, 0);
  first_kind->set_width(50);
  first.list().set_column_visible(first.size(), false);
  first.list().set_sort_column(first.name(), false, false);
  Message state;

  ListFixture second;
  widgets::ColumnListView& list = second.list();
  list.add_column(
      std::make_unique<widgets::StringColumn>("Kind", 80.0F, 20.0F, 400.0F), 2);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Other", 70.0F, 20.0F, 400.0F),
      7);
  list.set_sort_column(list.column_at(2), false, true);
  ASSERT_TRUE(list.add_row(make_row({"a", "1", "z"})));
  ASSERT_TRUE(list.add_row(make_row({"b", "22", "y"})));
  ASSERT_TRUE(
      list.add_row(make_row({"abcdef", "333", "xxxxxx"}), list.row_at(0)));

  // When
  first.list().save_state(&state);
  list.load_state(state);
  std::vector<std::string> columns;
  for (std::int32_t i = 0; i < list.count_columns(); i++) {
    std::string name;
    list.column_at(i)->get_column_name(&name);
    columns.push_back(
        name + " " +
        (list.is_column_visible(i)
             ? std::to_string(static_cast<int>(list.column_at(i)->width()))
             : "hidden"));
  }
  const std::vector<std::string> rows = names(list);
  const bool ascending =
      ngui::widgets::ColumnListView::is_sort_ascending(list.sort_column_at(0));
  list.set_column_visible(second.size(), true);
  list.resize_all_columns_to_preferred();

  // Then
  EXPECT_EQ(columns, (std::vector<std::string>{"Kind 50", "Name 100",
                                               "Size hidden", "Other 70"}));
  EXPECT_EQ(list.count_sort_columns(), 1);
  EXPECT_EQ(list.sort_column_at(0), second.name());
  EXPECT_FALSE(ascending);
  EXPECT_EQ(rows, (std::vector<std::string>{"b", "a"}));
  EXPECT_EQ(list.column_at(0)->width(), (6 * 7) + 16 + 15);
  EXPECT_EQ(list.column_at(1)->width(), (6 * 7) + 16);
  EXPECT_EQ(list.column_at(2)->width(), (4 * 7) + 16);
  EXPECT_EQ(list.column_at(3)->width(), (5 * 7) + 16);
}

// A column that counts the calls of its title and field drawing, and
// otherwise does what Column does by itself.
class CountingColumn : public widgets::Column {
 public:
  using widgets::Column::Column;

  void draw_title(View* owner, look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override {
    titles++;
    widgets::Column::draw_title(owner, context, rect, text_color);
  }

  void draw_field(widgets::Field* field, View* owner,
                  look::DrawContext& context, gfx::Rect rect,
                  const gfx::Color& text_color) override {
    fields++;
    widgets::Column::draw_field(field, owner, context, rect, text_color);
  }

  int titles = 0;
  int fields = 0;
};

// \a view and its children recorded anew with the current palette.
void record_list(View& view) {
  const gfx::extension::Caps caps;
  const test::FixedTextSystem text;
  const look::Palette palette = look::Palette::current();
  view.invalidate();
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    view.child_at(i)->invalidate();
  }
  (void)view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

TEST(ColumnListViewColumnsTest, TheBaseColumnKeepsItsDocumentedDefaults) {
  // What is tested: A Column of width 50 between 10 and 100 by itself: its
  //   limits, name, field text and preferred width, comparison, the fields
  //   it accepts, its events, heading and alignment; set_visible() outside
  //   a list. Then a counting Column added to a list with one row: drawn;
  //   its width, visibility, heading and alignment changed in the list; its
  //   mouse hooks called.
  // Success criteria: The name and field text are empty (strings given are
  //   cleared), the preferred width is the width, fields compare equal and
  //   all are accepted; it wants no events, shows its heading and keeps an
  //   alignment set. Outside a list it hides itself; in the list the list
  //   hides and shows it. The list asks it to draw its title and the field
  //   of the row; the base class draws nothing and its mouse hooks do
  //   nothing.
  // Why it matters: Applications derive their columns from Column and rely
  //   on its defaults for what they leave out.
  //
  // Given
  ListFixture fixture;
  widgets::Column alone(50.0F, 10.0F, 100.0F,
                        layout::HorizontalAlignment::left);
  std::string name = "x";
  std::string text = "y";
  widgets::StringField field("field");
  auto counting = std::make_unique<CountingColumn>(
      50.0F, 10.0F, 100.0F, layout::HorizontalAlignment::left);
  CountingColumn& column = *counting;
  widgets::ColumnListView& list = fixture.list();
  list.add_row(make_row({"a", "b", "c"}));
  widgets::Row* row = list.row_at(0);

  // When
  alone.get_column_name(&name);
  alone.get_column_name(nullptr);
  alone.get_field_text(&field, &text);
  alone.get_field_text(&field, nullptr);
  const float preferred = alone.get_preferred_width(&field, nullptr);
  const int compared = alone.compare_fields(&field, &field);
  const bool accepts = alone.accepts_field(&field);
  const bool wants_events = alone.wants_events();
  const bool heading = alone.show_heading();
  alone.set_alignment(layout::HorizontalAlignment::right);
  alone.set_show_heading(false);
  alone.set_visible(false);
  list.add_column(std::move(counting), 2);
  record_list(list);
  column.set_width(80.0F);
  column.set_width(80.0F);
  column.set_alignment(layout::HorizontalAlignment::center);
  column.set_show_heading(false);
  column.set_visible(false);
  const bool hidden = !column.is_visible();
  column.set_visible(true);
  column.mouse_down(&list, row, row->get_field(2), gfx::Rect{0, 0, 10, 10},
                    gfx::Point{1, 1}, MouseButton::primary);
  column.mouse_moved(&list, row, row->get_field(2), gfx::Rect{0, 0, 10, 10},
                     gfx::Point{2, 2}, MouseButton::primary,
                     MouseTransit::inside);
  column.mouse_up(&list, row, row->get_field(2));

  // Then
  EXPECT_EQ(alone.min_width(), 10);
  EXPECT_EQ(alone.max_width(), 100);
  EXPECT_TRUE(name.empty());
  EXPECT_TRUE(text.empty());
  EXPECT_EQ(preferred, 50);
  EXPECT_EQ(compared, 0);
  EXPECT_TRUE(accepts);
  EXPECT_FALSE(wants_events);
  EXPECT_TRUE(heading);
  EXPECT_FALSE(alone.show_heading());
  EXPECT_EQ(alone.alignment(), layout::HorizontalAlignment::right);
  EXPECT_FALSE(alone.is_visible());
  EXPECT_GE(column.titles, 1);
  EXPECT_GE(column.fields, 1);
  EXPECT_EQ(column.width(), 80);
  EXPECT_EQ(column.alignment(), layout::HorizontalAlignment::center);
  EXPECT_TRUE(hidden);
  EXPECT_TRUE(column.is_visible());
  EXPECT_EQ(list.count_columns(), 3);
}

TEST(ColumnListViewColumnsTest, SettingsAreKeptAndAskedBack) {
  // What is tested: A list in a window with the columns Name and Size and
  //   the rows "b", "a" and "c" (with the collapsed subrow "c1"): its
  //   messages, sorting, status view, column flags, latch width, colors,
  //   fonts and maximum size asked before and after they are set; invoke()
  //   without a message; the focus row set by index; text positions and
  //   field rectangles of shown, hidden and missing rows and columns.
  // Success criteria: Each setting reads back as set and nothing before;
  //   enabling sorting again sorts the rows; a sort column of another list
  //   is ignored. A new status view gives the one it replaces back (ADR-138; it
  //   was destroyed). invoke() without a message fails. A set color replaces
  //   the palette's until the colors are reset. The text of a field starts a
  //   margin right of its left edge on the baseline; a hidden row or column has
  //   no field.
  // Why it matters: Applications set up and query their lists through
  //   these calls and must get back what they put in.
  //
  // Given
  ListFixture fixture;
  const ListFixture other_fixture;
  widgets::ColumnListView& list = fixture.list();
  list.add_row(make_row({"b", "2"}));
  list.add_row(make_row({"a", "1"}));
  list.add_row(make_row({"c", "3"}));
  list.add_row(make_row({"c1", "4"}), list.row_at(2));
  widgets::Row* sub = list.row_at(0, list.row_at(2));
  const gfx::Color red{1, 0, 0, 1};
  const gfx::Color palette_text =
      list.color(widgets::ColumnListViewColor::text);

  // When
  const bool no_invocation =
      list.invocation_message() == nullptr && list.invocation_command() == 0;
  const bool no_selection_message =
      list.selection_message() == nullptr && list.selection_command() == 0;
  const bool invoked_without_message = list.invoke().has_value();
  list.set_invocation_message(std::make_unique<Message>(msg_invoked));
  list.set_selection_message(std::make_unique<Message>(msg_selected));
  const bool sorting_by_default = list.sorting_enabled();
  list.set_sorting_enabled(false);
  list.set_sort_column(fixture.name(), false, true);
  const std::vector<std::string> unsorted = names(list);
  list.set_sorting_enabled(true);
  const std::vector<std::string> sorted = names(list);
  list.set_sort_column(other_fixture.name(), true, true);
  const std::int32_t sort_columns = list.count_sort_columns();
  const bool no_second_sort_column = list.sort_column_at(1) == nullptr;
  const bool missing_not_ascending =
      !widgets::ColumnListView::is_sort_ascending(nullptr);
  list.refresh();
  list.set_sorting_enabled(false);
  list.refresh();
  const bool no_status_view = list.remove_status_view() == nullptr;
  const bool nothing_for_nothing = list.add_status_view(nullptr) == nullptr;
  const bool nothing_replaced = list.add_status_view(std::make_unique<View>(
                                    gfx::Rect{0, 0, 40, 14}, "first",
                                    follow_left_top, ViewFlags{})) == nullptr;
  const std::unique_ptr<View> replaced_status =
      list.add_status_view(std::make_unique<View>(
          gfx::Rect{0, 0, 40, 14}, "status", follow_left_top, ViewFlags{}));
  const std::unique_ptr<View> status = list.remove_status_view();
  const widgets::ColumnFlags default_flags = list.column_flags();
  list.set_column_flags(widgets::ColumnFlag::resize);
  list.set_latch_width(-5.0F);
  const float no_latch = list.latch_width();
  list.set_latch_width(15.0F);
  list.set_color(widgets::ColumnListViewColor::text, red);
  const gfx::Color set_color = list.color(widgets::ColumnListViewColor::text);
  list.reset_colors();
  const gfx::Color reset_color = list.color(widgets::ColumnListViewColor::text);
  const gfx::Color edit_background =
      list.color(widgets::ColumnListViewColor::edit_background);
  const gfx::Color edit_text =
      list.color(widgets::ColumnListViewColor::edit_text);
  text::Font font = text::Font::plain();
  font.set_size(20.0F);
  list.set_font(font);
  const text::Font header = list.font(widgets::ColumnListViewFont::header);
  const text::Font rows = list.font(widgets::ColumnListViewFont::row);
  list.set_font(text::Font::plain());
  list.set_focus_row(1);
  widgets::Row* focus = list.focus_row();
  const gfx::Point position = list.suggest_text_position(list.row_at(0));
  const gfx::Rect field = list.get_field_rect(list.row_at(0), fixture.size());
  const gfx::Point hidden_position = list.suggest_text_position(sub);
  list.set_column_visible(fixture.size(), false);
  const bool hidden_column_empty =
      list.get_field_rect(list.row_at(0), fixture.size()).is_empty();
  const gfx::Size max = list.max_size();

  // Then
  EXPECT_TRUE(no_invocation);
  EXPECT_TRUE(no_selection_message);
  EXPECT_FALSE(invoked_without_message);
  EXPECT_EQ(list.invocation_command(), msg_invoked);
  ASSERT_NE(list.invocation_message(), nullptr);
  EXPECT_EQ(list.invocation_message()->what, msg_invoked);
  EXPECT_EQ(list.selection_command(), msg_selected);
  ASSERT_NE(list.selection_message(), nullptr);
  EXPECT_TRUE(sorting_by_default);
  EXPECT_EQ(unsorted, (std::vector<std::string>{"b", "a", "c"}));
  EXPECT_EQ(sorted, (std::vector<std::string>{"a", "b", "c"}));
  EXPECT_FALSE(list.sorting_enabled());
  EXPECT_EQ(sort_columns, 1);
  EXPECT_TRUE(no_second_sort_column);
  EXPECT_TRUE(missing_not_ascending);
  EXPECT_TRUE(no_status_view);
  EXPECT_TRUE(nothing_for_nothing);
  EXPECT_TRUE(nothing_replaced);
  ASSERT_NE(replaced_status, nullptr);
  EXPECT_EQ(replaced_status->name(), "first");
  EXPECT_EQ(replaced_status->parent(), nullptr);
  ASSERT_NE(status, nullptr);
  EXPECT_EQ(status->name(), "status");
  EXPECT_TRUE(default_flags.has(widgets::ColumnFlag::move));
  EXPECT_EQ(list.column_flags(),
            widgets::ColumnFlags(widgets::ColumnFlag::resize));
  EXPECT_EQ(no_latch, 0);
  EXPECT_EQ(list.latch_width(), 15);
  EXPECT_EQ(set_color, red);
  EXPECT_EQ(reset_color, palette_text);
  EXPECT_EQ(edit_background,
            look::Palette::current().get(look::ColorRole::document_background));
  EXPECT_EQ(edit_text,
            look::Palette::current().get(look::ColorRole::document_text));
  EXPECT_EQ(header.size(), 20);
  EXPECT_EQ(rows.size(), 20);
  EXPECT_EQ(name_of(focus), "b");
  EXPECT_EQ(field, (gfx::Rect{115, 0, 175, row_height}));
  EXPECT_EQ(position.x, 15 + 8);
  EXPECT_GT(position.y, 0);
  EXPECT_LT(position.y, row_height);
  EXPECT_EQ(hidden_position, (gfx::Point{0, 0}));
  EXPECT_TRUE(hidden_column_empty);
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(max.h, layout::size_unlimited);
}

TEST(ColumnListViewColumnsTest, StateOfUnknownColumnsIsSkipped) {
  // What is tested: A list for a layout (plain border, no horizontal
  //   scroll bar) with the columns Name (field 0) and Size (field 1) and
  //   the rows "b" and "a": a state saved into nothing; then a state
  //   naming the columns 9, 1 and 0 (Size 300 wide, Name hidden) and
  //   sorting by 9, by 1 and again by 1, without saying whether sorting
  //   is enabled, loaded; then the list drawn and its sizes asked.
  // Success criteria: Saving into nothing does nothing; the unknown column
  //   9 is skipped in the order and in the sorting, the second sort entry
  //   for column 1 is ignored; Size comes first, 300 wide, and Name is
  //   hidden; the rows sort by Size. The list has no horizontal bar and
  //   grows without limit.
  // Why it matters: Saved states outlive the columns an application has;
  //   loading an old one must not fail or sort twice by one column.
  //
  // Given
  const test::FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 300}, "columns");
  auto made = std::make_unique<widgets::ColumnListView>(
      "list", ViewFlag::navigable, BorderStyle::plain, false);
  auto* list =
      dynamic_cast<widgets::ColumnListView*>(window.add_child(std::move(made)));
  ASSERT_NE(list, nullptr);
  list->resize_to(300, 200);
  auto name =
      std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F);
  widgets::Column* name_column = name.get();
  list->add_column(std::move(name), 0);
  auto size =
      std::make_unique<widgets::StringColumn>("Size", 60.0F, 20.0F, 400.0F);
  widgets::Column* size_column = size.get();
  list->add_column(std::move(size), 1);
  list->add_row(make_row({"b", "1"}));
  list->add_row(make_row({"a", "2"}));
  Message state;
  for (const std::int32_t id : {9, 1, 0}) {
    (void)state.add_int32("columnID", id);
  }
  for (const float width : {10.0F, 300.0F, 100.0F}) {
    (void)state.add_float("columnWidth", width);
  }
  for (const bool visible : {true, true, false}) {
    (void)state.add_bool("columnVisible", visible);
  }
  for (const std::int32_t id : {9, 1, 1}) {
    (void)state.add_int32("sortID", id);
    (void)state.add_bool("sortAscending", true);
  }

  // When
  list->save_state(nullptr);
  list->load_state(state);
  record_list(*list);
  const gfx::Size max = list->max_size();

  // Then
  EXPECT_EQ(list->column_at(0), size_column);
  EXPECT_EQ(size_column->width(), 300);
  EXPECT_FALSE(name_column->is_visible());
  EXPECT_EQ(list->count_sort_columns(), 1);
  EXPECT_EQ(list->sort_column_at(0), size_column);
  EXPECT_TRUE(list->sorting_enabled());
  EXPECT_EQ(names(*list), (std::vector<std::string>{"b", "a"}));
  EXPECT_EQ(list->count_children(), 3);
  EXPECT_EQ(max.w, layout::size_unlimited);
  text::TextSystem::set_default(nullptr);
}

TEST(ColumnListViewColumnsTest, TitlesWithoutAColumnOrFlagsChangeNothing) {
  // What is tested: In a running list with the columns Name (100), Size
  //   (60) and Kind (80) after the latch area of 15: the mouse moved over
  //   the titles and down to the rows; a click on the titles right of the
  //   columns; with only the remove flag: the title Size dragged onto Kind
  //   and the right edge of Name dragged 30 pixels; with all flags: Name
  //   dragged far above the titles, then Size and Kind far below.
  // Success criteria: Moves without a press and a click beside the columns
  //   change nothing. Without the move and resize flags a title stays in
  //   place and keeps its width, and a press released over another title
  //   does not sort. A title dragged above the titles hides its column as
  //   one dragged below does; the last visible column stays.
  // Why it matters: The column flags are how applications fix a table's
  //   arrangement, and a table must always show a column.
  //
  // Given
  RunningTitles titles;
  const std::vector<std::string> start = titles.columns();

  // When
  titles.mouse(msg_mouse_moved, {50, titles_height / 2}, 0);
  titles.mouse(msg_mouse_moved, {50, 100}, 0);
  titles.drag(290, {290, titles_height / 2});
  std::int32_t sorted_beside = -1;
  const std::vector<std::string> beside = titles.columns(&sorted_beside);
  titles.set_flags(widgets::ColumnFlag::remove);
  titles.drag(140, {230, titles_height / 2});
  titles.drag(114, {144, titles_height / 2});
  std::int32_t sorted_fixed = -1;
  const std::vector<std::string> fixed = titles.columns(&sorted_fixed);
  titles.set_flags(widgets::ColumnFlag::move | widgets::ColumnFlag::resize |
                   widgets::ColumnFlag::remove);
  titles.drag(50, {50, -60});
  titles.drag(50, {50, 120});
  titles.drag(50, {50, 120});
  const std::vector<std::string> last = titles.columns();

  // Then
  EXPECT_EQ(beside, start);
  EXPECT_EQ(sorted_beside, 0);
  EXPECT_EQ(fixed, start);
  EXPECT_EQ(sorted_fixed, 0);
  EXPECT_EQ(last, (std::vector<std::string>{"Name hidden", "Size hidden",
                                            "Kind 80"}));
}

TEST(ColumnListViewColumnsTest, APlainListDoesNotDragItsRows) {
  // What is tested: In a running list that does not override
  //   initiate_drag(): a press on the row "b", moved 20 pixels down with
  //   the button held, and released.
  // Success criteria: The press selects "b"; the move starts no drag, and
  //   the selection stays with "b".
  // Why it matters: Lists drag their rows only when the application says
  //   so; a plain list must treat the move as nothing.
  //
  // Given
  RunningTitles titles;
  const gfx::Point row_b = {50, titles_height + (row_height / 2)};
  const gfx::Point below = {50, row_b.y + 20};

  // When
  titles.mouse(msg_mouse_down, row_b, 1);
  titles.mouse(msg_mouse_moved, below, 1);
  titles.mouse(msg_mouse_up, below, 0);
  const std::string selected = titles.selected();

  // Then
  EXPECT_EQ(selected, "b");
}

}  // namespace
