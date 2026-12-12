/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/column_list_view.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t kAsk = four_char_code("ASK ");
constexpr std::uint32_t kSelected = four_char_code("sel ");
constexpr std::uint32_t kInvoked = four_char_code("inv ");

// With the fixed text system: rows of 13 + 4 pixels, titles of 13 + 6.
constexpr float kRow = 17;
constexpr float kTitles = 19;

// A row with the strings of fields 0, 1 ...
std::unique_ptr<widgets::Row> MakeRow(
    std::initializer_list<std::string_view> strings) {
  auto row = std::make_unique<widgets::Row>();
  std::int32_t index = 0;
  for (std::string_view string : strings) {
    row->set_field(std::make_unique<widgets::StringField>(string), index++);
  }
  return row;
}

std::string NameOf(const widgets::Row* row, std::int32_t field = 0) {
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
    names.push_back(NameOf(list.row_at(i, parent)));
  }
  return names;
}

std::string SelectedNames(const widgets::ColumnListView& list) {
  std::string names;
  for (widgets::Row* row = list.current_selection(); row != nullptr;
       row = list.current_selection(row)) {
    names += (names.empty() ? "" : ",") + NameOf(row);
  }
  return names;
}

// A list of 300 × 200 with the columns "Name" (100 pixels, field 0) and
// "Size" (60 pixels, field 1), in a window of 400 × 300.
class ListFixture {
 public:
  ListFixture() : fWindow({0, 0, 400, 300}, "columns") {
    text::TextSystem::set_default(&fText);
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", kFollowLeftTop,
        BViewFlag::Navigable);
    fList = static_cast<widgets::ColumnListView*>(
        fWindow.AddChild(std::move(list)));
    auto name =
        std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f);
    fName = name.get();
    fList->add_column(std::move(name), 0);
    auto size =
        std::make_unique<widgets::StringColumn>("Size", 60.0f, 20.0f, 400.0f);
    fSize = size.get();
    fList->add_column(std::move(size), 1);
  }

  ~ListFixture() { text::TextSystem::set_default(nullptr); }

  widgets::ColumnListView& List() { return *fList; }

  widgets::Column* Name() const { return fName; }

  widgets::Column* Size() const { return fSize; }

 private:
  test::FixedTextSystem fText;
  BWindow fWindow;
  widgets::ColumnListView* fList = nullptr;
  widgets::Column* fName = nullptr;
  widgets::Column* fSize = nullptr;
};

TEST(ColumnListViewTest, RowsFormATreeBelowTheColumns) {
  // What is tested: With the fixed text system: a list with the columns
  // Name (100 pixels) and Size (60), the rows a (with the subrows a1 and
  // a2) and b; a expanded; the Size column moved first and hidden, Name
  // taken out; a taken out, c added and swapped with b, a1 moved below
  // b; then the list cleared.
  // Success criteria: Rows are 17 pixels high and lie one below the
  // other from 0, subrows only while their parent is expanded; row_at(),
  // index_of() and find_parent() find them in the tree and by y. The latch
  // area takes the first 15 pixels; the first visible column of a subrow
  // starts 15 pixels further in; column_at() finds the visible columns by
  // x. A removed row comes back with its subrows; a row cannot be
  // swapped below itself.
  // Why it matters: Every drawing, click and key goes through this
  // geometry of rows and columns.
  //
  // Given
  ListFixture fixture;
  widgets::ColumnListView& list = fixture.List();
  ASSERT_TRUE(list.add_row(MakeRow({"a", "10"})));
  widgets::Row* a = list.row_at(0);
  ASSERT_TRUE(list.add_row(MakeRow({"a1", "1"}), a));
  ASSERT_TRUE(list.add_row(MakeRow({"a2", "2"}), a));
  ASSERT_TRUE(list.add_row(MakeRow({"b", "20"})));
  widgets::Row* a1 = list.row_at(0, a);
  widgets::Row* a2 = list.row_at(1, a);
  widgets::Row* b = list.row_at(1);

  // When
  gfx::Rect collapsedB;
  const bool collapsedA1Shown = list.get_row_rect(a1, nullptr);
  (void)list.get_row_rect(b, &collapsedB);
  list.expand_or_collapse(a, true);
  gfx::Rect expandedA1;
  gfx::Rect expandedB;
  (void)list.get_row_rect(a1, &expandedA1);
  (void)list.get_row_rect(b, &expandedB);
  widgets::Row* parent = nullptr;
  bool parentVisible = false;
  const bool hasParent = list.find_parent(a2, &parent, &parentVisible);
  const bool topHasParent = list.find_parent(b, nullptr, nullptr);
  widgets::Row* atY = list.row_at(gfx::Point{5, 2 * kRow + 1});
  widgets::Row* belowRows = list.row_at(gfx::Point{5, 4 * kRow});
  const std::int32_t indexOfA2 = list.index_of(a2);
  const std::int32_t subrowsOfA = list.count_rows(a);
  const gfx::Rect a1Name = list.get_field_rect(a1, fixture.Name());
  const gfx::Rect a1Size = list.get_field_rect(a1, fixture.Size());
  widgets::Column* atLatch = list.column_at(gfx::Point{10, 0});
  widgets::Column* atSize = list.column_at(gfx::Point{120, 0});
  list.move_column(fixture.Size(), 0);
  const gfx::Rect movedA1Size = list.get_field_rect(a1, fixture.Size());
  list.set_column_visible(fixture.Size(), false);
  widgets::Column* afterHiding = list.column_at(gfx::Point{20, 0});
  std::unique_ptr<widgets::Column> removedColumn =
      list.remove_column(fixture.Name());
  std::unique_ptr<widgets::Row> removedA = list.remove_row(a);
  ASSERT_TRUE(list.add_row(MakeRow({"c", "30"})));
  const bool swapped = list.swap_rows(0, 1);
  const std::vector<std::string> afterSwap = names(list);
  ASSERT_TRUE(list.add_row(std::move(removedA), 0));
  widgets::Row* again = list.row_at(0);
  const std::int32_t subrowsAgain = list.count_rows(again);
  const bool swappedBelowItself = list.swap_rows(0, 0, nullptr, again);
  const bool movedSubrow = list.swap_rows(1, 0, nullptr, again);
  const std::vector<std::string> afterSubrowSwap = names(list, again);
  const std::string againName = NameOf(again);
  list.clear();

  // Then
  EXPECT_FALSE(collapsedA1Shown);
  EXPECT_EQ(collapsedB.y0, kRow);
  EXPECT_EQ(collapsedB.y1, 2 * kRow);
  EXPECT_EQ(expandedA1.y0, kRow);
  EXPECT_EQ(expandedB.y0, 3 * kRow);
  EXPECT_EQ(atY, a2);
  EXPECT_EQ(belowRows, nullptr);
  EXPECT_EQ(indexOfA2, 1);
  EXPECT_EQ(subrowsOfA, 2);
  EXPECT_TRUE(hasParent);
  EXPECT_EQ(parent, a);
  EXPECT_TRUE(parentVisible);
  EXPECT_FALSE(topHasParent);
  EXPECT_EQ(a1Name, (gfx::Rect{30, kRow, 115, 2 * kRow}));
  EXPECT_EQ(a1Size, (gfx::Rect{115, kRow, 175, 2 * kRow}));
  EXPECT_EQ(atLatch, nullptr);
  EXPECT_EQ(atSize, fixture.Size());
  EXPECT_EQ(movedA1Size, (gfx::Rect{30, kRow, 75, 2 * kRow}));
  EXPECT_EQ(afterHiding, fixture.Name());
  ASSERT_NE(removedColumn, nullptr);
  EXPECT_EQ(removedColumn->logical_field_num(), 0);
  EXPECT_EQ(list.count_columns(), 1);
  EXPECT_TRUE(swapped);
  EXPECT_EQ(afterSwap, (std::vector<std::string>{"c", "b"}));
  EXPECT_EQ(againName, "a");
  EXPECT_EQ(subrowsAgain, 2);
  EXPECT_FALSE(swappedBelowItself);
  EXPECT_TRUE(movedSubrow);
  EXPECT_EQ(afterSubrowSwap, (std::vector<std::string>{"c", "a2"}));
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
  widgets::ColumnListView& list = fixture.List();
  const std::pair<const char*, const char*> rows[] = {
      {"b", "2"}, {"A", "3"}, {"c", "1"}, {"a", "1"}};
  for (const auto& [name, size] : rows) {
    ASSERT_TRUE(list.add_row(MakeRow({name, size})));
  }
  widgets::Row* b = list.row_at(0);
  ASSERT_TRUE(list.add_row(MakeRow({"z", "0"}), b));
  ASSERT_TRUE(list.add_row(MakeRow({"y", "0"}), b));

  // When
  list.set_sort_column(fixture.Name(), false, true);
  const std::vector<std::string> byName = names(list);
  const std::vector<std::string> subrows = names(list, b);
  list.set_sort_column(fixture.Size(), false, false);
  const std::vector<std::string> bySize = names(list);
  list.set_sort_column(fixture.Name(), true, true);
  const std::vector<std::string> bySizeAndName = names(list);
  ASSERT_TRUE(list.add_row(MakeRow({"d", "2"}), 0));
  ASSERT_TRUE(list.add_row(MakeRow({"e"})));
  const std::vector<std::string> afterAdding = names(list);
  widgets::Row* a = list.row_at(3);
  a->set_field(std::make_unique<widgets::StringField>("f"), 0);
  list.update_row(a);
  const std::vector<std::string> afterUpdate = names(list);
  const std::int32_t sortColumns = list.count_sort_columns();
  const bool sizeAscending = list.is_sort_ascending(list.sort_column_at(0));
  list.clear_sort_columns();
  ASSERT_TRUE(list.add_row(MakeRow({"g", "9"})));
  list.set_sorting_enabled(false);
  ASSERT_TRUE(list.add_row(MakeRow({"h", "9"}), 0));

  // Then
  EXPECT_EQ(byName, (std::vector<std::string>{"A", "a", "b", "c"}));
  EXPECT_EQ(subrows, (std::vector<std::string>{"y", "z"}));
  EXPECT_EQ(bySize, (std::vector<std::string>{"A", "b", "a", "c"}));
  EXPECT_EQ(bySizeAndName, (std::vector<std::string>{"A", "b", "a", "c"}));
  EXPECT_EQ(afterAdding,
            (std::vector<std::string>{"A", "b", "d", "a", "c", "e"}));
  EXPECT_EQ(afterUpdate,
            (std::vector<std::string>{"A", "b", "d", "c", "f", "e"}));
  EXPECT_EQ(sortColumns, 2);
  EXPECT_FALSE(sizeAscending);
  EXPECT_EQ(names(list),
            (std::vector<std::string>{"h", "A", "b", "d", "c", "f", "e", "g"}));
}

// A ColumnListView that counts selection_changed().
class CountingList : public widgets::ColumnListView {
 public:
  CountingList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                kFollowLeftTop, BViewFlags{}) {}

  void selection_changed() override {
    fChanges++;
    widgets::ColumnListView::selection_changed();
  }

  int Changes() const { return fChanges; }

 private:
  int fChanges = 0;
};

TEST(ColumnListViewTest, OnlyVisibleRowsAreSelected) {
  // What is tested: A multiple selection list of the rows r0 to r3, r1
  // with the subrow r1a (expanded): r0, r1a and r3 added to the
  // selection and r3 again; r1 collapsed; r3 deselected; the selection
  // mode set to single, then r2 added; r2 made the focus row and
  // removed; r1a added to the selection while hidden; the list cleared.
  // Success criteria: current_selection() goes through the selection in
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
  BWindow window({0, 0, 400, 300}, "columns");
  auto& list = static_cast<CountingList&>(
      *window.AddChild(std::make_unique<CountingList>()));
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
      0);
  for (const char* name : {"r0", "r1", "r2", "r3"}) {
    ASSERT_TRUE(list.add_row(MakeRow({name})));
  }
  widgets::Row* r1 = list.row_at(1);
  ASSERT_TRUE(list.add_row(MakeRow({"r1a"}), r1));
  widgets::Row* r1a = list.row_at(0, r1);
  list.expand_or_collapse(r1, true);

  // When
  list.add_to_selection(list.row_at(0));
  list.add_to_selection(list.row_at(3));
  list.add_to_selection(r1a);
  list.add_to_selection(list.row_at(3));
  const std::string selected = SelectedNames(list);
  const int changesAfterSelecting = list.Changes();
  list.expand_or_collapse(r1, false);
  const std::string afterCollapse = SelectedNames(list);
  list.deselect(list.row_at(3));
  list.set_selection_mode(widgets::ListViewType::single_selection);
  const std::string single = SelectedNames(list);
  list.add_to_selection(list.row_at(2));
  const std::string replaced = SelectedNames(list);
  list.set_focus_row(list.row_at(2));
  std::unique_ptr<widgets::Row> removed = list.remove_row(list.row_at(2));
  const std::string afterRemove = SelectedNames(list);
  const std::string focusAfterRemove = NameOf(list.focus_row());
  list.add_to_selection(r1a);
  const std::string hidden = SelectedNames(list);
  list.add_to_selection(list.row_at(0));
  const int changesBeforeClear = list.Changes();
  list.clear();

  // Then
  EXPECT_EQ(selected, "r0,r1a,r3");
  EXPECT_EQ(changesAfterSelecting, 3);
  EXPECT_EQ(afterCollapse, "r0,r3");
  EXPECT_EQ(single, "r0");
  EXPECT_EQ(replaced, "r2");
  ASSERT_NE(removed, nullptr);
  EXPECT_FALSE(removed->is_selected());
  EXPECT_EQ(afterRemove, "");
  EXPECT_EQ(focusAfterRemove, "r3");
  EXPECT_EQ(hidden, "");
  EXPECT_EQ(changesBeforeClear, 8);
  EXPECT_EQ(list.Changes(), 9);
  EXPECT_EQ(list.current_selection(), nullptr);
  EXPECT_EQ(list.focus_row(), nullptr);
  text::TextSystem::set_default(nullptr);
}

// A list that records each change of the selection and each invocation
// as "s" or "i" followed by the selected names, when they happen.
class RecordingList : public widgets::ColumnListView {
 public:
  RecordingList(gfx::Rect frame, std::vector<std::string>* records)
      : widgets::ColumnListView(frame, "list", kFollowLeftTop,
                                BViewFlag::Navigable, BBorderStyle::None,
                                false),
        fRecords(records) {}

  void selection_changed() override {
    fRecords->push_back("s " + SelectedNames(*this));
    widgets::ColumnListView::selection_changed();
  }

  void item_invoked() override {
    fRecords->push_back("i " + SelectedNames(*this));
    widgets::ColumnListView::item_invoked();
  }

  // Records "d <row> <selected> <x>,<y>"; drags all rows but "Row 5".
  bool initiate_drag(gfx::Point where, bool wasSelected) override {
    widgets::Row* row = row_at(where);
    drags.push_back("d " + NameOf(row) + (wasSelected ? " 1 " : " 0 ") +
                    std::to_string(static_cast<int>(where.x)) + "," +
                    std::to_string(static_cast<int>(where.y)));
    return NameOf(row) != "Row 5";
  }

  // Records "m <row> <paths>", then lets the message go on.
  void message_dropped(Message* message, gfx::Point where) override {
    std::string record = "m " + NameOf(row_at(where));
    for (std::int32_t i = 0; auto path = message->find_string("paths", i);
         i++) {
      record += " " + std::string(*path);
    }
    drags.push_back(record);
    widgets::ColumnListView::message_dropped(message, where);
  }

  std::vector<std::string> drags;

 private:
  std::vector<std::string>* fRecords;
};

// A window with a RecordingList at 0, 0 of 300 × height (no border, no
// horizontal scroll bar), multiple selection, the column Name, the rows
// "Row 0" to "Row 5" and below Row 1 "Row 1a" and "Row 1b" (collapsed). It
// counts the selection (kSelected) and invocation (kInvoked) messages and
// answers kAsk with the records, the count, the names of the top level
// rows and the scroll offset.
class ListWindow : public BWindow {
 public:
  explicit ListWindow(float height) : BWindow({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<RecordingList>(gfx::Rect{0, 0, 300, height},
                                                &fRecords);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
        0);
    for (int i = 0; i < 6; i++) {
      list->add_row(MakeRow({"Row " + std::to_string(i)}));
    }
    widgets::Row* row1 = list->row_at(1);
    list->add_row(MakeRow({"Row 1a"}), row1);
    list->add_row(MakeRow({"Row 1b"}), row1);
    list->set_selection_message(std::make_unique<Message>(kSelected));
    list->set_invocation_message(std::make_unique<Message>(kInvoked));
    recording_ = list.get();
    fList = static_cast<widgets::ColumnListView*>(AddChild(std::move(list)));
    fList->MakeFocus(true);
  }

  void message_received(Message* message) override {
    if (message->what == kSelected || message->what == kInvoked) {
      fMessages++;
      return;
    }
    if (message->what == msg_simple_data) {
      // a drop the list passed on
      recording_->drags.push_back(
          "w " + std::string(message->get_string("paths", "")));
      return;
    }
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    for (const std::string& record : fRecords) {
      (void)reply.add_string("received", record);
    }
    (void)reply.add_int32("messages", fMessages);
    for (const std::string& name : names(*fList)) {
      (void)reply.add_string("name", name);
    }
    (void)reply.add_float("scroll", fList->scroll_view()->Bounds().y0);
    for (const std::string& drag : recording_->drags) {
      (void)reply.add_string("drag", drag);
    }
    (void)message->send_reply(reply);
  }

 private:
  RecordingList* recording_ = nullptr;
  widgets::ColumnListView* fList = nullptr;
  std::vector<std::string> fRecords;
  std::int32_t fMessages = 0;
};

// A running ListWindow, activated, with a ManualClock and the fixed text
// system for the duration of a test.
class RunningList {
 public:
  explicit RunningList(float height = 200) {
    Clock::set_default(&fClock);
    text::TextSystem::set_default(&fText);
    fWindow = *Looper::run(std::make_unique<ListWindow>(height));
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(fWindow.send_message(activated).has_value());
  }

  ~RunningList() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }

  void Key(char byte, BModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             BModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  // A click at \a x into visible row \a row (-1: the titles).
  void Click(std::int32_t row, BModifierFlags modifiers = {}, float x = 50) {
    const gfx::Point where = {
        x, row < 0 ? kTitles / 2
                   : kTitles + static_cast<float>(row) * kRow + kRow / 2};
    Mouse(msg_mouse_down, where, 1, modifiers);
    Mouse(msg_mouse_up, where, 0, modifiers);
    // the window must have seen the click before the time moves on
    Message reply;
    (void)fWindow.send_message(Message(kAsk), &reply);
    fClock.advance(1s);
  }

  // A press on visible row \a row, moved down by \a moves one after the
  // other with the button down, and released.
  void Drag(std::int32_t row, std::initializer_list<float> moves) {
    const gfx::Point where = {
        50, kTitles + static_cast<float>(row) * kRow + kRow / 2};
    Mouse(msg_mouse_down, where, 1);
    gfx::Point to = where;
    for (float move : moves) {
      to.y = where.y + move;
      Mouse(msg_mouse_moved, to, 1);
    }
    Mouse(msg_mouse_up, to, 0);
    Message reply;
    (void)fWindow.send_message(Message(kAsk), &reply);
    fClock.advance(1s);
  }

  // Files dropped from another application at \a where.
  void DropFiles(gfx::Point where,
                 std::initializer_list<std::string_view> paths) {
    auto event = [this, where](std::uint32_t what, std::string_view path = {}) {
      Message message(what);
      (void)message.add_point("where", where);
      if (!path.empty()) {
        (void)message.add_string("path", path);
      }
      EXPECT_TRUE(fWindow.send_message(message).has_value());
    };
    event(msg_drop_begin);
    event(msg_drop_position);
    for (std::string_view path : paths) {
      event(msg_drop_file, path);
    }
    event(msg_drop_complete);
  }

  // The drag records of the list.
  std::vector<std::string> Drags() {
    Message reply;
    (void)fWindow.send_message(Message(kAsk), &reply);
    std::vector<std::string> drags;
    for (std::int32_t i = 0; auto drag = reply.find_string("drag", i); i++) {
      drags.emplace_back(*drag);
    }
    return drags;
  }

  // The records so far, the top level names and the scroll offset; each
  // record must have sent its message.
  std::vector<std::string> Received(std::vector<std::string>* names = nullptr,
                                    float* scroll = nullptr) {
    // the list posts its messages to the window: the first answer may
    // come before them
    Message reply;
    (void)fWindow.send_message(Message(kAsk), &reply);
    (void)fWindow.send_message(Message(kAsk), &reply);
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
  ManualClock fClock;
  test::FixedTextSystem fText;
  Messenger fWindow;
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
  list.Click(0);
  list.Click(2, BModifier::Shift);
  list.Click(1, BModifier::Command);
  list.Click(1, {}, 7);
  list.Click(2);
  list.Click(1, {}, 7);
  const gfx::Point row3 = {50, kTitles + 3 * kRow + kRow / 2};
  list.Mouse(msg_mouse_down, row3, 1);
  list.Mouse(msg_mouse_up, row3, 0);
  list.Mouse(msg_mouse_down, row3, 1);
  list.Mouse(msg_mouse_up, row3, 0);
  list.Click(7);
  std::vector<std::string> ascending;
  (void)list.Received(&ascending);
  list.Click(-1);
  std::vector<std::string> sortedOnce;
  (void)list.Received(&sortedOnce);
  list.Click(-1);
  std::vector<std::string> sortedTwice;
  const std::vector<std::string> received = list.Received(&sortedTwice);

  // Then
  EXPECT_EQ(received, (std::vector<std::string>{
                          "s Row 0", "s Row 0,Row 1,Row 2", "s Row 0,Row 2",
                          "s Row 1a", "s ", "s Row 3", "i Row 3", "s "}));
  EXPECT_EQ(sortedOnce, ascending);
  EXPECT_EQ(sortedTwice, (std::vector<std::string>{"Row 5", "Row 4", "Row 3",
                                                   "Row 2", "Row 1", "Row 0"}));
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
  list.Click(0);
  list.Click(2, BModifier::Command);

  // When
  list.Drag(2, {3, 12, 30});
  list.Click(2);
  list.Drag(4, {12});
  list.Click(3);
  list.Click(5, BModifier::Command);
  list.Drag(5, {-12});
  list.DropFiles({50, kTitles + kRow + kRow / 2}, {"/home/a.zip"});
  list.DropFiles({50, kTitles + 7 * kRow}, {"/home/b.zip"});
  const std::vector<std::string> drags = list.Drags();
  const std::vector<std::string> received = list.Received();

  // Then
  const std::string row2 =
      std::to_string(static_cast<int>(2 * kRow + kRow / 2));
  const std::string row4 =
      std::to_string(static_cast<int>(4 * kRow + kRow / 2));
  const std::string row5 =
      std::to_string(static_cast<int>(5 * kRow + kRow / 2));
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
  RunningList list(kTitles + 4 * kRow);

  // When
  list.Key(keys::kDownArrow);
  list.Key(keys::kDownArrow, BModifier::Shift);
  list.Key(keys::kEnd);
  float atEnd = 0;
  (void)list.Received(nullptr, &atEnd);
  list.Key(keys::kHome);
  float atHome = -1;
  (void)list.Received(nullptr, &atHome);
  list.Key(keys::kDownArrow);
  list.Key(keys::kRightArrow);
  list.Key(keys::kRightArrow);
  list.Key(keys::kLeftArrow);
  list.Key(keys::kLeftArrow);
  list.Key(keys::kDownArrow, BModifier::Control);
  list.Key(keys::kSpace);
  list.Key(keys::kEnter);
  list.Key(keys::kPageDown);
  const std::vector<std::string> received = list.Received();

  // Then
  EXPECT_EQ(atEnd, 6 * kRow - 4 * kRow);
  EXPECT_EQ(atHome, 0);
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
  BWindow window({0, 0, 400, 300}, "columns");
  auto& list = static_cast<widgets::ColumnListView&>(
      *window.AddChild(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 100}, "list", kFollowLeftTop, BViewFlags{})));
  list.add_column(
      std::make_unique<widgets::StringColumn>("Name", 200.0f, 20.0f, 400.0f),
      0);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Size", 200.0f, 20.0f, 400.0f),
      1);
  for (int i = 0; i < 10; i++) {
    ASSERT_TRUE(list.add_row(MakeRow({"r" + std::to_string(i), "1"})));
  }
  BView* rows = list.scroll_view();
  BView* titles = list.FindView("titles");
  ASSERT_NE(titles, nullptr);

  // When
  float verticalMax = 0;
  float horizontalMax = 0;
  rows->ScrollBar(BOrientation::Vertical)->get_range(nullptr, &verticalMax);
  rows->ScrollBar(BOrientation::Horizontal)->get_range(nullptr, &horizontalMax);
  const float rowsHeight = rows->Bounds().height();
  const float rowsWidth = rows->Bounds().width();
  rows->ScrollTo({30, 20});
  const float titlesLeft = titles->Bounds().x0;
  std::vector<widgets::Row*> all;
  for (std::int32_t i = 1; i < list.count_rows(); i++) {
    all.push_back(list.row_at(i));
  }
  const std::vector<std::unique_ptr<widgets::Row>> removed =
      list.remove_rows(all);
  float verticalAfter = -1;
  rows->ScrollBar(BOrientation::Vertical)->get_range(nullptr, &verticalAfter);

  // Then
  EXPECT_EQ(verticalMax, 10 * kRow - rowsHeight);
  EXPECT_EQ(horizontalMax, 15 + 400 - rowsWidth);
  EXPECT_EQ(titlesLeft, 30);
  EXPECT_EQ(removed.size(), 9u);
  EXPECT_EQ(verticalAfter, 0);
  EXPECT_EQ(rows->Bounds().y0, 0);
  text::TextSystem::set_default(nullptr);
}

// A column that records the mouse hooks it gets.
class EventColumn : public widgets::StringColumn {
 public:
  explicit EventColumn(std::vector<std::string>* events)
      : widgets::StringColumn("Events", 100, 20, 400), fEvents(events) {
    set_wants_events(true);
  }

  void mouse_down(widgets::ColumnListView*, widgets::Row* row, widgets::Field*,
                  gfx::Rect fieldRect, gfx::Point,
                  std::int32_t buttons) override {
    fEvents->push_back("down " + NameOf(row) + " " +
                       std::to_string(fieldRect.x0) + " " +
                       std::to_string(buttons));
  }

  void mouse_moved(widgets::ColumnListView*, widgets::Row* row, widgets::Field*,
                   gfx::Rect, gfx::Point point, std::int32_t buttons,
                   BMouseTransit) override {
    fEvents->push_back("moved " + NameOf(row) + " " +
                       std::to_string(int(point.x)) + " " +
                       std::to_string(buttons));
  }

  void mouse_up(widgets::ColumnListView*, widgets::Row* row,
                widgets::Field*) override {
    fEvents->push_back("up " + NameOf(row));
  }

 private:
  std::vector<std::string>* fEvents;
};

// A running window with a list at 0, 0 of 300 × 200 (no border) with the
// columns Name and Events (which wants events, field 0) and the rows a and
// b. kAsk is answered with the events and the selected row; kTrack enables
// mouse tracking.
class EventWindow : public BWindow {
 public:
  EventWindow() : BWindow({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", kFollowLeftTop, BViewFlags{});
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
        0);
    list->add_column(std::make_unique<EventColumn>(&fEvents), 0);
    list->add_row(MakeRow({"a"}));
    list->add_row(MakeRow({"b"}));
    fList = static_cast<widgets::ColumnListView*>(AddChild(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what == kTrack) {
      fList->set_mouse_tracking_enabled(true);
      return;
    }
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    for (const std::string& event : fEvents) {
      (void)reply.add_string("event", event);
    }
    (void)reply.add_string("selected", NameOf(fList->current_selection()));
    (void)message->send_reply(reply);
  }

  static constexpr std::uint32_t kTrack = four_char_code("trak");

 private:
  widgets::ColumnListView* fList = nullptr;
  std::vector<std::string> fEvents;
};

TEST(ColumnListViewTest, ColumnsThatWantEventsGetTheMouse) {
  // What is tested: A running window with a list of the columns Name and
  // Events (which wants events) and the rows a and b: the mouse pressed
  // on b in Events, moved and released; moved over a without a button,
  // first without mouse tracking, then with it; pressed on a in Name.
  // Success criteria: The column gets MouseDown() with the row, its
  // field's left edge and the buttons, MouseMoved() while pressed and
  // MouseUp() with the row; without a button only with mouse tracking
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
    (void)message.add_point("where", {where.x, kTitles + where.y});
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When
  send(msg_mouse_down, {150, kRow + 5}, 1);
  send(msg_mouse_moved, {160, kRow + 5}, 1);
  send(msg_mouse_up, {160, kRow + 5}, 0);
  send(msg_mouse_moved, {170, 5}, 0);
  EXPECT_TRUE(window.send_message(Message(EventWindow::kTrack)).has_value());
  send(msg_mouse_moved, {171, 5}, 0);
  send(msg_mouse_down, {50, 5}, 1);
  send(msg_mouse_up, {50, 5}, 0);
  Message reply;
  (void)window.send_message(Message(kAsk), &reply);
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

// A column whose MouseDown() removes the row pressed on (a "delete"
// button column).
class RemovingColumn : public widgets::StringColumn {
 public:
  RemovingColumn() : widgets::StringColumn("Delete", 100, 20, 400) {
    set_wants_events(true);
  }

  void mouse_down(widgets::ColumnListView* parent, widgets::Row* row,
                  widgets::Field*, gfx::Rect, gfx::Point,
                  std::int32_t) override {
    (void)parent->remove_row(row);
  }
};

// A running window with a multiple selection CountingList at 0, 0 of
// 300 × 200 with the columns Name and Delete (a RemovingColumn) and the
// rows a and b. kAsk is answered with the selection changes, the selected
// row and the rows.
class RemovingWindow : public BWindow {
 public:
  RemovingWindow() : BWindow({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<CountingList>();
    list->set_selection_mode(widgets::ListViewType::multiple_selection);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
        0);
    list->add_column(std::make_unique<RemovingColumn>(), 0);
    list->add_row(MakeRow({"a"}));
    list->add_row(MakeRow({"b"}));
    fList = static_cast<CountingList*>(AddChild(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    (void)reply.add_int32("changes", fList->Changes());
    (void)reply.add_string("selected", NameOf(fList->current_selection()));
    for (const std::string& name : names(*fList)) {
      (void)reply.add_string("row", name);
    }
    (void)message->send_reply(reply);
  }

 private:
  CountingList* fList = nullptr;
};

TEST(ColumnListViewTest, AColumnMayRemoveTheRowPressedOn) {
  // What is tested: A running window with a multiple selection list of
  // the columns Name and Delete, whose MouseDown() removes the row, and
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
    (void)message.add_point("where", {where.x, kTitles + where.y});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32(
        "modifiers",
        static_cast<std::int32_t>(BModifierFlags(BModifier::Command).raw()));
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When
  send(msg_mouse_down, {150, kRow + 5}, 1);
  send(msg_mouse_up, {150, kRow + 5}, 0);
  Message afterClick;
  (void)window.send_message(Message(kAsk), &afterClick);
  Message down(msg_key_down);
  (void)down.add_string("bytes", std::string(1, keys::kDownArrow));
  EXPECT_TRUE(window.send_message(down).has_value());
  Message afterKey;
  (void)window.send_message(Message(kAsk), &afterKey);
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  std::vector<std::string> rows;
  for (std::int32_t i = 0; auto row = afterClick.find_string("row", i); i++) {
    rows.emplace_back(*row);
  }
  EXPECT_EQ(rows, std::vector<std::string>{"a"});
  EXPECT_EQ(afterClick.get_int32("changes", -1), 0);
  EXPECT_EQ(afterClick.get_string("selected", ""), "-");
  EXPECT_EQ(afterKey.get_string("selected", ""), "a");
  text::TextSystem::set_default(nullptr);
}

// A running window with a list at 0, 0 of 300 × 200 (no border, no
// horizontal scroll bar) with the columns Name (100 pixels), Size (60) and
// Kind (80), each at least 20 wide, and the rows b/10/x and a/1/y. kAsk is
// answered with each column as "name width" (or "name hidden") in order,
// the number of sort columns and the number of popups; kFlags sets the
// column flags.
class TitleWindow : public BWindow {
 public:
  TitleWindow() : BWindow({0, 0, 400, 300}, "columns") {
    auto list = std::make_unique<widgets::ColumnListView>(
        gfx::Rect{0, 0, 300, 200}, "list", kFollowLeftTop, BViewFlag::Navigable,
        BBorderStyle::None, false);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
        0);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Size", 60.0f, 20.0f, 400.0f),
        1);
    list->add_column(
        std::make_unique<widgets::StringColumn>("Kind", 80.0f, 20.0f, 400.0f),
        2);
    list->add_row(MakeRow({"b", "10", "x"}));
    list->add_row(MakeRow({"a", "1", "y"}));
    fList = static_cast<widgets::ColumnListView*>(AddChild(std::move(list)));
  }

  void message_received(Message* message) override {
    if (message->what == kFlags) {
      fList->set_column_flags(widgets::ColumnFlags::from_raw(
          static_cast<std::uint32_t>(message->get_int32("flags", 0))));
      return;
    }
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    for (std::int32_t i = 0; i < fList->count_columns(); i++) {
      const widgets::Column* column = fList->column_at(i);
      std::string name;
      column->get_column_name(&name);
      (void)reply.add_string(
          "column", name + " " +
                        (column->is_visible()
                             ? std::to_string(static_cast<int>(column->width()))
                             : std::string("hidden")));
    }
    (void)reply.add_int32("sorted", fList->count_sort_columns());
    (void)reply.add_int32("popups", CountPopups());
    (void)message->send_reply(reply);
  }

  static constexpr std::uint32_t kFlags = four_char_code("flgs");

 private:
  widgets::ColumnListView* fList = nullptr;
};

// A running TitleWindow with a ManualClock and the fixed text system.
class RunningTitles {
 public:
  RunningTitles() {
    Clock::set_default(&fClock);
    text::TextSystem::set_default(&fText);
    fWindow = *Looper::run(std::make_unique<TitleWindow>());
  }

  ~RunningTitles() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  // Pressed at x on the titles, moved to \a to and released there.
  void Drag(float x, gfx::Point to) {
    Mouse(msg_mouse_down, {x, kTitles / 2}, 1);
    Mouse(msg_mouse_moved, to, 1);
    Mouse(msg_mouse_up, to, 0);
    // the window must have seen the drag before the time moves on
    (void)Columns();
    fClock.advance(1s);
  }

  void Key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void SetFlags(widgets::ColumnFlags flags) {
    Message message(TitleWindow::kFlags);
    (void)message.add_int32("flags", static_cast<std::int32_t>(flags.raw()));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  std::vector<std::string> Columns(std::int32_t* sorted = nullptr,
                                   std::int32_t* popups = nullptr) {
    Message reply;
    (void)fWindow.send_message(Message(kAsk), &reply);
    (void)fWindow.send_message(Message(kAsk), &reply);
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
  ManualClock fClock;
  test::FixedTextSystem fText;
  Messenger fWindow;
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
  titles.Drag(115, {145, kTitles / 2});
  const std::vector<std::string> wider = titles.Columns();
  titles.Drag(145, {0, kTitles / 2});
  const std::vector<std::string> narrowest = titles.Columns();
  titles.Drag(35, {125, kTitles / 2});
  const float sizeEdge = 15 + 110 + 60;
  titles.Mouse(msg_mouse_down, {sizeEdge, kTitles / 2}, 1);
  titles.Mouse(msg_mouse_up, {sizeEdge, kTitles / 2}, 0);
  titles.Mouse(msg_mouse_down, {sizeEdge, kTitles / 2}, 1);
  titles.Mouse(msg_mouse_up, {sizeEdge, kTitles / 2}, 0);
  const std::vector<std::string> fitted = titles.Columns();
  // Name 15–125, Size 125–169 (middle 147), Kind 169–249
  titles.Drag(200, {150, kTitles / 2});
  const std::vector<std::string> notPast = titles.Columns();
  titles.Drag(200, {140, kTitles / 2});
  std::int32_t sortedAfterMove = -1;
  const std::vector<std::string> moved = titles.Columns(&sortedAfterMove);
  // Name 15–125, Kind 125–205, Size 205–249
  titles.Drag(230, {230, 120});
  const std::vector<std::string> hidden = titles.Columns();
  titles.Drag(50, {50, kTitles / 2});
  std::int32_t sortedAfterClick = -1;
  (void)titles.Columns(&sortedAfterClick);

  // Then
  EXPECT_EQ(wider,
            (std::vector<std::string>{"Name 130", "Size 60", "Kind 80"}));
  EXPECT_EQ(narrowest,
            (std::vector<std::string>{"Name 20", "Size 60", "Kind 80"}));
  EXPECT_EQ(fitted,
            (std::vector<std::string>{"Name 110", "Size 44", "Kind 80"}));
  EXPECT_EQ(notPast, fitted);
  EXPECT_EQ(moved,
            (std::vector<std::string>{"Name 110", "Kind 80", "Size 44"}));
  EXPECT_EQ(sortedAfterMove, 0);
  EXPECT_EQ(hidden,
            (std::vector<std::string>{"Name 110", "Kind 80", "Size hidden"}));
  EXPECT_EQ(sortedAfterClick, 1);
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
    titles.Mouse(msg_mouse_down, {50, kTitles / 2}, 2);
    titles.Mouse(msg_mouse_up, {50, kTitles / 2}, 0);
    (void)titles.Columns(nullptr, popups);
    titles.Key(keys::kDownArrow);
    titles.Key(keys::kEnter);
    return titles.Columns();
  };
  std::int32_t opened = 0;
  const std::vector<std::string> hidden = choose(&opened);
  std::int32_t closed = -1;
  (void)titles.Columns(nullptr, &closed);
  const std::vector<std::string> shown = choose(nullptr);
  titles.SetFlags(widgets::ColumnFlag::move | widgets::ColumnFlag::resize);
  titles.Mouse(msg_mouse_down, {50, kTitles / 2}, 2);
  titles.Mouse(msg_mouse_up, {50, kTitles / 2}, 0);
  std::int32_t withoutFlag = -1;
  (void)titles.Columns(nullptr, &withoutFlag);

  // Then
  EXPECT_EQ(opened, 1);
  EXPECT_EQ(closed, 0);
  EXPECT_EQ(hidden,
            (std::vector<std::string>{"Name 100", "Size hidden", "Kind 80"}));
  EXPECT_EQ(shown,
            (std::vector<std::string>{"Name 100", "Size 60", "Kind 80"}));
  EXPECT_EQ(withoutFlag, 0);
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
      std::make_unique<widgets::StringColumn>("Kind", 80.0f, 20.0f, 400.0f);
  widgets::Column* firstKind = kind.get();
  first.List().add_column(std::move(kind), 2);
  first.List().move_column(firstKind, 0);
  firstKind->set_width(50);
  first.List().set_column_visible(first.Size(), false);
  first.List().set_sort_column(first.Name(), false, false);
  Message state;

  ListFixture second;
  widgets::ColumnListView& list = second.List();
  list.add_column(
      std::make_unique<widgets::StringColumn>("Kind", 80.0f, 20.0f, 400.0f), 2);
  list.add_column(
      std::make_unique<widgets::StringColumn>("Other", 70.0f, 20.0f, 400.0f),
      7);
  list.set_sort_column(list.column_at(2), false, true);
  ASSERT_TRUE(list.add_row(MakeRow({"a", "1", "z"})));
  ASSERT_TRUE(list.add_row(MakeRow({"b", "22", "y"})));
  ASSERT_TRUE(
      list.add_row(MakeRow({"abcdef", "333", "xxxxxx"}), list.row_at(0)));

  // When
  first.List().save_state(&state);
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
  const bool ascending = list.is_sort_ascending(list.sort_column_at(0));
  list.set_column_visible(second.Size(), true);
  list.resize_all_columns_to_preferred();

  // Then
  EXPECT_EQ(columns, (std::vector<std::string>{"Kind 50", "Name 100",
                                               "Size hidden", "Other 70"}));
  EXPECT_EQ(list.count_sort_columns(), 1);
  EXPECT_EQ(list.sort_column_at(0), second.Name());
  EXPECT_FALSE(ascending);
  EXPECT_EQ(rows, (std::vector<std::string>{"b", "a"}));
  EXPECT_EQ(list.column_at(0)->width(), 6 * 7 + 16 + 15);
  EXPECT_EQ(list.column_at(1)->width(), 6 * 7 + 16);
  EXPECT_EQ(list.column_at(2)->width(), 4 * 7 + 16);
  EXPECT_EQ(list.column_at(3)->width(), 5 * 7 + 16);
}

// A column list that records each call of draw_row_background() as "name
// shown_index top bottom selected focused" into #calls; it fills the rows
// that are not selected and have an odd shown index with #kStripe and
// leaves the others to ColumnListView.
class StripedList : public widgets::ColumnListView {
 public:
  static constexpr gfx::Color kStripe{0, 1, 0, 1};

  StripedList()
      : widgets::ColumnListView(gfx::Rect{0, 0, 300, 200}, "list",
                                kFollowLeftTop, BViewFlag::Navigable) {}

  void draw_row_background(BView* view, look::DrawContext& context,
                           gfx::Rect frame, widgets::Row* row,
                           std::int32_t shown_index,
                           look::ControlStateFlags state) override {
    calls.push_back(std::format("{} {} {} {} {} {}", NameOf(row), shown_index,
                                frame.y0, frame.y1,
                                state.has(look::ControlState::activated),
                                state.has(look::ControlState::focused)));
    frames.push_back(frame);
    if (shown_index % 2 == 1 && !state.has(look::ControlState::activated)) {
      context.canvas.fill_rect(frame, gfx::Paint{.color = kStripe});
      return;
    }
    widgets::ColumnListView::draw_row_background(view, context, frame, row,
                                                 shown_index, state);
  }

  std::vector<std::string> calls;
  std::vector<gfx::Rect> frames;
};

// The rows of \a list recorded anew, as a dump.
std::string RecordedRows(widgets::ColumnListView& list) {
  const test::FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  list.scroll_view()->Invalidate();
  return gfx::dump_text(
      *list.scroll_view()->RecordTree({caps, palette, text, 1}));
}

// How often the dump \a dump fills \a rect with \a color.
int Fills(const std::string& dump, const gfx::Rect& rect,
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
  BWindow window({0, 0, 400, 300}, "striped");
  auto* list = static_cast<StripedList*>(
      window.AddChild(std::make_unique<StripedList>()));
  list->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
      0);
  auto a = MakeRow({"a"});
  widgets::Row* aRow = a.get();
  ASSERT_TRUE(list->add_row(std::move(a)));
  ASSERT_TRUE(list->add_row(MakeRow({"a1"}), aRow));
  list->expand_or_collapse(aRow, true);
  auto b = MakeRow({"b"});
  widgets::Row* bRow = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  ASSERT_TRUE(list->add_row(MakeRow({"c"})));
  list->add_to_selection(bRow);
  const gfx::Color red{1, 0, 0, 1};
  list->set_color(widgets::ColumnListViewColor::selection, red);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  list->MakeFocus(true);

  // When
  const std::string dump = RecordedRows(*list);

  // Then
  const gfx::Rect bounds = list->scroll_view()->Bounds();
  EXPECT_EQ(list->calls, (std::vector<std::string>{
                             "a 0 0 17 false true", "a1 1 17 34 false true",
                             "b 2 34 51 true true", "c 3 51 68 false true"}));
  ASSERT_EQ(list->frames.size(), 4u);
  EXPECT_EQ(list->frames[3], (gfx::Rect{bounds.x0, 51, bounds.x1, 68}));
  EXPECT_EQ(Fills(dump, list->frames[1], StripedList::kStripe), 1) << dump;
  EXPECT_EQ(Fills(dump, list->frames[3], StripedList::kStripe), 1) << dump;
  EXPECT_EQ(Fills(dump, list->frames[2], red), 1) << dump;
  EXPECT_EQ(Fills(dump, list->frames[0], StripedList::kStripe), 0) << dump;
  EXPECT_EQ(Fills(dump, list->frames[2], StripedList::kStripe), 0) << dump;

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
  BWindow window({0, 0, 400, 300}, "plain");
  auto* list = static_cast<widgets::ColumnListView*>(
      window.AddChild(std::make_unique<widgets::ColumnListView>(
          gfx::Rect{0, 0, 300, 200}, "list", kFollowLeftTop,
          BViewFlag::Navigable)));
  list->add_column(
      std::make_unique<widgets::StringColumn>("Name", 100.0f, 20.0f, 400.0f),
      0);
  ASSERT_TRUE(list->add_row(MakeRow({"a"})));
  auto b = MakeRow({"b"});
  widgets::Row* bRow = b.get();
  ASSERT_TRUE(list->add_row(std::move(b)));
  ASSERT_TRUE(list->add_row(MakeRow({"c"})));
  list->add_to_selection(bRow);
  const gfx::Color red{1, 0, 0, 1};
  const gfx::Color blue{0, 0, 1, 1};
  list->set_color(widgets::ColumnListViewColor::selection, red);
  list->set_color(widgets::ColumnListViewColor::non_focus_selection, blue);
  const gfx::Rect bounds = list->scroll_view()->Bounds();
  const gfx::Rect aRect{bounds.x0, 0, bounds.x1, kRow};
  const gfx::Rect bRect{bounds.x0, kRow, bounds.x1, 2 * kRow};

  // When
  const std::string unfocused = RecordedRows(*list);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  list->MakeFocus(true);
  const std::string focused = RecordedRows(*list);

  // Then
  EXPECT_EQ(Fills(unfocused, bRect, blue), 1) << unfocused;
  EXPECT_EQ(Fills(unfocused, bRect, red), 0) << unfocused;
  EXPECT_EQ(Fills(focused, bRect, red), 1) << focused;
  EXPECT_EQ(Fills(focused, bRect, blue), 0) << focused;
  EXPECT_EQ(Fills(focused, aRect, red) + Fills(focused, aRect, blue), 0)
      << focused;

  text::TextSystem::set_default(nullptr);
}

}  // namespace
