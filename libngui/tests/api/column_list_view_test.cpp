/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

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

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_selected = four_char_code("sel ");
constexpr std::uint32_t msg_invoked = four_char_code("inv ");

// With the fixed text system: rows of 13 + 4 pixels, titles of 13 + 6.
constexpr float row_height = 17;
constexpr float titles_height = 19;

// A row with the strings of fields 0, 1 ...
std::unique_ptr<widgets::Row> make_row(
    std::initializer_list<std::string_view> strings) {
  auto row = std::make_unique<widgets::Row>();
  std::int32_t index = 0;
  for (const std::string_view string : strings) {
    (void)row->set_field(std::make_unique<widgets::StringField>(string),
                         index++);
  }
  return row;
}

std::string name_of(const widgets::Row* row, std::int32_t field = 0) {
  if (row == nullptr) {
    return "-";
  }
  const auto* string =
      dynamic_cast<const widgets::StringField*>(row->get_field(field));
  return string != nullptr ? string->string() : "?";
}

// The names of the top level rows (and with \a parent its subrows).
std::vector<std::string> names(const widgets::ColumnListView& list,
                               widgets::Row* parent = nullptr) {
  std::vector<std::string> names;
  names.reserve(static_cast<std::size_t>(list.count_rows(parent)));
  for (std::int32_t i = 0; i < list.count_rows(parent); i++) {
    names.push_back(name_of(list.row_at(i, parent)));
  }
  return names;
}

std::string selected_names(const widgets::ColumnListView& list) {
  std::string names;
  for (widgets::Row* row = list.next_selected(); row != nullptr;
       row = list.next_selected(row)) {
    names += (names.empty() ? "" : ",") + name_of(row);
  }
  return names;
}

// A list of 300 × 200 with the columns "Name" (100 pixels, field 0) and
// "Size" (60 pixels, field 1), in a window of 400 × 300.
class ListFixture {
 public:
  ListFixture() : window_({0, 0, 400, 300}, "columns") {
    text::TextSystem::set_default(&text_);
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", follow_left_top,
        ViewFlag::navigable);
    list_ = dynamic_cast<widgets::ColumnListView*>(
        window_.add_child(std::move(list)));
    auto name =
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F);
    name_ = name.get();
    list_->add_column(std::move(name), 0);
    auto size =
        std::make_unique<widgets::StringColumn>("Size", 60.0F, 20.0F, 400.0F);
    size_ = size.get();
    list_->add_column(std::move(size), 1);
  }

  ~ListFixture() { text::TextSystem::set_default(nullptr); }
  ListFixture(const ListFixture&) = delete;
  ListFixture& operator=(const ListFixture&) = delete;
  ListFixture(ListFixture&&) = delete;
  ListFixture& operator=(ListFixture&&) = delete;

  widgets::ColumnListView& list() { return *list_; }

  widgets::Column* name() const { return name_; }

  widgets::Column* size() const { return size_; }

 private:
  test::FixedTextSystem text_;
  Window window_;
  widgets::ColumnListView* list_ = nullptr;
  widgets::Column* name_ = nullptr;
  widgets::Column* size_ = nullptr;
};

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
  // by x; a move to a place out of range is ignored (it was clamped; API
  // consistency finding 47). A removed row comes back with its subrows; a
  // row cannot be swapped below itself.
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
  //   (ADR-140, API consistency finding 52).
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

// A ColumnListView that counts selection_changed().
class CountingList : public widgets::ColumnListView {
 public:
  CountingList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                follow_left_top, ViewFlags{}) {}

  void selection_changed() override {
    changes_++;
    widgets::ColumnListView::selection_changed();
  }

  int changes() const { return changes_; }

 private:
  int changes_ = 0;
};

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

// A list that records each change of the selection and each invocation
// as "s" or "i" followed by the selected names, when they happen.
class RecordingList : public widgets::ColumnListView {
 public:
  RecordingList(gfx::Rect frame, std::vector<std::string>* records)
      : widgets::ColumnListView(frame, "list", follow_left_top,
                                ViewFlag::navigable, BorderStyle::none, false),
        records_(records) {}

  void selection_changed() override {
    records_->push_back("s " + selected_names(*this));
    widgets::ColumnListView::selection_changed();
  }

  void item_invoked() override {
    records_->push_back("i " + selected_names(*this));
    widgets::ColumnListView::item_invoked();
  }

  // Records "d <row> <selected> <x>,<y>"; drags all rows but "Row 5".
  bool initiate_drag(gfx::Point where, bool was_selected) override {
    widgets::Row* row = row_at(where);
    drags.push_back("d " + name_of(row) + (was_selected ? " 1 " : " 0 ") +
                    std::to_string(static_cast<int>(where.x)) + "," +
                    std::to_string(static_cast<int>(where.y)));
    return name_of(row) != "Row 5";
  }

  // Records "m <row> <paths>", then lets the message go on.
  void message_dropped(Message* message, gfx::Point where) override {
    std::string record = "m " + name_of(row_at(where));
    for (std::int32_t i = 0; auto path = message->find_string("paths", i);
         i++) {
      record += " " + std::string(*path);
    }
    drags.push_back(record);
    widgets::ColumnListView::message_dropped(message, where);
  }

  std::vector<std::string> drags;

 private:
  std::vector<std::string>* records_;
};

// A window with a RecordingList at 0, 0 of 300 × height (no border, no
// horizontal scroll bar), multiple selection, the column Name, the rows
// "Row 0" to "Row 5" and below Row 1 "Row 1a" and "Row 1b" (collapsed). It
// counts the selection (msg_selected) and invocation (msg_invoked) messages and
// answers msg_ask with the records, the count, the names of the top level
// rows, the scroll offset and whether Row 1 is expanded.
class ListWindow : public Window {
 public:
  explicit ListWindow(float height) : Window({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<RecordingList>(gfx::Rect{0, 0, 300, height},
                                                &records_);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
    for (int i = 0; i < 6; i++) {
      list->add_row(make_row({"Row " + std::to_string(i)}));
    }
    widgets::Row* row1 = list->row_at(1);
    list->add_row(make_row({"Row 1a"}), row1);
    list->add_row(make_row({"Row 1b"}), row1);
    list->set_selection_message(std::make_unique<Message>(msg_selected));
    list->set_invocation_message(std::make_unique<Message>(msg_invoked));
    recording_ = list.get();
    list_ = dynamic_cast<widgets::ColumnListView*>(add_child(std::move(list)));
    list_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_selected || message->what == msg_invoked) {
      messages_++;
      return;
    }
    if (message->what == msg_simple_data) {
      // a drop the list passed on
      recording_->drags.push_back(
          "w " + std::string(message->get_string("paths", "")));
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& record : records_) {
      (void)reply.add_string("received", record);
    }
    (void)reply.add_int32("messages", messages_);
    for (const std::string& name : names(*list_)) {
      (void)reply.add_string("name", name);
    }
    (void)reply.add_float("scroll", list_->scroll_view()->bounds().y0);
    (void)reply.add_bool("expanded", list_->row_at(1)->is_expanded());
    for (const std::string& drag : recording_->drags) {
      (void)reply.add_string("drag", drag);
    }
    (void)message->send_reply(reply);
  }

 private:
  RecordingList* recording_ = nullptr;
  widgets::ColumnListView* list_ = nullptr;
  std::vector<std::string> records_;
  std::int32_t messages_ = 0;
};

// A running ListWindow, activated, with a ManualClock and the fixed text
// system for the duration of a test.
class RunningList {
 public:
  explicit RunningList(float height = 200) {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<ListWindow>(height));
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

  void key(char byte, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  // A click at \a x into visible row \a row (-1: the titles).
  void click(std::int32_t row, ModifierFlags modifiers = {}, float x = 50) {
    const gfx::Point where = {
        x, row < 0 ? titles_height / 2
                   : titles_height + (static_cast<float>(row) * row_height) +
                         (row_height / 2)};
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
    // the window must have seen the click before the time moves on
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    clock_.advance(1s);
  }

  // A press on visible row \a row, moved down by \a moves one after the
  // other with the button down, and released.
  void drag(std::int32_t row, std::initializer_list<float> moves) {
    const gfx::Point where = {50, titles_height +
                                      (static_cast<float>(row) * row_height) +
                                      (row_height / 2)};
    mouse(msg_mouse_down, where, 1);
    gfx::Point to = where;
    for (const float move : moves) {
      to.y = where.y + move;
      mouse(msg_mouse_moved, to, 1);
    }
    mouse(msg_mouse_up, to, 0);
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    clock_.advance(1s);
  }

  // Files dropped from another application at \a where.
  void drop_files(gfx::Point where,
                  std::initializer_list<std::string_view> paths) {
    auto event = [this, where](std::uint32_t what, std::string_view path = {}) {
      Message message(what);
      (void)message.add_point("where", where);
      if (!path.empty()) {
        (void)message.add_string("path", path);
      }
      EXPECT_TRUE(window_.send_message(message).has_value());
    };
    event(msg_drop_begin);
    event(msg_drop_position);
    for (const std::string_view path : paths) {
      event(msg_drop_file, path);
    }
    event(msg_drop_complete);
  }

  // Whether Row 1 is expanded.
  bool row1_expanded() {
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    return reply.get_bool("expanded", false);
  }

  // The drag records of the list.
  std::vector<std::string> drags() {
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    std::vector<std::string> drags;
    for (std::int32_t i = 0; auto drag = reply.find_string("drag", i); i++) {
      drags.emplace_back(*drag);
    }
    return drags;
  }

  // The records so far, the top level names and the scroll offset; each
  // record must have sent its message.
  std::vector<std::string> received(std::vector<std::string>* names = nullptr,
                                    float* scroll = nullptr) {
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
    if (names != nullptr) {
      names->clear();
      for (std::int32_t i = 0; auto name = reply.find_string("name", i); i++) {
        names->emplace_back(*name);
      }
    }
    if (scroll != nullptr) {
      *scroll = reply.get_float("scroll", -1);
    }
    EXPECT_EQ(reply.get_int32("messages", -1),
              static_cast<std::int32_t>(received.size()));
    return received;
  }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Messenger window_;
};

TEST(ColumnListViewTest, RowsAreChosenWithTheMouse) {
  // What is tested: In a running multiple selection list: a click on
  // Row 0, a Shift click on Row 2, a Command click on Row 1; a click on
  // the latch of Row 1, then on Row 1a, then on the latch again; two
  // quick clicks on Row 3; a click below the rows; then two clicks on the
  // title Name.
  // Success criteria: A click selects the row alone, Shift selects the
  // range from it, Command toggles. The latch expands and collapses
  // without changing the selection, except that collapsing deselects the
  // subrow. A double click invokes with the row selected; a click below
  // the rows deselects. The first click on the title keeps the ascending
  // order, the second reverses it.
  // Why it matters: These are the gestures every column list is used
  // with.
  //
  // Given
  RunningList list;

  // When
  list.click(0);
  list.click(2, Modifier::shift);
  list.click(1, Modifier::command);
  list.click(1, {}, 7);
  list.click(2);
  list.click(1, {}, 7);
  const gfx::Point row3 = {50,
                           titles_height + (3 * row_height) + (row_height / 2)};
  list.mouse(msg_mouse_down, row3, 1);
  list.mouse(msg_mouse_up, row3, 0);
  list.mouse(msg_mouse_down, row3, 1);
  list.mouse(msg_mouse_up, row3, 0);
  list.click(7);
  std::vector<std::string> ascending;
  (void)list.received(&ascending);
  list.click(-1);
  std::vector<std::string> sorted_once;
  (void)list.received(&sorted_once);
  list.click(-1);
  std::vector<std::string> sorted_twice;
  const std::vector<std::string> received = list.received(&sorted_twice);

  // Then
  EXPECT_EQ(received, (std::vector<std::string>{
                          "s Row 0", "s Row 0,Row 1,Row 2", "s Row 0,Row 2",
                          "s Row 1a", "s ", "s Row 3", "i Row 3", "s "}));
  EXPECT_EQ(sorted_once, ascending);
  EXPECT_EQ(sorted_twice,
            (std::vector<std::string>{"Row 5", "Row 4", "Row 3", "Row 2",
                                      "Row 1", "Row 0"}));
}

TEST(ColumnListViewTest, RowsAreDraggedAndDroppedOn) {
  // What is tested: In a running multiple selection list with Row 0 and
  // Row 2 selected: a press on Row 2 moved 3 pixels, then 12 and 30, and
  // released; a click on Row 2; a press on Row 4 moved 12 pixels; Row 3
  // and Row 5 selected and Row 5 dragged, which the list refuses; files
  // dropped on Row 1 and below the rows.
  // Success criteria: initiate_drag() comes once per press, after more
  // than 5 pixels, with the press point in the coordinates of the rows
  // and whether the row is selected. Pressing a row selected with others
  // keeps the selection while it is dragged and selects the row alone
  // when released without a drag, also when initiate_drag() refuses; an
  // unselected row is selected when pressed. message_dropped() gets the
  // files with the row under the drop point, and by default passes them
  // on to the window.
  // Why it matters: Haiku's BColumnListView has these hooks (Tracker-like
  // lists drag rows out, file managers drop files in), and a selection of
  // several rows must be draggable.
  //
  // Given
  RunningList list;
  list.click(0);
  list.click(2, Modifier::command);

  // When
  list.drag(2, {3, 12, 30});
  list.click(2);
  list.drag(4, {12});
  list.click(3);
  list.click(5, Modifier::command);
  list.drag(5, {-12});
  list.drop_files({50, titles_height + row_height + (row_height / 2)},
                  {"/home/a.zip"});
  list.drop_files({50, titles_height + (7 * row_height)}, {"/home/b.zip"});
  const std::vector<std::string> drags = list.drags();
  const std::vector<std::string> received = list.received();

  // Then
  const std::string row2 =
      std::to_string(static_cast<int>((2 * row_height) + (row_height / 2)));
  const std::string row4 =
      std::to_string(static_cast<int>((4 * row_height) + (row_height / 2)));
  const std::string row5 =
      std::to_string(static_cast<int>((5 * row_height) + (row_height / 2)));
  EXPECT_EQ(drags, (std::vector<std::string>{
                       "d Row 2 1 50," + row2, "d Row 4 1 50," + row4,
                       "d Row 5 1 50," + row5, "m Row 1 /home/a.zip",
                       "w /home/a.zip", "m - /home/b.zip", "w /home/b.zip"}));
  EXPECT_EQ(received, (std::vector<std::string>{"s Row 0", "s Row 0,Row 2",
                                                "s Row 2", "s Row 4", "s Row 3",
                                                "s Row 3,Row 5", "s Row 5"}));
}

TEST(ColumnListViewTest, RowsAreChosenWithTheKeys) {
  // What is tested: In a running multiple selection list showing four
  // rows (68 pixels): Down without a focus row, Shift Down, End, Home;
  // Down to Row 1, Right twice, Left twice; Control Down, Space, Enter;
  // Page Down.
  // Success criteria: Down starts at the first row; the keys select the
  // focus row alone, Shift extends the range, Control only moves the
  // focus and Space then toggles that row. End scrolls the last row into
  // view (6 × 17 − 68 = 34), Home back to 0. Right expands Row 1 and then
  // moves into its subrows, Left goes back to the parent and then
  // collapses it. Enter invokes with the selection; Page Down moves a
  // page (four rows) on, at most to the last row.
  // Why it matters: A column list must be usable without a mouse.
  //
  // Given
  RunningList list(titles_height + (4 * row_height));

  // When
  list.key(keys::down_arrow);
  list.key(keys::down_arrow, Modifier::shift);
  list.key(keys::end);
  float at_end = 0;
  (void)list.received(nullptr, &at_end);
  list.key(keys::home);
  float at_home = -1;
  (void)list.received(nullptr, &at_home);
  list.key(keys::down_arrow);
  list.key(keys::right_arrow);
  list.key(keys::right_arrow);
  list.key(keys::left_arrow);
  list.key(keys::left_arrow);
  list.key(keys::down_arrow, Modifier::control);
  list.key(keys::space);
  list.key(keys::enter);
  list.key(keys::page_down);
  const std::vector<std::string> received = list.received();

  // Then
  EXPECT_EQ(at_end, (6 * row_height) - (4 * row_height));
  EXPECT_EQ(at_home, 0);
  EXPECT_EQ(received, (std::vector<std::string>{
                          "s Row 0", "s Row 0,Row 1", "s Row 5", "s Row 0",
                          "s Row 1", "s Row 1a", "s Row 1", "s Row 1,Row 2",
                          "i Row 1,Row 2", "s Row 5"}));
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

// A column that records the mouse hooks it gets.
class EventColumn : public widgets::StringColumn {
 public:
  explicit EventColumn(std::vector<std::string>* events)
      : widgets::StringColumn("Events", 100, 20, 400), events_(events) {
    set_wants_events(true);
  }

  void mouse_down(widgets::ColumnListView* /*parent*/, widgets::Row* row,
                  widgets::Field* /*field*/, gfx::Rect field_rect,
                  gfx::Point /*point*/, std::int32_t buttons) override {
    events_->push_back("down " + name_of(row) + " " +
                       std::to_string(field_rect.x0) + " " +
                       std::to_string(buttons));
  }

  void mouse_moved(widgets::ColumnListView* /*parent*/, widgets::Row* row,
                   widgets::Field* /*field*/, gfx::Rect /*field_rect*/,
                   gfx::Point point, std::int32_t buttons,
                   MouseTransit /*transit*/) override {
    events_->push_back("moved " + name_of(row) + " " +
                       std::to_string(int(point.x)) + " " +
                       std::to_string(buttons));
  }

  void mouse_up(widgets::ColumnListView* /*parent*/, widgets::Row* row,
                widgets::Field* /*field*/) override {
    events_->push_back("up " + name_of(row));
  }

 private:
  std::vector<std::string>* events_;
};

// A running window with a list at 0, 0 of 300 × 200 (no border) with the
// columns Name and Events (which wants events, field 0) and the rows a and
// b. msg_ask is answered with the events and the selected row; msg_track
// enables mouse tracking.
class EventWindow : public Window {
 public:
  EventWindow() : Window({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", follow_left_top, ViewFlags{});
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
    list->add_column(std::make_unique<EventColumn>(&events_), 0);
    list->add_row(make_row({"a"}));
    list->add_row(make_row({"b"}));
    list_ = dynamic_cast<widgets::ColumnListView*>(add_child(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_track) {
      list_->set_mouse_tracking_enabled(true);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& event : events_) {
      (void)reply.add_string("event", event);
    }
    (void)reply.add_string("selected", name_of(list_->next_selected()));
    (void)message->send_reply(reply);
  }

  static constexpr std::uint32_t msg_track = four_char_code("trak");

 private:
  widgets::ColumnListView* list_ = nullptr;
  std::vector<std::string> events_;
};

TEST(ColumnListViewTest, ColumnsThatWantEventsGetTheMouse) {
  // What is tested: A running window with a list of the columns Name and
  // Events (which wants events) and the rows a and b: the mouse pressed
  // on b in Events, moved and released; moved over a without a button,
  // first without mouse tracking, then with it; pressed on a in Name.
  // Success criteria: The column gets mouse_down() with the row, its
  // field's left edge and the buttons, mouse_moved() while pressed and
  // mouse_up() with the row; without a button only with mouse tracking
  // enabled; a press in another column reaches it not. The press still
  // selects the row.
  // Why it matters: Columns with controls in their fields (check boxes,
  // links) rely on these hooks.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Messenger window = *Looper::run(std::make_unique<EventWindow>());
  // a point of the rows in window coordinates
  auto send = [&](std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", {where.x, titles_height + where.y});
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When
  send(msg_mouse_down, {150, row_height + 5}, 1);
  send(msg_mouse_moved, {160, row_height + 5}, 1);
  send(msg_mouse_up, {160, row_height + 5}, 0);
  send(msg_mouse_moved, {170, 5}, 0);
  EXPECT_TRUE(window.send_message(Message(EventWindow::msg_track)).has_value());
  send(msg_mouse_moved, {171, 5}, 0);
  send(msg_mouse_down, {50, 5}, 1);
  send(msg_mouse_up, {50, 5}, 0);
  Message reply;
  (void)window.send_message(Message(msg_ask), &reply);
  std::vector<std::string> events;
  for (std::int32_t i = 0; auto event = reply.find_string("event", i); i++) {
    events.emplace_back(*event);
  }
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(events,
            (std::vector<std::string>{"down b 115.000000 1", "moved b 160 1",
                                      "up b", "moved a 171 0"}));
  EXPECT_EQ(reply.get_string("selected", ""), "a");
  text::TextSystem::set_default(nullptr);
}

// A column whose mouse_down() removes the row pressed on (a "delete"
// button column).
class RemovingColumn : public widgets::StringColumn {
 public:
  RemovingColumn() : widgets::StringColumn("Delete", 100, 20, 400) {
    set_wants_events(true);
  }

  void mouse_down(widgets::ColumnListView* parent, widgets::Row* row,
                  widgets::Field* /*field*/, gfx::Rect /*field_rect*/,
                  gfx::Point /*point*/, std::int32_t /*buttons*/) override {
    (void)parent->remove_row(row);
  }
};

// A running window with a multiple selection CountingList at 0, 0 of
// 300 × 200 with the columns Name and Delete (a RemovingColumn) and the
// rows a and b. msg_ask is answered with the selection changes, the selected
// row and the rows.
class RemovingWindow : public Window {
 public:
  RemovingWindow() : Window({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<CountingList>();
    list->set_selection_mode(widgets::ListViewType::multiple_selection);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0F, 20.0F, 400.0F),
        0);
    list->add_column(std::make_unique<RemovingColumn>(), 0);
    list->add_row(make_row({"a"}));
    list->add_row(make_row({"b"}));
    list_ = dynamic_cast<CountingList*>(add_child(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("changes", list_->changes());
    (void)reply.add_string("selected", name_of(list_->next_selected()));
    for (const std::string& name : names(*list_)) {
      (void)reply.add_string("row", name);
    }
    (void)message->send_reply(reply);
  }

 private:
  CountingList* list_ = nullptr;
};

TEST(ColumnListViewTest, AColumnMayRemoveTheRowPressedOn) {
  // What is tested: A running window with a multiple selection list of
  // the columns Name and Delete, whose mouse_down() removes the row, and
  // the rows a and b: the mouse pressed and released on b in Delete with
  // Command (which toggles a row); then Down pressed.
  // Success criteria: b is gone and the press toggles nothing, so the
  // selection does not change; Down then starts at the first row, a.
  // Why it matters: The hook may change the list; the press must not go
  // on to select the removed row and keep it as the focus and anchor row
  // (a use after free).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Messenger window = *Looper::run(std::make_unique<RemovingWindow>());
  auto send = [&](std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", {where.x, titles_height + where.y});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32(
        "modifiers",
        static_cast<std::int32_t>(ModifierFlags(Modifier::command).raw()));
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When
  send(msg_mouse_down, {150, row_height + 5}, 1);
  send(msg_mouse_up, {150, row_height + 5}, 0);
  Message after_click;
  (void)window.send_message(Message(msg_ask), &after_click);
  Message down(msg_key_down);
  (void)down.add_string("bytes", std::string(1, keys::down_arrow));
  EXPECT_TRUE(window.send_message(down).has_value());
  Message after_key;
  (void)window.send_message(Message(msg_ask), &after_key);
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  std::vector<std::string> rows;
  for (std::int32_t i = 0; auto row = after_click.find_string("row", i); i++) {
    rows.emplace_back(*row);
  }
  EXPECT_EQ(rows, std::vector<std::string>{"a"});
  EXPECT_EQ(after_click.get_int32("changes", -1), 0);
  EXPECT_EQ(after_click.get_string("selected", ""), "-");
  EXPECT_EQ(after_key.get_string("selected", ""), "a");
  text::TextSystem::set_default(nullptr);
}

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

TEST(ColumnListViewTest, TitlesResizeMoveAndHideColumns) {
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

TEST(ColumnListViewTest, TheMenuOfColumnsShowsAndHidesThem) {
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

TEST(ColumnListViewTest, TheMenuOfColumnsNamesColumnsNotPlaces) {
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

TEST(ColumnListViewTest, StateKeepsTheArrangementOfTheColumns) {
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

TEST(ColumnListViewTest, TheBaseColumnKeepsItsDocumentedDefaults) {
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
                    gfx::Point{1, 1}, 1);
  column.mouse_moved(&list, row, row->get_field(2), gfx::Rect{0, 0, 10, 10},
                     gfx::Point{2, 2}, 1, MouseTransit::inside);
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
  //   add_row() does; at count_rows() it appends. A column not in the list
  //   is shown or hidden by itself.
  // Why it matters: Rows and columns belong to one list; a pointer from
  //   another list must not corrupt this one. A batch is all or nothing and
  //   an index out of range is refused, as by ListView (API consistency
  //   findings 45 and 47; add_rows() skipped the refused row, and an index
  //   out of range appended).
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
  EXPECT_FALSE(other_column->is_visible());
  EXPECT_EQ(names(other), std::vector<std::string>{"x"});
}

TEST(ColumnListViewTest, SettingsAreKeptAndAskedBack) {
  // What is tested: A list in a window with the columns Name and Size and
  //   the rows "b", "a" and "c" (with the collapsed subrow "c1"): its
  //   messages, sorting, status view, column flags, latch width, colors,
  //   fonts and maximum size asked before and after they are set; invoke()
  //   without a message; the focus row set by index; text positions and
  //   field rectangles of shown, hidden and missing rows and columns.
  // Success criteria: Each setting reads back as set and nothing before;
  //   enabling sorting again sorts the rows; a sort column of another list
  //   is ignored. A new status view gives the one it replaces back (API
  //   consistency finding 49; it was destroyed). invoke() without a
  //   message fails. A set color replaces
  //   the palette's until the colors are reset. The text of a field starts
  //   a margin right of its left edge on the baseline; a hidden row or
  //   column has no field.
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

TEST(ColumnListViewTest, KeysStartWithoutAFocusRowAndStepByPages) {
  // What is tested: A single selection list of 300 × 200 with the rows
  //   "r0" to "r19", the keys sent to it directly: Space, Left and Right
  //   without a focus row; Up; the focus put on r1 and Space; Page Down
  //   and Page Up; Enter without a selection after deselect_all(); an
  //   empty key and the key "x"; then the list resized to 250 × 150 and
  //   told that the look changed; then, all rows cleared, Page Down.
  // Success criteria: Without a focus row Space, Left and Right do
  //   nothing; Up starts at the first row and selects it. Space selects the
  //   focus row alone. Page Down moves the focus to the row a page (the
  //   height of the rows' view) further, Page Up back to the first row.
  //   Enter without a selection invokes nothing; other keys change nothing.
  //   The vertical scroll bar follows the new size. On an empty list Page
  //   Down does nothing.
  // Why it matters: Keyboard users start in lists without a focus row and
  //   page through long ones.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  list.set_selection_mode(widgets::ListViewType::single_selection);
  for (int i = 0; i < 20; i++) {
    list.add_row(make_row({"r" + std::to_string(i)}));
  }
  auto key = [&list](char byte) { list.key_down(std::string(1, byte)); };
  const float page = list.scroll_view()->bounds().height();

  // When
  key(keys::space);
  key(keys::left_arrow);
  key(keys::right_arrow);
  const bool no_focus = list.focus_row() == nullptr;
  key(keys::up_arrow);
  const std::string after_up = selected_names(list);
  list.set_focus_row(1);
  key(keys::space);
  const std::string after_space = selected_names(list);
  key(keys::page_down);
  const std::string after_page_down = name_of(list.focus_row());
  key(keys::page_up);
  const std::string after_page_up = name_of(list.focus_row());
  list.deselect_all();
  key(keys::enter);
  list.key_down("");
  key('x');
  const std::string after_others = selected_names(list);
  list.resize_to(250, 150);
  Message look_changed(msg_look_changed);
  list.message_received(&look_changed);
  const gfx::Rect bar = list.child_at(2)->frame();
  list.make_empty();
  key(keys::page_down);

  // Then
  EXPECT_TRUE(no_focus);
  EXPECT_EQ(after_up, "r0");
  EXPECT_EQ(after_space, "r1");
  EXPECT_EQ(
      after_page_down,
      "r" + std::to_string(static_cast<int>((row_height + page) / row_height)));
  EXPECT_EQ(after_page_up, "r0");
  EXPECT_EQ(after_others, "");
  EXPECT_EQ(bar.x1, 250);
  EXPECT_EQ(list.focus_row(), nullptr);
}

TEST(ColumnListViewTest, StateOfUnknownColumnsIsSkipped) {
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

TEST(ColumnListViewTest, ALatchActsOnlyWhereItIsReleased) {
  // What is tested: In a running multiple selection list: the latch of
  //   Row 1 pressed, the mouse moved off it and released there; pressed
  //   again, moved off and back onto it and released; then Row 0 clicked,
  //   Row 2 Shift clicked and Row 0 pressed and released without a
  //   modifier; then a Shift click below the rows.
  // Success criteria: Released off the latch, Row 1 stays collapsed;
  //   released back on it, Row 1 expands. A press on the first of several
  //   selected rows keeps them until the button goes up, which selects the
  //   row alone. A Shift click below the rows keeps the selection.
  // Why it matters: Users cancel a press by moving away; and a selection
  //   of several rows must survive a press that may start dragging them.
  //
  // Given
  RunningList list;
  const gfx::Point latch = {7, titles_height + row_height + (row_height / 2)};
  const gfx::Point away = {100, latch.y};

  // When
  list.mouse(msg_mouse_down, latch, 1);
  list.mouse(msg_mouse_moved, away, 1);
  list.mouse(msg_mouse_up, away, 0);
  const bool expanded_off = list.row1_expanded();
  list.mouse(msg_mouse_down, latch, 1);
  list.mouse(msg_mouse_moved, away, 1);
  list.mouse(msg_mouse_moved, latch, 1);
  list.mouse(msg_mouse_up, latch, 0);
  const bool expanded_back = list.row1_expanded();
  list.click(0);
  list.click(4, Modifier::shift);
  list.click(0);
  list.click(20, Modifier::shift);
  const std::vector<std::string> received = list.received();

  // Then
  EXPECT_FALSE(expanded_off);
  EXPECT_TRUE(expanded_back);
  EXPECT_EQ(received,
            (std::vector<std::string>{
                "s Row 0", "s Row 0,Row 1,Row 1a,Row 1b,Row 2", "s Row 0"}));
}

TEST(ColumnListViewTest, TitlesWithoutAColumnOrFlagsChangeNothing) {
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

TEST(ColumnListViewTest, APlainListDoesNotDragItsRows) {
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

TEST(ColumnListViewTest, SortingFocusAndTitlesHandleTheEdgeCases) {
  // What is tested: A list with the column Name: a field set at -1 and read
  //   at -1, a loose row's field 0 set twice and emptied; the rows "b", one
  //   with an integer field, "a" and two without a field, sorted by Name; the
  //   title view pressed and released on Name with sorting enabled and
  //   disabled; a point above the rows; the text position with all columns
  //   hidden; a list with a fancy border against one with a plain border; then,
  //   in a list of one focus row, the row removed and Up pressed.
  // Success criteria: A field at -1 is not set or found; each set_field()
  //   gives back the field it replaces (API consistency finding 49; Haiku
  //   deleted it). Rows whose field
  //   the sort column does not take sort last, as do rows without it, in
  //   their order. A click on the title turns the order around, but not
  //   with sorting disabled. Above the rows there is no row; without a
  //   visible column there is no text position. A fancy border is one
  //   pixel wider on each side than a plain one. Removing the only row
  //   leaves no focus row, and Up on an empty list does nothing.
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

TEST(ColumnListViewTest, ShiftWithCommandAddsARangeAndShiftAddsASortColumn) {
  // What is tested: In a running multiple selection list: a click on
  //   Row 3, a Command click on Row 5, a Shift Command click on Row 4;
  //   then two Shift clicks on the title Name.
  // Success criteria: Shift with Command adds the range from the anchor
  //   (Row 5) to Row 4 and keeps Row 3. A Shift click on the title sorts
  //   by Name ascending, the second descending.
  // Why it matters: These are the modifiers users know from file
  //   managers for extending a selection and sorting by several columns.
  //
  // Given
  RunningList list;

  // When
  list.click(3);
  list.click(5, Modifier::command);
  list.click(4, Modifier::shift | Modifier::command);
  const std::vector<std::string> received = list.received();
  list.click(-1, Modifier::shift);
  std::vector<std::string> ascending;
  (void)list.received(&ascending);
  list.click(-1, Modifier::shift);
  std::vector<std::string> descending;
  (void)list.received(&descending);

  // Then
  EXPECT_EQ(received, (std::vector<std::string>{"s Row 3", "s Row 3,Row 5",
                                                "s Row 3,Row 4,Row 5"}));
  EXPECT_EQ(ascending, (std::vector<std::string>{"Row 0", "Row 1", "Row 2",
                                                 "Row 3", "Row 4", "Row 5"}));
  EXPECT_EQ(descending, (std::vector<std::string>{"Row 5", "Row 4", "Row 3",
                                                  "Row 2", "Row 1", "Row 0"}));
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

// \a view recorded anew, as a dump.
std::string recorded(View& view) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  view.invalidate();
  return gfx::dump_text(*view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1}));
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

TEST(ColumnListViewTest, ColumnsRemovedWhilePressedAreForgotten) {
  // What is tested: A list with the columns Name, Size and Kind and no
  //   rows, its titles and rows driven directly: the rows drawn; the title
  //   Size pressed, Size removed, the mouse released there; the right edge
  //   of Name pressed, Name removed, the mouse moved and released; then
  //   the titles and the rows told that the colors changed.
  // Success criteria: Empty rows draw no field. A column removed while
  //   its title or edge is pressed is let go: the release sorts nothing
  //   and the move resizes nothing. Other messages pass on to the views'
  //   default handling.
  // Why it matters: Applications change columns at any time, also during
  //   a drag; the titles must not use a column that is gone.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  auto kind =
      std::make_unique<widgets::StringColumn>("Kind", 80.0F, 20.0F, 400.0F);
  widgets::Column* kind_column = kind.get();
  list.add_column(std::move(kind), 2);
  View* titles = list.child_at(1);
  View* rows = list.scroll_view();
  const float y = titles_height / 2;
  Message colors(msg_colors_updated);

  // When
  const std::string empty = recorded(*rows);
  titles->mouse_down({150, y});
  const std::unique_ptr<widgets::Column> size =
      list.remove_column(fixture.size());
  titles->mouse_up({150, y});
  const std::int32_t sorted_after_size = list.count_sort_columns();
  titles->mouse_down({115, y});
  const std::unique_ptr<widgets::Column> name =
      list.remove_column(fixture.name());
  titles->mouse_moved({200, y}, MouseTransit::inside, nullptr);
  titles->mouse_up({200, y});
  titles->message_received(&colors);
  rows->message_received(&colors);

  // Then
  EXPECT_EQ(empty.find("glyphs="), std::string::npos);
  EXPECT_NE(size, nullptr);
  EXPECT_NE(name, nullptr);
  EXPECT_EQ(sorted_after_size, 0);
  EXPECT_EQ(list.count_sort_columns(), 0);
  EXPECT_EQ(list.count_columns(), 1);
  EXPECT_EQ(kind_column->width(), 80);
}

TEST(ColumnListViewTest, AListTakenOutOfItsWindowLetsGoOfThePress) {
  // What is tested: A list in a window with the columns Name (100 wide
  //   after the latch area of 15) and Size and the row a with a subrow, its
  //   titles and rows driven directly: the right edge of Name pressed, the
  //   list taken out of its window and added again without a release, the
  //   mouse moved 45 pixels to the right over the titles; then the latch of
  //   a pressed, the list taken out and added again, the mouse released on
  //   the latch.
  // Success criteria: Name keeps its width of 100 and a stays collapsed.
  // Why it matters: The window drops the mouse capture of a view that
  //   leaves, so the release never reaches it. The titles and the rows kept
  //   the press: a mouse passing over them resized the column, and the next
  //   release toggled the row.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.list();
  list.add_row(make_row({"a", "1"}));
  list.add_row(make_row({"a1", "2"}), list.row_at(0));
  Window* window = list.window();
  View* titles = list.child_at(1);
  View* rows = list.scroll_view();
  const float y = titles_height / 2;
  const auto take_out_and_add = [&list, window] {
    std::unique_ptr<View> taken = list.remove_self();
    (void)window->add_child(std::move(taken));
  };

  // When
  titles->mouse_down({115, y});
  take_out_and_add();
  titles->mouse_moved({160, y}, MouseTransit::inside, nullptr);
  const float width = fixture.name()->width();
  titles->mouse_up({160, y});
  rows->mouse_down({7, row_height / 2});
  take_out_and_add();
  rows->mouse_up({7, row_height / 2});

  // Then
  EXPECT_EQ(width, 100);
  EXPECT_FALSE(list.row_at(0)->is_expanded());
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
