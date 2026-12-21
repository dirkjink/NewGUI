/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// How a ColumnListView takes the mouse and the keys: rows chosen, dragged
// and dropped on, columns that want events, latches, presses that outlive
// their column or their window.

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
    (void)add_modifiers(message, modifiers);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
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

TEST(ColumnListViewInputTest, RowsAreChosenWithTheMouse) {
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

TEST(ColumnListViewInputTest, RowsAreDraggedAndDroppedOn) {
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

TEST(ColumnListViewInputTest, RowsAreChosenWithTheKeys) {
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

// A column that records the mouse hooks it gets.
class EventColumn : public widgets::StringColumn {
 public:
  explicit EventColumn(std::vector<std::string>* events)
      : widgets::StringColumn("Events", 100, 20, 400), events_(events) {
    set_wants_events(true);
  }

  void mouse_down(widgets::ColumnListView* /*parent*/, widgets::Row* row,
                  widgets::Field* /*field*/, gfx::Rect field_rect,
                  gfx::Point /*point*/, MouseButtons buttons) override {
    events_->push_back("down " + name_of(row) + " " +
                       std::to_string(field_rect.x0) + " " +
                       std::to_string(buttons.raw()));
  }

  void mouse_moved(widgets::ColumnListView* /*parent*/, widgets::Row* row,
                   widgets::Field* /*field*/, gfx::Rect /*field_rect*/,
                   gfx::Point point, MouseButtons buttons,
                   MouseTransit /*transit*/) override {
    events_->push_back("moved " + name_of(row) + " " +
                       std::to_string(static_cast<int>(point.x)) + " " +
                       std::to_string(buttons.raw()));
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

TEST(ColumnListViewInputTest, ColumnsThatWantEventsGetTheMouse) {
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
                  gfx::Point /*point*/, MouseButtons /*buttons*/) override {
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

TEST(ColumnListViewInputTest, AColumnMayRemoveTheRowPressedOn) {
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
    (void)add_modifiers(message, ModifierFlags(Modifier::command));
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

TEST(ColumnListViewInputTest, KeysStartWithoutAFocusRowAndStepByPages) {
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

TEST(ColumnListViewInputTest, ALatchActsOnlyWhereItIsReleased) {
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

TEST(ColumnListViewInputTest,
     ShiftWithCommandAddsARangeAndShiftAddsASortColumn) {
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

TEST(ColumnListViewInputTest, ColumnsRemovedWhilePressedAreForgotten) {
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

TEST(ColumnListViewInputTest, AListTakenOutOfItsWindowLetsGoOfThePress) {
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

}  // namespace
