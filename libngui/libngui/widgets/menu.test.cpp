/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/menu.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/one_slot.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t what,
                                        std::uint32_t shortcut = 0,
                                        ModifierFlags modifiers = {}) {
  return std::make_unique<widgets::MenuItem>(
      label, std::make_unique<Message>(what), shortcut, modifiers);
}

TEST(MenuTest, ItemsAreLaidOutAsInHaiku) {
  // What is tested: The sizes of a column menu with "New" (Command+N),
  // "Open", a separator, a submenu "Recent" and "Quit" (Command+Q); of a
  // row with "File" and "Edit"; and a column menu in a window, laid out
  // by the window's layout pass; with the placeholder font (12 px, 7.2 px
  // per character).
  // Success criteria: The item margins are Haiku's for a label spacing of
  // 6: 14, 2, 20, 0. An item is 12 + 2 = 14 high (15 rows), the separator
  // max(4, 8) + 2 (11 rows), so the column is 71 high. Its width is the
  // widest content plus margins, "Recent" 44 + 34 = 78, plus the Alt
  // symbol (16 + 1) for the Command shortcuts and half an item height (7)
  // for the submenu arrow: 102, 103 pixels. The row puts "File" and
  // "Edit" side by side: 129 × 15. In the window the menu "Copy"/"Cut"
  // is laid out to 64 × 30, its first item (0, 0, 64, 15).
  // Why it matters: Menus size themselves to their items; menu bars and
  // pop-up menus are placed with these sizes.
  //
  // Given
  widgets::Menu menu("File");
  menu.add_item(item("New", 1, 'N', Modifier::command));
  menu.add_item(item("Open", 2));
  menu.add_separator_item();
  auto recent = std::make_unique<widgets::Menu>("Recent");
  recent->add_item(item("a.txt", 3));
  menu.add_item(std::move(recent));
  menu.add_item(item("Quit", 4, 'Q', Modifier::command));
  widgets::Menu row("bar", widgets::MenuLayout::in_row);
  row.add_item(item("File", 5));
  row.add_item(item("Edit", 6));
  Window window({0, 0, 300, 300}, "menus");
  auto* edit = dynamic_cast<widgets::Menu*>(
      window.add_child(std::make_unique<widgets::Menu>("Edit")));
  edit->add_item(item("Cut", 7));
  edit->add_item(item("Copy", 8));

  // When
  window.layout(false);

  // Then
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;
  menu.get_item_margins(&left, &top, &right, &bottom);
  EXPECT_EQ((std::vector<float>{left, top, right, bottom}),
            (std::vector<float>{14, 2, 20, 0}));
  EXPECT_EQ(menu.preferred_size(), (gfx::Size{103, 71}));
  EXPECT_EQ(menu.min_size(), menu.max_size());
  EXPECT_EQ(row.preferred_size(), (gfx::Size{129, 15}));
  EXPECT_EQ(edit->frame(), (gfx::Rect{0, 0, 64, 30}));
  EXPECT_EQ(edit->item_at(0)->frame(), (gfx::Rect{0, 0, 64, 15}));
  EXPECT_EQ(edit->item_at(1)->frame(), (gfx::Rect{0, 15, 64, 30}));
  EXPECT_EQ(menu.item_at(3)->label(), "Recent");
  EXPECT_EQ(menu.submenu_at(3)->superitem(), menu.item_at(3));
  EXPECT_EQ(menu.submenu_at(3)->supermenu(), &menu);
}

TEST(MenuTest, ItemsCanBeFoundMovedAndRemoved) {
  // What is tested: find_item() by label and by command (also in a
  // submenu), index_of(), remove_item() by item and by index, remove_items(),
  // move_item(), swap_items(), sort_items().
  // Success criteria: Items in submenus are found; a removed item is
  // given back without a menu and the others move up; moving, swapping
  // and sorting change the order as asked; remove_items() destroys them.
  // Why it matters: Programs build and change their menus at run time
  // (recent files, window lists).
  //
  // Given
  widgets::Menu menu("menu");
  menu.add_item(item("Charlie", 3));
  menu.add_item(item("Alpha", 1));
  auto sub = std::make_unique<widgets::Menu>("Sub");
  sub->add_item(item("Bravo", 2));
  menu.add_item(std::move(sub));
  menu.add_item(item("Delta", 4));

  // When / Then
  EXPECT_EQ(menu.find_item("Bravo"), menu.submenu_at(2)->item_at(0));
  EXPECT_EQ(menu.find_item(std::uint32_t{4}), menu.item_at(3));
  EXPECT_EQ(menu.find_item("Echo"), nullptr);
  EXPECT_EQ(menu.index_of(menu.submenu_at(2)), 2);

  std::unique_ptr<widgets::MenuItem> alpha = menu.remove_item(menu.item_at(1));
  ASSERT_NE(alpha, nullptr);
  EXPECT_EQ(alpha->menu(), nullptr);
  EXPECT_EQ(menu.count_items(), 3);
  EXPECT_EQ(menu.item_at(1)->label(), "Sub");
  EXPECT_TRUE(menu.add_item(std::move(alpha), 0));

  EXPECT_TRUE(menu.move_item(0, 3));
  EXPECT_EQ(menu.item_at(3)->label(), "Alpha");
  EXPECT_TRUE(menu.swap_items(0, 3));
  EXPECT_EQ(menu.item_at(0)->label(), "Alpha");
  EXPECT_EQ(menu.item_at(3)->label(), "Charlie");
  menu.sort_items([](const widgets::MenuItem* a, const widgets::MenuItem* b) {
    return a->label().compare(b->label());
  });
  std::vector<std::string> labels;
  labels.reserve(static_cast<std::size_t>(menu.count_items()));
  for (std::int32_t i = 0; i < menu.count_items(); i++) {
    labels.push_back(menu.item_at(i)->label());
  }
  EXPECT_EQ(labels,
            (std::vector<std::string>{"Alpha", "Charlie", "Delta", "Sub"}));

  std::unique_ptr<widgets::MenuItem> delta = menu.remove_item(2);
  EXPECT_EQ(delta->label(), "Delta");
  EXPECT_TRUE(menu.remove_items(0, 10));
  EXPECT_EQ(menu.count_items(), 0);
  EXPECT_EQ(menu.remove_item(0), nullptr);
}

TEST(MenuTest, RemoveItemsTakesAnyCount) {
  // What is tested: remove_items() of a menu with four items, at the
  // limits of int32: from index 2 the largest count, then from the
  // smallest index a count of 0, then from index -1 the largest count,
  // then from 0 a count of 0, -1 and the largest.
  // Success criteria: The largest count from 2 removes the last two
  // items and succeeds; the smallest and -1 are refused as out of range
  // (Haiku took them as 0), removing nothing; from 0 a count of 0
  // succeeds removing nothing, -1 is refused, the largest removes the
  // rest. As ListView::remove_items().
  // Why it matters: "All from here on" is naturally asked with the
  // largest count. The last index, index + count - 1, overflowed (undefined
  // behavior): the first call removed nothing, the second the first item.
  // remove_items(-2, 3) removed item 0 (API consistency finding 47).
  //
  // Given
  widgets::Menu menu("menu");
  for (std::uint32_t i = 1; i <= 4; i++) {
    menu.add_item(item("Item", i));
  }
  constexpr std::int32_t largest = std::numeric_limits<std::int32_t>::max();
  constexpr std::int32_t smallest = std::numeric_limits<std::int32_t>::min();

  // When
  const bool from_two = menu.remove_items(2, largest);
  const std::int32_t after_from_two = menu.count_items();
  const bool none = menu.remove_items(smallest, 0);
  const std::int32_t after_none = menu.count_items();
  const bool from_before = menu.remove_items(-1, largest);
  const std::int32_t after_before = menu.count_items();
  const bool zero = menu.remove_items(0, 0);
  const bool negative = menu.remove_items(0, -1);
  const std::int32_t after_zero = menu.count_items();
  const bool rest = menu.remove_items(0, largest);

  // Then
  EXPECT_TRUE(from_two);
  EXPECT_EQ(after_from_two, 2);
  EXPECT_FALSE(none);
  EXPECT_EQ(after_none, 2);
  EXPECT_FALSE(from_before);
  EXPECT_EQ(after_before, 2);
  EXPECT_TRUE(zero);
  EXPECT_FALSE(negative);
  EXPECT_EQ(after_zero, 2);
  EXPECT_TRUE(rest);
  EXPECT_EQ(menu.count_items(), 0);
}

TEST(MenuTest, ANullSubmenuIsRefused) {
  // What is tested: add_item() with a nullptr submenu, at the end, at an
  //   index and at a frame of a matrix menu; a MenuItem made from a nullptr
  //   submenu.
  // Success criteria: Each add_item() returns false and adds nothing, as
  //   for a nullptr item; the MenuItem is a plain item without a label and
  //   without a submenu.
  // Why it matters: The item for the submenu dereferenced the nullptr
  //   (SIGSEGV) instead of refusing it (API consistency analysis of
  //   2026-12-16, finding 1).
  //
  // Given
  widgets::Menu menu("menu");
  menu.add_item(item("Alpha", 1));
  widgets::Menu matrix("matrix", 100, 100);

  // When
  const bool at_end = menu.add_item(std::unique_ptr<widgets::Menu>());
  const bool at_index = menu.add_item(std::unique_ptr<widgets::Menu>(), 0);
  const bool at_frame = matrix.add_item(std::unique_ptr<widgets::Menu>(),
                                        gfx::Rect{0, 0, 10, 10});
  const widgets::MenuItem plain{std::unique_ptr<widgets::Menu>()};

  // Then
  EXPECT_FALSE(at_end);
  EXPECT_FALSE(at_index);
  EXPECT_FALSE(at_frame);
  EXPECT_EQ(menu.count_items(), 1);
  EXPECT_EQ(matrix.count_items(), 0);
  EXPECT_EQ(plain.submenu(), nullptr);
  EXPECT_EQ(plain.label(), "");
}

TEST(MenuTest, MarksFollowTheRadioMode) {
  // What is tested: A submenu "Size" in radio mode with its label taken
  // from the marked item: marking "Small", then "Large"; an item added
  // already marked; a menu not in radio mode with two marked items; a
  // disabled menu.
  // Success criteria: In radio mode marking an item unmarks the others
  // and the superitem shows its label; an item added marked takes the
  // mark. Without radio mode both stay marked. A disabled menu disables
  // its items and its superitem; a separator can never be enabled.
  // Why it matters: Radio menus are Haiku's choice of one value (font
  // size, sort order); the label of a menu field follows them.
  //
  // Given
  widgets::Menu menu("menu");
  auto size = std::make_unique<widgets::Menu>("Size");
  size->set_label_from_marked(true);
  size->add_item(item("Small", 1));
  size->add_item(item("Large", 2));
  widgets::Menu* sizes = size.get();
  menu.add_item(std::move(size));
  widgets::MenuItem* superitem = menu.item_at(0);
  widgets::Menu checks("checks");
  checks.add_item(item("Bold", 3));
  checks.add_item(item("Italic", 4));

  // When / Then
  EXPECT_TRUE(sizes->is_radio_mode());
  EXPECT_EQ(superitem->label(), "Size");
  sizes->item_at(0)->set_marked(true);
  EXPECT_EQ(superitem->label(), "Small");
  sizes->item_at(1)->set_marked(true);
  EXPECT_FALSE(sizes->item_at(0)->is_marked());
  EXPECT_EQ(sizes->find_marked_index(), 1);
  EXPECT_EQ(superitem->label(), "Large");
  auto huge = item("Huge", 5);
  huge->set_marked(true);
  sizes->add_item(std::move(huge));
  EXPECT_EQ(sizes->find_marked()->label(), "Huge");
  EXPECT_FALSE(sizes->item_at(1)->is_marked());

  checks.item_at(0)->set_marked(true);
  checks.item_at(1)->set_marked(true);
  EXPECT_TRUE(checks.item_at(0)->is_marked());
  EXPECT_TRUE(checks.item_at(1)->is_marked());

  sizes->set_enabled(false);
  EXPECT_FALSE(sizes->item_at(0)->is_enabled());
  EXPECT_FALSE(superitem->is_enabled());
  EXPECT_TRUE(menu.is_enabled());
  widgets::SeparatorItem separator;
  separator.set_enabled(true);
  EXPECT_FALSE(separator.is_enabled());
}

TEST(MenuTest, InvokingSendsTheMessageToTheWindow) {
  // What is tested: A menu in a window whose items have no target, and
  // an item targeting a running looper: invoke() of an enabled item,
  // of an item in a radio menu, of a disabled item and of one without a
  // message.
  // Success criteria: Attached, the items target their window. The
  // looper gets the message with "index" and "source"; in radio mode the
  // invoked item becomes marked. A disabled item and one without a
  // message fail and send nothing; as in Haiku, the one without a message
  // is marked before it fails.
  // Why it matters: Choosing a menu item is how most commands reach a
  // program.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  std::mutex lock;
  std::int32_t index = -1;
  const widgets::MenuItem* source = nullptr;
  auto looper = std::make_unique<RecordingLooper>(record);
  looper->action = [&](Message& message) {
    const std::scoped_lock guard(lock);
    index = message.get_int32("index", -1);
    source =
        static_cast<const widgets::MenuItem*>(*message.find_pointer("source"));
  };
  const Messenger target = *Looper::run(std::move(looper));
  Window window({0, 0, 300, 300}, "menus");
  auto* menu = dynamic_cast<widgets::Menu*>(
      window.add_child(std::make_unique<widgets::Menu>("menu")));
  menu->set_radio_mode(true);
  menu->add_item(item("First", 1));
  menu->add_item(item("Second", 2));
  menu->add_item(std::make_unique<widgets::MenuItem>("Empty", nullptr));
  widgets::MenuItem* second = menu->item_at(1);
  second->set_target(target);

  // When
  const bool targets_window =
      menu->item_at(0)->messenger() == Messenger(&window);
  const bool sent = second->invoke().has_value();
  const bool second_marked = second->is_marked();
  menu->item_at(0)->set_enabled(false);
  const bool disabled_sent = menu->item_at(0)->invoke().has_value();
  const bool empty_sent = menu->item_at(2)->invoke().has_value();
  ASSERT_TRUE(record->wait_for(1));
  ASSERT_TRUE(target.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(target.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(targets_window);
  EXPECT_TRUE(sent);
  EXPECT_FALSE(disabled_sent);
  EXPECT_FALSE(empty_sent);
  EXPECT_EQ(record->all_received(), (std::vector<std::string>{"looper:2"}));
  EXPECT_EQ(index, 1);
  EXPECT_EQ(source, second);
  EXPECT_TRUE(second_marked);
  EXPECT_TRUE(menu->item_at(2)->is_marked());
}

// Whether \a item is selected: is_selected() is protected, as in Haiku.
struct SelectedItem : widgets::MenuItem {
  static bool of(const widgets::MenuItem* item) {
    return (item->*(&SelectedItem::is_selected))();
  }
};

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_remove_shortcut = four_char_code("RMSC");
constexpr std::uint32_t move_file = four_char_code("MVFL");
constexpr std::uint32_t drop_bar_when_ended = four_char_code("DRPB");
constexpr std::uint32_t drop_bar_when_beginning = four_char_code("DRPS");
constexpr std::uint32_t disable_submenus = four_char_code("DSSM");
constexpr std::uint32_t remove_bar = four_char_code("RMBR");

// A window with a menu bar "File" (New, Open, separator, Recent > a.txt,
// b.txt, Quit) and "Edit" (Cut) at the top, triggers enabled; the items
// send 1 .. 6 to it. Below the bar a button "button" has the focus. With
// \a shortcuts, New has Command+N, Open Command+O but is disabled, and the
// window has Command+K (7) and D without Command (8). It records what it
// gets and answers msg_ask with the open popups, whether the bar tracks, the
// frame of the last popup, its menu hooks, the selected items from the bar
// down and the focus view's name. msg_remove_shortcut removes Command+K.
// move_file takes "File" out of the bar and adds it again after "Edit";
// after drop_bar_when_ended, menus_ended() removes and destroys the bar, after
// drop_bar_when_beginning menus_beginning() does. disable_submenus disables
// "Recent" and "Edit". remove_bar removes and destroys the bar.
class MenuWindow : public Window {
 public:
  explicit MenuWindow(bool shortcuts) : Window({0, 0, 400, 300}, "menus") {
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 400, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    file->add_item(shortcuts ? item("New", 1, 'N', Modifier::command)
                             : item("New", 1));
    file->add_item(shortcuts ? item("Open", 2, 'O', Modifier::command)
                             : item("Open", 2));
    if (shortcuts) {
      file->item_at(1)->set_enabled(false);
    }
    file->add_separator_item();
    auto recent = std::make_unique<widgets::Menu>("Recent");
    recent->add_item(item("a.txt", 3));
    recent->add_item(item("b.txt", 4));
    recent->set_triggers_enabled(true);
    file->add_item(std::move(recent));
    file->add_item(item("Quit", 5));
    file->set_triggers_enabled(true);
    auto edit = std::make_unique<widgets::Menu>("Edit");
    edit->add_item(item("Cut", 6));
    bar->add_item(std::move(file));
    bar->add_item(std::move(edit));
    bar_ = dynamic_cast<widgets::MenuBar*>(add_child(std::move(bar)));
    add_child(std::make_unique<widgets::Button>(gfx::Rect{10, 100, 90, 130},
                                                "button", "Button", nullptr))
        ->make_focus(true);
    if (shortcuts) {
      add_shortcut('K', Modifier::command, std::make_unique<Message>(7));
      add_shortcut('D', Modifier::no_command, std::make_unique<Message>(8));
    }
  }

  void menus_beginning() override {
    beginnings_++;
    if (drop_bar_at_beginning_ && bar_ != nullptr) {
      (void)remove_child(bar_);
      bar_ = nullptr;
    }
  }

  void menus_ended() override {
    ends_++;
    if (drop_bar_ && bar_ != nullptr) {
      (void)remove_child(bar_);
      bar_ = nullptr;
    }
  }

  void message_received(Message* message) override {
    if (message->what >= 1 && message->what <= 8) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == msg_remove_shortcut) {
      (void)remove_shortcut('k', Modifier::command);
      return;
    }
    if (message->what == move_file) {
      const std::int32_t file = 0;
      std::unique_ptr<widgets::MenuItem> item = bar_->remove_item(file);
      (void)bar_->add_item(std::move(item), 1);
      return;
    }
    if (message->what == drop_bar_when_ended) {
      drop_bar_ = true;
      return;
    }
    if (message->what == drop_bar_when_beginning) {
      drop_bar_at_beginning_ = true;
      return;
    }
    if (message->what == remove_bar) {
      const std::unique_ptr<View> removed = remove_child(bar_);
      bar_ = nullptr;
      return;
    }
    if (message->what == disable_submenus) {
      bar_->item_at(0)->submenu()->item_at(3)->set_enabled(false);
      bar_->item_at(1)->set_enabled(false);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_bool("tracking", bar_ != nullptr && bar_->is_tracking());
    (void)reply.add_bool("bar", bar_ != nullptr);
    if (count_popups() > 0) {
      (void)reply.add_rect("last", popup_at(count_popups() - 1)->frame());
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    (void)reply.add_int32("beginnings", beginnings_);
    (void)reply.add_int32("ends", ends_);
    // the selected items, from the bar down through the open menus
    for (widgets::Menu* menu = bar_; menu != nullptr;) {
      widgets::Menu* next = nullptr;
      for (std::int32_t i = 0; i < menu->count_items(); i++) {
        widgets::MenuItem* item = menu->item_at(i);
        if (!SelectedItem::of(item)) {
          continue;
        }
        (void)reply.add_string("selected", item->label());
        if (item->submenu() != nullptr &&
            item->submenu()->window() != nullptr) {
          next = item->submenu();
        }
      }
      menu = next;
    }
    (void)reply.add_string(
        "focus", current_focus() != nullptr ? current_focus()->name() : "");
    (void)reply.add_bool("hasK", has_shortcut('K', Modifier::command));
    (void)message->send_reply(reply);
  }

 private:
  widgets::MenuBar* bar_ = nullptr;
  std::vector<std::int32_t> chosen_;
  int beginnings_ = 0;
  int ends_ = 0;
  bool drop_bar_ = false;
  bool drop_bar_at_beginning_ = false;
};

// The state a MenuWindow answers.
struct MenuState {
  std::int32_t popups = -1;
  bool tracking = false;
  gfx::Rect last{};
  std::vector<std::int32_t> chosen;
  std::int32_t beginnings = 0;
  std::int32_t ends = 0;
  std::vector<std::string> selected;
  std::string focus;
  bool has_k = false;
  bool bar = false;
};

class RunningMenus {
 public:
  explicit RunningMenus(bool shortcuts = false)
      : window_(*Looper::run(std::make_unique<MenuWindow>(shortcuts))) {}

  ~RunningMenus() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
  }
  RunningMenus(const RunningMenus&) = delete;
  RunningMenus& operator=(const RunningMenus&) = delete;
  RunningMenus(RunningMenus&&) = delete;
  RunningMenus& operator=(RunningMenus&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where) {
    mouse(msg_mouse_down, where, 1);
    mouse(msg_mouse_up, where, 0);
  }

  void key(char byte, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  void deactivate() {
    Message message(msg_window_activated);
    (void)message.add_bool("active", false);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  MenuState ask() {
    // Twice: messages the window sent itself while handling the events
    // (a chosen item's) are in its queue before the second question.
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    MenuState state;
    state.popups = reply.get_int32("popups", -1);
    state.tracking = reply.get_bool("tracking", false);
    state.last = reply.get_rect("last", {});
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    state.beginnings = reply.get_int32("beginnings", 0);
    state.ends = reply.get_int32("ends", 0);
    for (std::int32_t i = 0; auto selected = reply.find_string("selected", i);
         i++) {
      state.selected.emplace_back(*selected);
    }
    state.focus = reply.get_string("focus", "?");
    state.has_k = reply.get_bool("hasK", false);
    state.bar = reply.get_bool("bar", false);
    return state;
  }

 private:
  Messenger window_;
};

TEST(MenuBarTest, PressDragAndReleaseChooses) {
  // What is tested: The menu bar of a running window (placeholder font):
  // the mouse pressed on "File", dragged onto "Open" and released there.
  // Success criteria: The bar is 17 high and "File" (0, 0, 46, 17). The
  // press opens the File menu in a popup below its title, with Haiku's
  // one pixel border: at (0, 16), 88 × 73 (the menu 86 × 71). Releasing
  // on "Open" sends its message (2) to the window and closes the popup;
  // menus_beginning() and menus_ended() are called once each.
  // Why it matters: This is the most common way to use a menu.
  //
  // Given
  RunningMenus menus;

  // When
  menus.mouse(msg_mouse_down, {10, 8}, 1);
  const MenuState pressed = menus.ask();
  menus.mouse(msg_mouse_moved, {20, 40}, 1);
  menus.mouse(msg_mouse_up, {20, 40}, 0);
  const MenuState released = menus.ask();

  // Then
  EXPECT_EQ(pressed.popups, 1);
  EXPECT_TRUE(pressed.tracking);
  EXPECT_EQ(pressed.last, (gfx::Rect{0, 16, 88, 89}));
  EXPECT_EQ(released.popups, 0);
  EXPECT_FALSE(released.tracking);
  EXPECT_EQ(released.chosen, (std::vector<std::int32_t>{2}));
  EXPECT_EQ(released.beginnings, 1);
  EXPECT_EQ(released.ends, 1);
}

TEST(MenuBarTest, MenusEndedMayDestroyTheBar) {
  // What is tested: A window whose menus_ended() removes and destroys its
  // menu bar: the mouse pressed on "File", dragged onto "Open" and
  // released there.
  // Success criteria: "Open" is chosen (2), menus_ended() is called once,
  // the popup is closed and the bar is gone; the window goes on handling
  // messages.
  // Why it matters: menus_ended() is the window's hook; rebuilding the
  // menus there is natural. The bar's tracking, which calls it, must not
  // go on with the destroyed bar (a use-after-free).
  //
  // Given
  RunningMenus menus;
  menus.send(drop_bar_when_ended);

  // When
  menus.mouse(msg_mouse_down, {10, 8}, 1);
  menus.mouse(msg_mouse_moved, {20, 40}, 1);
  menus.mouse(msg_mouse_up, {20, 40}, 0);
  const MenuState released = menus.ask();

  // Then
  EXPECT_EQ(released.chosen, (std::vector<std::int32_t>{2}));
  EXPECT_EQ(released.ends, 1);
  EXPECT_EQ(released.popups, 0);
  EXPECT_FALSE(released.bar);
  EXPECT_FALSE(released.tracking);
}

TEST(MenuBarTest, MenusBeginningMayDestroyTheBar) {
  // What is tested: Two windows whose menus_beginning() removes and
  // destroys the menu bar: in one the mouse pressed on "File" and
  // released, in the other the menus opened with the keyboard
  // (Command+Escape).
  // Success criteria: In both no menu opens (no popup, nothing tracks), the
  // bar is gone, menus_beginning() and menus_ended() are called once each,
  // and the window goes on handling messages.
  // Why it matters: menus_beginning() is the window's hook, and building
  // the menus anew there is as natural as in menus_ended(). The bar's
  // tracking, which calls it, went on with the destroyed bar (a heap use
  // after free); a hook that opens no menu still gets its menus_ended().
  //
  // Given
  RunningMenus pressed_menus;
  pressed_menus.send(drop_bar_when_beginning);
  RunningMenus keyed_menus;
  keyed_menus.send(drop_bar_when_beginning);

  // When
  pressed_menus.mouse(msg_mouse_down, {10, 8}, 1);
  pressed_menus.mouse(msg_mouse_up, {10, 8}, 0);
  const MenuState pressed = pressed_menus.ask();
  keyed_menus.key(keys::escape, Modifier::command);
  const MenuState keyed = keyed_menus.ask();

  // Then
  for (const MenuState& state : {pressed, keyed}) {
    EXPECT_EQ(state.popups, 0);
    EXPECT_FALSE(state.tracking);
    EXPECT_FALSE(state.bar);
    EXPECT_EQ(state.beginnings, 1);
    EXPECT_EQ(state.ends, 1);
  }
}

TEST(MenuBarTest, MenusEndedMayRemoveTheBarThatIsBeingRemoved) {
  // What is tested: A window whose menus_ended() removes and destroys its
  // menu bar: the File menu clicked open, then the bar removed from the
  // window and destroyed while the menu is open.
  // Success criteria: The menus close (no popup), menus_ended() is called
  // once, the bar is gone and the window goes on handling messages.
  // Why it matters: Removing the bar closes its menus, which calls
  // menus_ended() while the bar is being detached; a menus_ended() that
  // drops the bar removes it a second time from there.
  //
  // Given
  RunningMenus menus;
  menus.send(drop_bar_when_ended);
  menus.click({10, 8});
  const MenuState opened = menus.ask();

  // When
  menus.send(remove_bar);
  const MenuState removed = menus.ask();

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(removed.popups, 0);
  EXPECT_EQ(removed.ends, 1);
  EXPECT_FALSE(removed.bar);
}

TEST(MenuBarTest, RemovingTheOpenMenusItemClosesIt) {
  // What is tested: The File menu opened with the keyboard and its
  // submenu "Recent" too; then "File" taken out of the bar and added
  // again after "Edit" while they are open; Escape; then the menus opened
  // again with the keyboard and Right pressed in the first menu, "Edit".
  // Success criteria: Taking "File" out closes both its menu and the
  // submenu (no popup is left); the bar still tracks with nothing
  // selected until Escape. Opened again, Right goes from "Edit" to "File"
  // and opens its menu. The window quits cleanly.
  // Why it matters: A program may change its bar while the user has it
  // open. A forgotten open submenu stayed on the screen, out of reach of
  // the tracking, and was destroyed twice when the window closed.
  //
  // Given
  RunningMenus menus;
  menus.key(keys::escape, Modifier::command);
  menus.key(keys::down_arrow);
  menus.key(keys::down_arrow);
  menus.key(keys::down_arrow);
  menus.key(keys::right_arrow);
  const MenuState opened = menus.ask();

  // When
  menus.send(move_file);
  const MenuState moved = menus.ask();
  menus.key(keys::escape);
  const MenuState closed = menus.ask();
  menus.key(keys::escape, Modifier::command);
  menus.key(keys::right_arrow);
  const MenuState again = menus.ask();
  menus.key(keys::escape);

  // Then
  EXPECT_EQ(opened.popups, 2);
  EXPECT_EQ(opened.selected,
            (std::vector<std::string>{"File", "Recent", "a.txt"}));
  EXPECT_EQ(moved.popups, 0);
  EXPECT_TRUE(moved.tracking);
  EXPECT_TRUE(moved.selected.empty());
  EXPECT_EQ(closed.popups, 0);
  EXPECT_FALSE(closed.tracking);
  EXPECT_EQ(again.popups, 1);
  EXPECT_EQ(again.selected, (std::vector<std::string>{"File"}));
}

TEST(MenuBarTest, StickyModeOpensSubmenusAndClosesOutside) {
  // What is tested: A click (press and release) on "File", the mouse
  // moved onto "Recent", then a click on "b.txt" of its submenu; again a
  // click on "File" and one outside the menus; again a click on "File" and
  // Escape; again and the window deactivated; a click on "File" while its
  // menu is open.
  // Success criteria: A click on a title keeps its menu open (sticky
  // mode). Over "Recent" its submenu opens at once beside it: at (86, 58),
  // 73 × 32. A click on "b.txt" chooses it (4). A click outside the menus,
  // Escape, the window becoming inactive and a click on the open menu's
  // title close the menus without choosing anything.
  // Why it matters: Click-click navigation and every way to cancel a menu
  // must work as in Haiku.
  //
  // Given
  RunningMenus menus;

  // When / Then
  menus.click({10, 8});
  EXPECT_TRUE(menus.ask().tracking);
  EXPECT_EQ(menus.ask().popups, 1);
  menus.mouse(msg_mouse_moved, {20, 64}, 0);
  const MenuState submenu = menus.ask();
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(submenu.last, (gfx::Rect{86, 58, 159, 90}));
  menus.mouse(msg_mouse_moved, {100, 80}, 0);
  menus.click({100, 80});
  const MenuState chosen = menus.ask();
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{4}));

  menus.click({10, 8});
  menus.click({390, 290});
  EXPECT_FALSE(menus.ask().tracking);

  menus.click({10, 8});
  EXPECT_TRUE(menus.ask().tracking);
  menus.key(keys::escape);
  EXPECT_FALSE(menus.ask().tracking);

  menus.click({10, 8});
  menus.deactivate();
  EXPECT_FALSE(menus.ask().tracking);

  menus.click({10, 8});
  menus.click({10, 8});
  const MenuState toggled = menus.ask();
  EXPECT_FALSE(toggled.tracking);
  EXPECT_EQ(toggled.popups, 0);
  EXPECT_EQ(toggled.chosen, (std::vector<std::int32_t>{4}));
  EXPECT_EQ(toggled.beginnings, 5);
  EXPECT_EQ(toggled.ends, 5);
}

TEST(MenuBarTest, ADisabledSubmenuIsNeitherSelectedNorOpened) {
  // What is tested: The menu bar with "Recent" (in File) and "Edit"
  // disabled: a click on "File", the mouse moved onto "Recent", Right;
  // moved onto the title "Edit" and back onto "File"; then a click on
  // "Recent".
  // Success criteria: Over "Recent" nothing is selected below "File" and
  // no submenu opens (one popup); Right opens nothing. Over "Edit" the
  // File menu closes, the Edit menu does not open and nothing is
  // selected; back over "File" its menu opens again. The click on
  // "Recent" closes the menus without choosing anything, as on any
  // disabled item.
  // Why it matters: NewGUI deviates from Haiku here (ADR-117). Haiku
  // selects a disabled item with a submenu and opens the submenu (its
  // items disabled), so an item the program disabled looked choosable. A
  // disabled item with a submenu now behaves like any disabled item.
  //
  // Given
  RunningMenus menus;
  menus.send(disable_submenus);

  // When
  menus.click({10, 8});
  menus.mouse(msg_mouse_moved, {20, 64}, 0);
  const MenuState over_recent = menus.ask();
  menus.key(keys::right_arrow);
  const MenuState right = menus.ask();
  menus.mouse(msg_mouse_moved, {60, 8}, 0);
  const MenuState over_edit = menus.ask();
  menus.mouse(msg_mouse_moved, {10, 8}, 0);
  const MenuState back_over_file = menus.ask();
  menus.mouse(msg_mouse_moved, {20, 64}, 0);
  menus.click({20, 64});
  const MenuState clicked_recent = menus.ask();

  // Then
  EXPECT_EQ(over_recent.popups, 1);
  EXPECT_EQ(over_recent.selected, (std::vector<std::string>{"File"}));
  EXPECT_EQ(right.popups, 1);
  EXPECT_EQ(right.selected, (std::vector<std::string>{"File"}));
  EXPECT_TRUE(over_edit.tracking);
  EXPECT_EQ(over_edit.popups, 0);
  EXPECT_TRUE(over_edit.selected.empty());
  EXPECT_EQ(back_over_file.popups, 1);
  EXPECT_EQ(back_over_file.selected, (std::vector<std::string>{"File"}));
  EXPECT_FALSE(clicked_recent.tracking);
  EXPECT_EQ(clicked_recent.popups, 0);
  EXPECT_TRUE(clicked_recent.chosen.empty());
}

TEST(MenuBarTest, TheNavigationAreaDelaysSwitching) {
  // What is tested: With a ManualClock: the File menu open (sticky),
  // "Recent" selected with its submenu, then the mouse moved down onto
  // "Quit" in the direction of the submenu, (60, 74); the clock advanced
  // by 0.5 s and then past one second.
  // Success criteria: In Haiku's navigation area (the triangle towards
  // the submenu) "Recent" stays selected and its submenu open, also after
  // 0.5 s; after Haiku's timeout of one second "Quit" is selected and the
  // submenu closes, though the mouse did not move.
  // Why it matters: The navigation area lets the user reach a submenu
  // diagonally without it closing on the way.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningMenus menus;
    menus.click({10, 8});
    menus.mouse(msg_mouse_moved, {20, 64}, 0);

    // When
    menus.mouse(msg_mouse_moved, {60, 74}, 0);
    const MenuState moved = menus.ask();
    clock.advance(500ms);
    const MenuState halfway = menus.ask();
    clock.advance(600ms);
    const MenuState later = menus.ask();

    // Then
    EXPECT_EQ(moved.popups, 2);
    EXPECT_EQ(halfway.popups, 2);
    EXPECT_EQ(later.popups, 1);
    EXPECT_TRUE(later.tracking);
  }
  Clock::set_default(nullptr);
}

TEST(MenuBarTest, TheKeyboardNavigatesTheMenus) {
  // What is tested: Command+Escape, then Down three times, Right, Down,
  // Left, Left, Down and Enter; the button below the bar has the focus.
  // Success criteria: Command+Escape opens the File menu (sticky, nothing
  // selected in it) and the bar takes the focus. Down moves through the
  // enabled items and skips the separator; "Recent" is selected without
  // opening. Right opens its submenu with "a.txt" selected; Left closes it
  // again, "Recent" stays selected. Left in the File menu goes to the
  // previous menu of the bar, wrapping around to "Edit"; Down selects its
  // only item. Enter chooses it (6), closes the menus and gives the focus
  // back to the button.
  // Why it matters: Menus must be usable without a mouse, as in Haiku.
  //
  // Given
  RunningMenus menus;
  const std::string before = menus.ask().focus;

  // When
  menus.key(keys::escape, Modifier::command);
  const MenuState opened = menus.ask();
  menus.key(keys::down_arrow);
  menus.key(keys::down_arrow);
  menus.key(keys::down_arrow);
  const MenuState recent = menus.ask();
  menus.key(keys::right_arrow);
  const MenuState submenu = menus.ask();
  menus.key(keys::down_arrow);
  menus.key(keys::left_arrow);
  const MenuState left = menus.ask();
  menus.key(keys::left_arrow);
  menus.key(keys::down_arrow);
  const MenuState edit = menus.ask();
  menus.key(keys::enter);
  const MenuState chosen = menus.ask();

  // Then
  EXPECT_EQ(before, "button");
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.selected, (std::vector<std::string>{"File"}));
  EXPECT_EQ(opened.focus, "bar");
  EXPECT_EQ(recent.popups, 1);
  EXPECT_EQ(recent.selected, (std::vector<std::string>{"File", "Recent"}));
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(submenu.selected,
            (std::vector<std::string>{"File", "Recent", "a.txt"}));
  EXPECT_EQ(left.popups, 1);
  EXPECT_EQ(left.selected, (std::vector<std::string>{"File", "Recent"}));
  EXPECT_EQ(edit.popups, 1);
  EXPECT_EQ(edit.selected, (std::vector<std::string>{"Edit", "Cut"}));
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{6}));
  EXPECT_EQ(chosen.focus, "button");
  EXPECT_EQ(chosen.beginnings, 1);
  EXPECT_EQ(chosen.ends, 1);
}

TEST(MenuBarTest, TriggersAndShortcutsChoose) {
  // What is tested: Items with shortcuts (New: Command+N; Open:
  // Command+O, disabled) and window shortcuts (Command+K, D without
  // Command); the keys typed with the menus closed: Command+n,
  // Command+Shift+n, Command+o, Command+k, d, Command+d; then Command+K
  // removed and typed again; then Command+Escape and the triggers "r" and
  // "b".
  // Success criteria: Command+n chooses New (1), in either case of the
  // letter; with Shift it is another shortcut, which does not exist. The
  // disabled Open is not chosen. Command+k sends 7 to the window, d
  // without Command 8; Command+d is not that shortcut. A removed shortcut
  // is gone. menus_beginning() and menus_ended() come with each key typed
  // with Command, as in Haiku. The trigger "r" opens the Recent submenu
  // with "a.txt" selected; "b" chooses b.txt (4).
  // Why it matters: Shortcuts and triggers are the fast way to the
  // commands of an application.
  //
  // Given
  RunningMenus menus(true);

  // When
  menus.key('n', Modifier::command);
  menus.key('n', Modifier::command | Modifier::shift);
  menus.key('o', Modifier::command);
  menus.key('k', Modifier::command);
  menus.key('d');
  menus.key('d', Modifier::command);
  const MenuState shortcuts = menus.ask();
  menus.send(msg_remove_shortcut);
  menus.key('k', Modifier::command);
  const MenuState removed = menus.ask();
  menus.key(keys::escape, Modifier::command);
  menus.key('r');
  const MenuState triggered = menus.ask();
  menus.key('b');
  const MenuState chosen = menus.ask();

  // Then
  EXPECT_EQ(shortcuts.chosen, (std::vector<std::int32_t>{1, 7, 8}));
  EXPECT_FALSE(shortcuts.tracking);
  EXPECT_EQ(shortcuts.beginnings, 5);
  EXPECT_EQ(shortcuts.ends, 5);
  EXPECT_FALSE(removed.has_k);
  EXPECT_EQ(removed.chosen, (std::vector<std::int32_t>{1, 7, 8}));
  EXPECT_EQ(triggered.popups, 2);
  EXPECT_EQ(triggered.selected,
            (std::vector<std::string>{"File", "Recent", "a.txt"}));
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{1, 7, 8, 4}));
}

TEST(MenuBarTest, ItemShortcutsLiveWithTheirItems) {
  // What is tested: A menu bar with an item "Cut" (X without Command) and
  // "Paste" (Command+P) in a window; then Cut's shortcut changed to Y,
  // Paste removed from its menu, the bar removed from the window.
  // Success criteria: Attaching installs both shortcuts in the window
  // (Paste's replaces nothing else); changing a shortcut moves it; a
  // removed item and a detached bar take theirs along, and the window no
  // longer has a key menu bar.
  // Why it matters: A shortcut left behind would invoke an item that is
  // no longer there.
  //
  // Given
  Window window({0, 0, 200, 100}, "shortcuts");
  auto bar =
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 200, 20}, "bar");
  auto edit = std::make_unique<widgets::Menu>("Edit");
  widgets::Menu* menu = edit.get();
  (void)menu->add_item(item("Cut", 1, 'X', Modifier::no_command));
  (void)menu->add_item(item("Paste", 2, 'P', Modifier::command));
  widgets::MenuItem* cut = menu->item_at(0);
  (void)bar->add_item(std::move(edit));
  View* added = window.add_child(std::move(bar));

  // When
  const bool attached_x = window.has_shortcut('X', Modifier::no_command);
  const bool attached_p = window.has_shortcut('p', Modifier::command);
  const bool key_menu_bar = window.key_menu_bar() == added;
  cut->set_shortcut('Y', Modifier::no_command);
  const bool moved_x = window.has_shortcut('X', Modifier::no_command);
  const bool moved_y = window.has_shortcut('Y', Modifier::no_command);
  const std::unique_ptr<widgets::MenuItem> paste = menu->remove_item(1);
  const bool removed_p = window.has_shortcut('P', Modifier::command);
  const std::unique_ptr<View> detached = window.remove_child(added);
  const bool detached_y = window.has_shortcut('Y', Modifier::no_command);

  // Then
  EXPECT_TRUE(attached_x);
  EXPECT_TRUE(attached_p);
  EXPECT_TRUE(key_menu_bar);
  EXPECT_FALSE(moved_x);
  EXPECT_TRUE(moved_y);
  EXPECT_NE(paste, nullptr);
  EXPECT_FALSE(removed_p);
  EXPECT_NE(detached, nullptr);
  EXPECT_FALSE(detached_y);
  EXPECT_EQ(window.key_menu_bar(), nullptr);
  EXPECT_TRUE(window.has_shortcut('W', Modifier::command));
}

constexpr std::uint32_t pop_up_mode = four_char_code("PMOD");

// Pop-up menus destroyed so far.
std::atomic<int>& menus_destroyed() {
  static std::atomic<int> value = 0;
  return value;
}

constexpr std::uint32_t msg_resize = four_char_code("RSZE");
// A menu item in the one slot of OneSlot: a new one takes the address of
// the one destroyed last.
class SlotMenuItem : public widgets::MenuItem {
 public:
  using widgets::MenuItem::MenuItem;

  static void* operator new(std::size_t size) {
    return test::OneSlot<SlotMenuItem>::allocate(size);
  }

  static void operator delete(void* item) {
    test::OneSlot<SlotMenuItem>::free(item);
  }
};

static_assert(sizeof(SlotMenuItem) <= test::OneSlot<SlotMenuItem>::slot_size);

constexpr std::uint32_t remove_view = four_char_code("RMVV");
constexpr std::uint32_t rebuild_bar_when_ended = four_char_code("RBBE");

// A running window whose bar (its width) has "File" (New: 1), "Edit"
// (Cut: 2), "View" (Zoom: 3) and "Help" (4, no submenu). msg_resize makes
// the window "width" wide; remove_view takes the third item ("View") out
// of the bar. After drop_bar_when_ended, menus_ended() removes and destroys
// the bar; after rebuild_bar_when_ended, it replaces the bar's items with
// "Other". It answers msg_ask with whether it has the bar, the bar's items,
// the items in the overflow menu, the frames of "Edit" and "»", the open
// popups, the selected items from the bar down, what it got, whether each
// submenu's superitem is its item, how "View" came out (and the label of
// what was removed) and the bar's minimum width.
class OverflowWindow : public Window {
 public:
  explicit OverflowWindow(bool same_address = false)
      : Window({0, 0, 150, 200}, "overflow"), same_address_(same_address) {
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 150, 20}, "bar");
    for (const auto& [name, label, what] :
         {std::tuple{"File", "New", 1}, std::tuple{"Edit", "Cut", 2},
          std::tuple{"View", "Zoom", 3}}) {
      auto menu = std::make_unique<widgets::Menu>(name);
      menu->add_item(item(label, static_cast<std::uint32_t>(what)));
      if (same_address_ && std::string_view(name) == "View") {
        auto item = std::make_unique<SlotMenuItem>(std::move(menu));
        view_address_ = std::bit_cast<std::uintptr_t>(item.get());
        bar->add_item(std::move(item));
      } else {
        bar->add_item(std::move(menu));
      }
    }
    bar->add_item(item("Help", 4));
    bar_ = dynamic_cast<widgets::MenuBar*>(add_child(std::move(bar)));
  }

  void message_received(Message* message) override {
    if (message->what >= 1 && message->what <= 4) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == msg_resize) {
      resize_to(message->get_float("width", 150), 200);
      update_if_needed();
      return;
    }
    if (message->what == remove_view) {
      remove_view_item();
      return;
    }
    if (message->what == drop_bar_when_ended ||
        message->what == rebuild_bar_when_ended) {
      when_ended_ = message->what;
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    answer(message);
  }

  void menus_ended() override {
    if (when_ended_ == drop_bar_when_ended && bar_ != nullptr) {
      (void)remove_child(bar_);
      bar_ = nullptr;
    } else if (when_ended_ == rebuild_bar_when_ended && bar_ != nullptr) {
      (void)bar_->remove_items(0, bar_->count_items());
      if (same_address_) {
        auto other = std::make_unique<SlotMenuItem>(
            "Other", std::make_unique<Message>(5));
        other_had_views_address_ =
            std::bit_cast<std::uintptr_t>(other.get()) == view_address_;
        (void)bar_->add_item(std::move(other));
      } else {
        (void)bar_->add_item(item("Other", 5));
      }
    }
    when_ended_ = 0;
  }

 private:
  // Takes "View" out of the bar and notes how it came out.
  void remove_view_item() {
    std::unique_ptr<widgets::MenuItem> view = bar_->remove_item(2);
    removed_whole_ = view != nullptr && view->submenu() != nullptr &&
                     view->submenu()->superitem() == view.get() &&
                     view->submenu()->supermenu() == nullptr;
    removed_ = view != nullptr ? view->label() : "-";
  }

  // Adds the bar's items, the items in the overflow menu and the frames of
  // "»" and "Edit" to \a reply.
  void add_items(Message& reply) const {
    for (std::int32_t i = 0; i < bar_->count_items(); i++) {
      (void)reply.add_string("item", bar_->item_at(i)->label());
    }
    if (widgets::MenuItem* overflow = bar_->overflow_item();
        overflow != nullptr) {
      (void)reply.add_rect("overflow", overflow->frame());
      for (std::int32_t i = 0; i < overflow->submenu()->count_items(); i++) {
        (void)reply.add_string("hidden",
                               overflow->submenu()->item_at(i)->label());
      }
    }
    if (bar_->item_at(1) != nullptr) {
      (void)reply.add_rect("edit", bar_->item_at(1)->frame());
    }
  }

  // Adds the selected items from the bar down to \a reply.
  void add_selected(Message& reply) const {
    for (widgets::Menu* menu = bar_; menu != nullptr;) {
      widgets::Menu* next = nullptr;
      std::vector<widgets::MenuItem*> items;
      items.reserve(static_cast<std::size_t>(menu->count_items()));
      for (std::int32_t i = 0; i < menu->count_items(); i++) {
        items.push_back(menu->item_at(i));
      }
      if (menu == bar_ && bar_->overflow_item() != nullptr) {
        items.push_back(bar_->overflow_item());
      }
      for (widgets::MenuItem* item : items) {
        if (!SelectedItem::of(item)) {
          continue;
        }
        (void)reply.add_string("selected", item->label());
        if (item->submenu() != nullptr &&
            item->submenu()->window() != nullptr) {
          next = item->submenu();
        }
      }
      menu = next;
    }
  }

  // Whether each submenu of the bar has its item as its superitem.
  [[nodiscard]] bool owns_submenus() const {
    bool own = true;
    for (std::int32_t i = 0; i < bar_->count_items(); i++) {
      widgets::Menu* submenu = bar_->item_at(i)->submenu();
      if (submenu != nullptr && submenu->superitem() != bar_->item_at(i)) {
        own = false;
      }
    }
    return own;
  }

  // Answers msg_ask.
  void answer(Message* message) {
    update_if_needed();
    Message reply(msg_ask);
    (void)reply.add_bool("bar", bar_ != nullptr);
    (void)reply.add_string("removed", removed_);
    (void)reply.add_bool("sameAddress", other_had_views_address_);
    if (bar_ == nullptr) {
      (void)reply.add_int32("popups", count_popups());
      (void)message->send_reply(reply);
      return;
    }
    add_items(reply);
    (void)reply.add_int32("popups", count_popups());
    add_selected(reply);
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    (void)reply.add_bool("own", owns_submenus());
    (void)reply.add_bool("removedWhole", removed_whole_);
    (void)reply.add_float("minWidth", bar_->min_size().w);
    (void)reply.add_float("preferredWidth", bar_->preferred_size().w);
    (void)message->send_reply(reply);
  }

  widgets::MenuBar* bar_ = nullptr;
  std::vector<std::int32_t> chosen_;
  bool removed_whole_ = false;
  std::string removed_;
  std::uint32_t when_ended_ = 0;
  bool same_address_ = false;
  std::uintptr_t view_address_ = 0;
  bool other_had_views_address_ = false;
};

// The state an OverflowWindow answers.
struct OverflowState {
  bool bar = false;
  bool same_address = false;
  std::vector<std::string> items;
  std::string removed;
  std::vector<std::string> hidden;
  std::optional<gfx::Rect> overflow;
  gfx::Rect edit{};
  std::int32_t popups = -1;
  std::vector<std::string> selected;
  std::vector<std::int32_t> chosen;
  bool own = false;
  bool removed_whole = false;
  float min_width = 0;
  float preferred_width = 0;
};

// What an OverflowWindow answers to msg_ask (the second of two answers).
OverflowState ask_overflow(const Messenger& window) {
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  OverflowState state;
  state.bar = reply.get_bool("bar", false);
  state.same_address = reply.get_bool("sameAddress", false);
  for (std::int32_t i = 0; auto item = reply.find_string("item", i); i++) {
    state.items.emplace_back(*item);
  }
  state.removed = reply.get_string("removed", "");
  for (std::int32_t i = 0; auto hidden = reply.find_string("hidden", i); i++) {
    state.hidden.emplace_back(*hidden);
  }
  if (reply.has_rect("overflow")) {
    state.overflow = reply.get_rect("overflow", {});
  }
  state.edit = reply.get_rect("edit", {});
  state.popups = reply.get_int32("popups", -1);
  for (std::int32_t i = 0; auto selected = reply.find_string("selected", i);
       i++) {
    state.selected.emplace_back(*selected);
  }
  for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
    state.chosen.push_back(*chosen);
  }
  state.own = reply.get_bool("own", false);
  state.removed_whole = reply.get_bool("removedWhole", false);
  state.min_width = reply.get_float("minWidth", 0);
  state.preferred_width = reply.get_float("preferredWidth", 0);
  return state;
}

TEST(MenuBarTest, ItemsThatDoNotFitGoIntoTheOverflowMenu) {
  // What is tested: A running window 150 wide (placeholder font) whose
  // bar has "File", "Edit", "View" and "Help": its layout; a click on
  // "»"; Escape; Command+Escape, Left, Down, Right and Enter; the same to
  // "Help" (Down twice, Enter); the window 400 wide, then 150 again;
  // "View" taken out of the bar.
  // Success criteria: "View" and "Help" do not fit: "»" right after "Edit"
  // and opens a menu with "View" and "Help"; the bar keeps its four
  // items. The keyboard reaches "»" from "File" to the left (it wraps
  // around), "View" opens its submenu there and Enter on "Zoom" sends 3;
  // "Help" stands in for its item and sends 4. 400 wide, all fit: no
  // "»" and every submenu belongs to its item again; 150 wide, "»" is
  // back. "View" leaves with its submenu. The bar's minimum width is
  // below its preferred width (a layout may make it narrower).
  // Why it matters: NewGUI goes beyond Haiku, which cut off what did not
  // fit: every menu stays reachable in a narrow window.
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<OverflowWindow>());
  const auto ask = [&window] { return ask_overflow(window); };
  const auto key = [&window](char byte, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(window.send_message(message).has_value());
  };
  const auto mouse = [&window](std::uint32_t what, gfx::Point where,
                               std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window.send_message(message).has_value());
  };
  const auto resize = [&window](float width) {
    Message message(msg_resize);
    (void)message.add_float("width", width);
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When
  const OverflowState narrow = ask();
  ASSERT_TRUE(narrow.overflow.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): asserted above
  const gfx::Point overflow_middle = {
      (narrow.overflow->x0 + narrow.overflow->x1) / 2, 8};
  // NOLINTEND(bugprone-unchecked-optional-access)
  mouse(msg_mouse_down, overflow_middle, 1);
  mouse(msg_mouse_up, overflow_middle, 0);
  const OverflowState clicked = ask();
  key(keys::escape);
  key(keys::escape, Modifier::command);
  key(keys::left_arrow);
  key(keys::down_arrow);
  key(keys::right_arrow);
  const OverflowState submenu = ask();
  key(keys::enter);
  key(keys::escape, Modifier::command);
  key(keys::left_arrow);
  key(keys::down_arrow);
  key(keys::down_arrow);
  key(keys::enter);
  const OverflowState chosen = ask();
  resize(400);
  const OverflowState wide = ask();
  resize(150);
  const OverflowState again = ask();
  EXPECT_TRUE(window.send_message(Message(remove_view)).has_value());
  const OverflowState removed = ask();
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(narrow.hidden, (std::vector<std::string>{"View", "Help"}));
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access): asserted above
  EXPECT_EQ(narrow.overflow->x0, narrow.edit.x1);
  EXPECT_EQ(clicked.popups, 1);
  EXPECT_EQ(clicked.selected, (std::vector<std::string>{"»"}));
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(submenu.selected, (std::vector<std::string>{"»", "View", "Zoom"}));
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{3, 4}));
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_FALSE(wide.overflow.has_value());
  EXPECT_TRUE(wide.hidden.empty());
  EXPECT_TRUE(wide.own);
  EXPECT_EQ(again.hidden, (std::vector<std::string>{"View", "Help"}));
  EXPECT_TRUE(removed.removed_whole);
  EXPECT_LT(narrow.min_width, narrow.preferred_width);
}

TEST(MenuBarTest, MenusEndedMayChangeTheBarWhileAnItemLeaves) {
  // What is tested: Two running windows 150 wide whose bars have "File",
  // "Edit", "View" and "Help" ("View" and "Help" in the overflow menu):
  // "File" clicked open, then the third item ("View") removed from the
  // bar while the menus are open. The first window's menus_ended()
  // removes and destroys the bar, the second's replaces the bar's items
  // with "Other".
  // Success criteria: Both windows close the menus and go on answering;
  // the first has no bar any more, the second's bar holds "Other" alone.
  // remove_item() gives nothing back in both: "View" was gone with the bar
  // or the old items.
  // Why it matters: Removing an item of a bar with an overflow menu
  // closes the menus first, and menus_ended() may rebuild the menus. The
  // removal went on with the destroyed bar (a use-after-free) or with
  // the old index past the end of the new items.
  //
  // Given
  const Messenger dropping = *Looper::run(std::make_unique<OverflowWindow>());
  const Messenger rebuilding = *Looper::run(std::make_unique<OverflowWindow>());
  const auto open_and_remove = [](const Messenger& window,
                                  std::uint32_t when_ended) {
    EXPECT_TRUE(window.send_message(Message(when_ended)).has_value());
    for (const auto& [what, buttons] :
         {std::pair{msg_mouse_down, 1}, std::pair{msg_mouse_up, 0}}) {
      Message message(what);
      (void)message.add_point("where", {10, 8});
      (void)message.add_int32("buttons", buttons);
      EXPECT_TRUE(window.send_message(message).has_value());
    }
    const OverflowState open = ask_overflow(window);
    EXPECT_EQ(open.popups, 1);
    EXPECT_TRUE(window.send_message(Message(remove_view)).has_value());
    return ask_overflow(window);
  };

  // When
  const OverflowState dropped = open_and_remove(dropping, drop_bar_when_ended);
  const OverflowState rebuilt =
      open_and_remove(rebuilding, rebuild_bar_when_ended);
  for (const Messenger& window : {dropping, rebuilding}) {
    (void)window.send_message(msg_quit_requested);
    (void)window.wait_for_looper_quit(5s);
  }

  // Then
  EXPECT_FALSE(dropped.bar);
  EXPECT_EQ(dropped.popups, 0);
  EXPECT_EQ(dropped.removed, "-");
  EXPECT_TRUE(rebuilt.bar);
  EXPECT_EQ(rebuilt.popups, 0);
  EXPECT_EQ(rebuilt.items, std::vector<std::string>{"Other"});
  EXPECT_EQ(rebuilt.removed, "-");
}

TEST(MenuBarTest, AnItemThatLeftIsNotMistakenForANewOneAtItsAddress) {
  // What is tested: A running window 150 wide whose bar has "File",
  // "Edit", "View" and "Help" ("View" and "Help" in the overflow menu):
  // "File" clicked open, then "View" removed from the bar while the menus
  // are open; menus_ended() replaces the bar's items with "Other", which
  // gets the address "View" had (SlotMenuItem, as MSVC's allocator did in
  // the CI of 2026-12-06).
  // Success criteria: "Other" had the address of "View" (the case is
  // really made); the menus close; the bar holds "Other" alone, and
  // remove_item() gives nothing back.
  // Why it matters: The removal looked "View" up again by its pointer
  // after menus_ended() and found "Other" there: it removed the wrong item
  // (and compared a pointer to a destroyed object).
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<OverflowWindow>(true));
  EXPECT_TRUE(window.send_message(Message(rebuild_bar_when_ended)).has_value());
  for (const auto& [what, buttons] :
       {std::pair{msg_mouse_down, 1}, std::pair{msg_mouse_up, 0}}) {
    Message message(what);
    (void)message.add_point("where", {10, 8});
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window.send_message(message).has_value());
  }
  const OverflowState open = ask_overflow(window);

  // When
  EXPECT_TRUE(window.send_message(Message(remove_view)).has_value());
  const OverflowState rebuilt = ask_overflow(window);
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(open.popups, 1);
  EXPECT_TRUE(rebuilt.same_address);
  EXPECT_EQ(rebuilt.popups, 0);
  EXPECT_EQ(rebuilt.items, std::vector<std::string>{"Other"});
  EXPECT_EQ(rebuilt.removed, "-");
}

// A pop-up menu that counts its destruction.
class CountingMenu : public widgets::PopUpMenu {
 public:
  CountingMenu() : widgets::PopUpMenu("context", false, false) {
    add_item(item("One", 11));
    add_item(item("Two", 12));
    add_separator_item();
    auto more = std::make_unique<widgets::Menu>("More");
    more->add_item(item("Three", 13));
    add_item(std::move(more));
    add_item(item("Four", 14));
  }

  ~CountingMenu() override { menus_destroyed()++; }
  CountingMenu(const CountingMenu&) = delete;
  CountingMenu& operator=(const CountingMenu&) = delete;
  CountingMenu(CountingMenu&&) = delete;
  CountingMenu& operator=(CountingMenu&&) = delete;
};

// A view that opens a pop-up menu where the mouse is pressed: its own
// (mode 0: auto invoke; mode 1: kept open; mode 3: auto invoke, destroyed
// when done and made anew for the next press) or a new one it hands over
// (mode 2, without auto invoke; mode 4: as 2, and the first menu closed
// without a choice opens another one from its done callback). It records
// the labels the menus report done ("-" for none) and, in mode 4, whether
// opening the other menu succeeded ("reopened", "not reopened").
class ContextView : public View {
 public:
  ContextView()
      : View({0, 0, 400, 300}, "context", {}, {}),
        menu_(std::make_unique<CountingMenu>()) {}

  void mouse_down(gfx::Point where) override {
    const gfx::Point screen = convert_to_screen(where);
    auto done = [this](widgets::MenuItem* item) {
      done_.push_back(item != nullptr ? item->label() : "-");
    };
    if (mode == 2) {
      (void)widgets::PopUpMenu::go(std::make_unique<CountingMenu>(), screen, {},
                                   done);
      return;
    }
    if (mode == 4) {
      (void)widgets::PopUpMenu::go(
          std::make_unique<CountingMenu>(), screen, {},
          [this, screen, done](widgets::MenuItem* item) {
            done(item);
            if (item != nullptr || reopened_) {
              return;
            }
            reopened_ = true;
            const bool opened =
                widgets::PopUpMenu::go(std::make_unique<CountingMenu>(), screen,
                                       {}, done)
                    .has_value();
            done_.emplace_back(opened ? "reopened" : "not reopened");
          });
      return;
    }
    if (mode == 3) {
      if (menu_ == nullptr) {
        menu_ = std::make_unique<CountingMenu>();
      }
      (void)menu_->go(screen, {.auto_invoke = true},
                      [this, done](widgets::MenuItem* item) {
                        done(item);
                        menu_.reset();
                      });
      return;
    }
    (void)menu_->go(screen, {.auto_invoke = true, .keep_open = mode == 1},
                    done);
  }

  [[nodiscard]] widgets::PopUpMenu* menu() const { return menu_.get(); }

  [[nodiscard]] const std::vector<std::string>& done() const { return done_; }

  int mode = 0;

 private:
  std::unique_ptr<CountingMenu> menu_;
  std::vector<std::string> done_;
  bool reopened_ = false;
};

// A window covered by a ContextView. It records the messages 11 .. 14 and
// answers msg_ask with the open popups, whether its menu tracks, the frame of
// the last popup, the chosen messages and the labels done.
class PopUpWindow : public Window {
 public:
  PopUpWindow() : Window({0, 0, 400, 300}, "pop-up") {
    view_ =
        dynamic_cast<ContextView*>(add_child(std::make_unique<ContextView>()));
  }

  void message_received(Message* message) override {
    if (message->what >= 11 && message->what <= 14) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == pop_up_mode) {
      view_->mode = message->get_int32("mode", 0);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_bool(
        "tracking", view_->menu() != nullptr && view_->menu()->is_tracking());
    if (count_popups() > 0) {
      (void)reply.add_rect("last", popup_at(count_popups() - 1)->frame());
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    for (const std::string& done : view_->done()) {
      (void)reply.add_string("done", done);
    }
    (void)message->send_reply(reply);
  }

 private:
  ContextView* view_ = nullptr;
  std::vector<std::int32_t> chosen_;
};

// The state a PopUpWindow answers.
struct PopUpState {
  std::int32_t popups = -1;
  bool tracking = false;
  gfx::Rect last{};
  std::vector<std::int32_t> chosen;
  std::vector<std::string> done;
};

class RunningPopUps {
 public:
  RunningPopUps() : window_(*Looper::run(std::make_unique<PopUpWindow>())) {}

  ~RunningPopUps() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
  }
  RunningPopUps(const RunningPopUps&) = delete;
  RunningPopUps& operator=(const RunningPopUps&) = delete;
  RunningPopUps(RunningPopUps&&) = delete;
  RunningPopUps& operator=(RunningPopUps&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where) {
    mouse(msg_mouse_down, where, 1);
    mouse(msg_mouse_up, where, 0);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mode(std::int32_t mode) {
    Message message(pop_up_mode);
    (void)message.add_int32("mode", mode);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  PopUpState ask() {
    // Twice, as RunningMenus::ask().
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    PopUpState state;
    state.popups = reply.get_int32("popups", -1);
    state.tracking = reply.get_bool("tracking", false);
    state.last = reply.get_rect("last", {});
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    for (std::int32_t i = 0; auto done = reply.find_string("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  Messenger window_;
};

TEST(PopUpMenuTest, GoOpensWhereTheMouseIsAndChooses) {
  // What is tested: With a ManualClock: the mouse pressed at (100, 100),
  // the clock advanced past the click time, the mouse dragged onto "Two"
  // and released; then a quick click at (100, 100) and a click outside the
  // menu; then the menu opened kept open and chosen with Down and Enter.
  // Success criteria: go() opens the menu with its left top corner at the
  // point (its popup, with the border, at (99, 99)) and returns at once.
  // Released on "Two" after the click time, "Two" is invoked (12) and
  // reported done. Released within the click time the menu stays open;
  // a click outside closes it with nothing chosen. Kept open, the item
  // under the mouse ("One") is selected; Down and Enter choose the next,
  // "Two".
  // Why it matters: Context menus open where the user clicks and work
  // with the mouse and the keyboard, as in Haiku.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningPopUps pop_ups;

    // When
    pop_ups.mouse(msg_mouse_down, {100, 100}, 1);
    const PopUpState opened = pop_ups.ask();
    clock.advance(1s);
    pop_ups.mouse(msg_mouse_moved, {120, 123}, 1);
    pop_ups.mouse(msg_mouse_up, {120, 123}, 0);
    const PopUpState dragged = pop_ups.ask();
    pop_ups.click({100, 100});
    const PopUpState clicked = pop_ups.ask();
    pop_ups.click({390, 290});
    const PopUpState outside = pop_ups.ask();
    pop_ups.mode(1);
    pop_ups.click({100, 100});
    pop_ups.key(keys::down_arrow);
    pop_ups.key(keys::enter);
    const PopUpState keys = pop_ups.ask();

    // Then
    EXPECT_EQ(opened.popups, 1);
    EXPECT_TRUE(opened.tracking);
    EXPECT_EQ(opened.last.x0, 99);
    EXPECT_EQ(opened.last.y0, 99);
    EXPECT_EQ(dragged.popups, 0);
    EXPECT_FALSE(dragged.tracking);
    EXPECT_EQ(dragged.chosen, (std::vector<std::int32_t>{12}));
    EXPECT_EQ(dragged.done, (std::vector<std::string>{"Two"}));
    EXPECT_TRUE(clicked.tracking);
    EXPECT_EQ(clicked.popups, 1);
    EXPECT_FALSE(outside.tracking);
    EXPECT_EQ(outside.popups, 0);
    EXPECT_EQ(outside.done, (std::vector<std::string>{"Two", "-"}));
    EXPECT_FALSE(keys.tracking);
    EXPECT_EQ(keys.chosen, (std::vector<std::int32_t>{12, 12}));
    EXPECT_EQ(keys.done, (std::vector<std::string>{"Two", "-", "Two"}));
  }
  Clock::set_default(nullptr);
}

TEST(PopUpMenuTest, AHandedOverMenuDestroysItself) {
  // What is tested: Menus handed over to go(): one opened with a quick
  // click and closed by a click on "Four", one opened through the
  // submenu "More" and left open when the window quits; go() of a menu
  // outside any window's message.
  // Success criteria: The chosen "Four" is reported done but not
  // invoked (no auto invoke); its menu is destroyed afterwards. The menu
  // left open is closed and destroyed with the window (three menus in
  // all, with the view's own). go() outside a window's message fails and
  // opens nothing.
  // Why it matters: A context menu made on the fly must not outlive its
  // use, nor leave a popup behind (Haiku's SetAsyncAutoDestruct()).
  //
  // Given
  const int destroyed_before = menus_destroyed();
  CountingMenu standalone;
  PopUpState chosen;
  PopUpState submenu;

  // When
  const bool outside_fails = !standalone.go({10, 10}).has_value();
  {
    RunningPopUps pop_ups;
    pop_ups.mode(2);
    pop_ups.click({100, 100});
    pop_ups.click({120, 168});
    chosen = pop_ups.ask();
    pop_ups.click({100, 100});
    pop_ups.mouse(msg_mouse_moved, {120, 147}, 0);
    submenu = pop_ups.ask();
  }
  const int destroyed = menus_destroyed() - destroyed_before;

  // Then
  EXPECT_TRUE(outside_fails);
  EXPECT_FALSE(standalone.is_tracking());
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_TRUE(chosen.chosen.empty());
  EXPECT_EQ(chosen.done, (std::vector<std::string>{"Four"}));
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(destroyed, 3);
}

TEST(PopUpMenuTest, AMenuOpenedWhileTheWindowQuitsIsDestroyedOnce) {
  // What is tested: A menu handed over to go() and left open when the
  // window quits; its done callback, called without a choice, hands over
  // another menu to go().
  // Success criteria: The first menu opens (one popup). The window quits;
  // both handed-over menus and the view's own menu are destroyed, each
  // once (three in all).
  // Why it matters: quit() closes the menus while the window is whole,
  // and their done callbacks are application code. A menu opened there
  // is closed with the other popups; it must neither stay open nor be
  // destroyed twice, by its popup and by its owner.
  //
  // Given
  const int destroyed_before = menus_destroyed();
  auto pop_ups = std::make_unique<RunningPopUps>();
  pop_ups->mode(4);
  pop_ups->click({100, 100});
  const PopUpState opened = pop_ups->ask();

  // When
  pop_ups.reset();
  const int destroyed = menus_destroyed() - destroyed_before;

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(destroyed, 3);
}

TEST(PopUpMenuTest, TheDoneCallbackMayDestroyTheMenu) {
  // What is tested: A view's own pop-up menu whose done callback destroys
  // it (the view makes a new one for the next press): opened with a quick
  // click and closed by a click on "Four"; opened again and closed with
  // Down and Enter; opened again and closed with Escape.
  // Success criteria: Each choice is invoked ("Four" 14, then "Two" 12)
  // and reported done ("Four", "Two", "-"); each of the three menus is
  // destroyed in its callback; no popup is left and the window goes on
  // handling messages.
  // Why it matters: The callback is the natural place to drop a menu that
  // is built anew next time. The menu's tracking ends with the callback
  // and must not touch itself afterwards (a use-after-free in the mouse
  // and the key handling).
  //
  // Given
  const int destroyed_before = menus_destroyed();
  PopUpState state;
  int destroyed = 0;
  {
    RunningPopUps pop_ups;
    pop_ups.mode(3);

    // When
    pop_ups.click({100, 100});
    pop_ups.click({120, 168});
    pop_ups.click({100, 100});
    pop_ups.key(keys::down_arrow);
    pop_ups.key(keys::enter);
    pop_ups.click({100, 100});
    pop_ups.key(keys::escape);
    state = pop_ups.ask();
    destroyed = menus_destroyed() - destroyed_before;
  }

  // Then
  EXPECT_EQ(state.chosen, (std::vector<std::int32_t>{14, 12}));
  EXPECT_EQ(state.done, (std::vector<std::string>{"Four", "Two", "-"}));
  EXPECT_EQ(state.popups, 0);
  EXPECT_FALSE(state.tracking);
  EXPECT_EQ(destroyed, 3);
}

// A pop-up menu Small, Medium, Large (21 .. 23), Medium marked.
std::unique_ptr<widgets::PopUpMenu> size_menu() {
  auto menu = std::make_unique<widgets::PopUpMenu>("size");
  menu->add_item(item("Small", 21));
  menu->add_item(item("Medium", 22));
  menu->add_item(item("Large", 23));
  menu->item_at(1)->set_marked(true);
  return menu;
}

TEST(MenuFieldTest, TheBarShowsTheMarkedItemBesideTheLabel) {
  // What is tested: A menu field for a layout, "Size:" with a pop-up menu
  // whose "Medium" is marked, laid out at its minimum size; one at a
  // frame of 200 × 24 with a fixed-size bar; one with a plain menu (not
  // radio) whose first item is disabled and second a separator; the
  // first field disabled.
  // Success criteria: The bar's item shows the marked label, or the first
  // enabled item that is not a separator. The bar begins two pixels right
  // of the divider, which is the label width plus the label spacing; the
  // field is two pixels larger than the bar on each side and as wide as
  // wanted. At a frame the divider is half the width (Haiku's 99) and the
  // fixed bar reaches to two pixels before the right edge. The field's
  // bar does not become the window's key menu bar. Disabling the field
  // disables its bar.
  // Why it matters: The menu field is Haiku's choice control; its
  // geometry must match Haiku's for the look to fit.
  //
  // Given
  Window window({0, 0, 300, 200}, "fields");
  auto* field = dynamic_cast<widgets::MenuField*>(window.add_child(
      std::make_unique<widgets::MenuField>("size", "Size:", size_menu())));
  auto* framed = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>(
          gfx::Rect{0, 100, 200, 124}, "framed", "Label", size_menu(), true)));
  auto plain = std::make_unique<widgets::Menu>("plain");
  plain->add_item(item("Off", 31));
  plain->item_at(0)->set_enabled(false);
  plain->add_separator_item();
  plain->add_item(item("On", 32));
  auto* first = dynamic_cast<widgets::MenuField*>(
      window.add_child(std::make_unique<widgets::MenuField>("plain", "Plain",
                                                            std::move(plain))));

  // When
  const gfx::Size min = field->min_size();
  field->resize_to(min.w, min.h);
  field->layout(true);
  const gfx::Rect bar = field->menu_bar()->frame();
  const gfx::Size bar_min = field->menu_bar()->min_size();
  const float divider =
      std::ceil(text::TextSystem::get_default().string_width(
          "Size:", text::FontRole::plain)) +
      field->look().default_label_spacing(text::TextSystem::get_default());
  field->set_enabled(false);

  // Then
  EXPECT_EQ(field->menu_item()->label(), "Medium");
  EXPECT_EQ(first->menu_item()->label(), "On");
  EXPECT_EQ(window.key_menu_bar(), nullptr);
  EXPECT_EQ(field->divider(), divider);
  EXPECT_EQ(bar.x0, divider + 2);
  EXPECT_EQ(bar.y0, 2);
  EXPECT_EQ(min.w, bar_min.w + divider + 4);
  EXPECT_EQ(min.h, bar_min.h + 4);
  EXPECT_EQ(field->max_size().w, layout::size_unlimited);
  EXPECT_EQ(framed->divider(), 99);
  EXPECT_EQ(framed->menu_bar()->frame().x0, 101);
  EXPECT_EQ(framed->menu_bar()->frame().x1, 198);
  EXPECT_FALSE(field->is_enabled());
  EXPECT_FALSE(field->menu_bar()->is_enabled());
}

constexpr std::uint32_t disable_field = four_char_code("DSFD");
constexpr std::uint32_t go_field_menu = four_char_code("GOFM");

// A window with a menu field "Size:" at (10, 100), 200 wide, a fixed bar,
// with size_menu(); the field has the focus. It records the messages
// 21 .. 23 and answers msg_ask with the field's label, whether it tracks, the
// open popups and the last one's frame, the bar item's frame and the menu
// items' frames on the screen while open, and the focus view's name. On
// go_field_menu it opens the field's menu with go() at the message's
// "where" (auto invoke) and records the labels go() reports done ("-" for
// none); it answers whether the bar's item is selected and the menu tracks
// after go().
class FieldWindow : public Window {
 public:
  FieldWindow() : Window({0, 0, 400, 300}, "field") {
    field_ = dynamic_cast<widgets::MenuField*>(
        add_child(std::make_unique<widgets::MenuField>(
            gfx::Rect{10, 100, 210, 124}, "field", "Size:", size_menu(),
            true)));
    field_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what >= 21 && message->what <= 23) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == disable_field) {
      field_->set_enabled(false);
      return;
    }
    if (message->what == go_field_menu) {
      auto* menu = dynamic_cast<widgets::PopUpMenu*>(field_->menu());
      const gfx::Point where = message->get_point("where", {0, 0});
      if (menu == nullptr ||
          !menu->go(where, {.auto_invoke = true},
                    [this](widgets::MenuItem* item) {
                      done_.push_back(item != nullptr ? item->label() : "-");
                    })
               .has_value()) {
        done_.emplace_back("Go() failed");
      }
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_string("label", field_->menu_item()->label());
    (void)reply.add_bool("tracking", field_->menu_bar()->is_tracking());
    (void)reply.add_bool("barSelected", SelectedItem::of(field_->menu_item()));
    auto* pop_up = dynamic_cast<widgets::PopUpMenu*>(field_->menu());
    (void)reply.add_bool("goTracking",
                         pop_up != nullptr && pop_up->is_tracking());
    for (const std::string& done : done_) {
      (void)reply.add_string("done", done);
    }
    (void)reply.add_int32("popups", count_popups());
    if (count_popups() > 0) {
      (void)reply.add_rect("last", popup_at(count_popups() - 1)->frame());
    }
    const gfx::Rect item = field_->menu_item()->frame();
    const gfx::Point item_origin =
        field_->menu_bar()->convert_to_screen({item.x0, item.y0});
    (void)reply.add_rect(
        "item", {item_origin.x, item_origin.y, item_origin.x + item.width(),
                 item_origin.y + item.height()});
    const gfx::Rect bar = field_->menu_bar()->bounds();
    const gfx::Point bar_origin =
        field_->menu_bar()->convert_to_screen({bar.x0, bar.y0});
    (void)reply.add_rect(
        "bar", {bar_origin.x, bar_origin.y, bar_origin.x + bar.width(),
                bar_origin.y + bar.height()});
    // whether the field fills its label in menu_selected_background: in
    // its own list, the first one drawn, before its bar's
    const gfx::extension::Caps caps;
    const look::Palette palette = look::Palette::current();
    gfx::Canvas probe({0, 0, 1, 1});
    probe.fill_rect(
        {0, 0, 1, 1},
        {.color = palette.get(look::ColorRole::menu_selected_background)});
    const std::string probe_dump = gfx::dump_text(*probe.finish());
    const std::size_t color_at = probe_dump.find("color=");
    const std::string color = probe_dump.substr(
        color_at, probe_dump.find(')', color_at) - color_at + 1);
    const std::string tree = gfx::dump_text(
        *field_->record_tree({.caps = caps,
                              .palette = palette,
                              .text = text::TextSystem::get_default(),
                              .scale = 1}));
    const std::size_t own = tree.find("DrawList offset=");
    const std::string field =
        tree.substr(own, tree.find("DrawList offset=", own + 1) - own);
    bool label_highlighted = false;
    for (std::size_t at = 0; at < field.size();) {
      const std::size_t end = std::min(field.find('\n', at), field.size());
      const std::string line = field.substr(at, end - at);
      if (line.starts_with("  FillRect rect=[0 ") &&
          line.find(color) != std::string::npos) {
        label_highlighted = true;
      }
      at = end + 1;
    }
    (void)reply.add_bool("labelHighlighted", label_highlighted);
    widgets::Menu* menu = field_->menu();
    for (std::int32_t i = 0; i < menu->count_items(); i++) {
      const gfx::Rect frame = menu->item_at(i)->frame();
      const gfx::Point origin =
          menu->window() != nullptr
              ? menu->convert_to_screen({frame.x0, frame.y0})
              : gfx::Point{0, 0};
      (void)reply.add_rect("items",
                           {origin.x, origin.y, origin.x + frame.width(),
                            origin.y + frame.height()});
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    (void)reply.add_string(
        "focus", current_focus() != nullptr ? current_focus()->name() : "");
    (void)message->send_reply(reply);
  }

 private:
  widgets::MenuField* field_ = nullptr;
  std::vector<std::int32_t> chosen_;
  std::vector<std::string> done_;
};

// The state a FieldWindow answers.
struct FieldState {
  std::string label;
  bool tracking = false;
  std::int32_t popups = -1;
  gfx::Rect last{};
  gfx::Rect item{};
  gfx::Rect bar{};
  std::vector<gfx::Rect> items;
  std::vector<std::int32_t> chosen;
  std::string focus;
  bool bar_selected = false;
  bool go_tracking = false;
  bool label_highlighted = false;
  std::vector<std::string> done;
};

class RunningField {
 public:
  RunningField() : window_(*Looper::run(std::make_unique<FieldWindow>())) {}

  ~RunningField() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
  }
  RunningField(const RunningField&) = delete;
  RunningField& operator=(const RunningField&) = delete;
  RunningField(RunningField&&) = delete;
  RunningField& operator=(RunningField&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where) {
    mouse(msg_mouse_down, where, 1);
    mouse(msg_mouse_up, where, 0);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  void go_menu(gfx::Point where) {
    Message message(go_field_menu);
    (void)message.add_point("where", where);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  FieldState ask() {
    // Twice, as RunningMenus::ask().
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    FieldState state;
    state.label = reply.get_string("label", "?");
    state.tracking = reply.get_bool("tracking", false);
    state.popups = reply.get_int32("popups", -1);
    state.last = reply.get_rect("last", {});
    state.item = reply.get_rect("item", {});
    state.bar = reply.get_rect("bar", {});
    state.label_highlighted = reply.get_bool("labelHighlighted", false);
    for (std::int32_t i = 0; auto item = reply.find_rect("items", i); i++) {
      state.items.push_back(*item);
    }
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    state.focus = reply.get_string("focus", "?");
    state.bar_selected = reply.get_bool("barSelected", true);
    state.go_tracking = reply.get_bool("goTracking", false);
    for (std::int32_t i = 0; auto done = reply.find_string("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  Messenger window_;
};

gfx::Point center(const gfx::Rect& rect) {
  return {(rect.x0 + rect.x1) / 2, (rect.y0 + rect.y1) / 2};
}

TEST(MenuFieldTest, ChoosingAnItemChangesTheLabel) {
  // What is tested: A click on the bar of a menu field showing "Medium",
  // then a click on "Large" in the opened menu; Down, Up, Up and Enter
  // while the field has the focus; the field disabled and clicked.
  // Success criteria: The click opens the pop-up menu so that "Medium"
  // lies exactly over the bar's item, moved 8 pixels left as in Haiku
  // (for the check mark), and keeps it open (the release is in the
  // field). Choosing "Large" sends its message (23), closes the
  // menu and shows "Large". Down opens the menu without a selection; Up
  // selects the last item, then "Medium"; Enter chooses it (22), and the
  // field has the focus again. A disabled field does not open.
  // Why it matters: The menu field is how a user picks one of several
  // options, with the mouse or the keyboard.
  //
  // Given
  RunningField field;
  const FieldState before = field.ask();

  // When
  field.click(center(before.item));
  const FieldState opened = field.ask();
  ASSERT_EQ(opened.items.size(), 3U);
  field.click(center(opened.items[2]));
  const FieldState chosen = field.ask();
  field.key(keys::down_arrow);
  const FieldState key_opened = field.ask();
  field.key(keys::up_arrow);
  field.key(keys::up_arrow);
  field.key(keys::enter);
  const FieldState key_chosen = field.ask();
  field.send(disable_field);
  field.click(center(before.item));
  const FieldState disabled = field.ask();

  // Then
  EXPECT_EQ(before.label, "Medium");
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.items[1].y0, before.item.y0);
  EXPECT_EQ(opened.items[1].x0, before.item.x0 - 8);
  EXPECT_EQ(opened.last.y0, opened.items[0].y0 - 1);
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.label, "Large");
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{23}));
  EXPECT_TRUE(key_opened.tracking);
  EXPECT_EQ(key_opened.popups, 1);
  EXPECT_EQ(key_opened.focus, "_mc_mb_");
  EXPECT_EQ(key_chosen.label, "Medium");
  EXPECT_EQ(key_chosen.chosen, (std::vector<std::int32_t>{23, 22}));
  EXPECT_EQ(key_chosen.focus, "field");
  EXPECT_FALSE(disabled.tracking);
  EXPECT_EQ(disabled.popups, 0);
}

TEST(MenuFieldTest, AClickAnywhereOnTheBarOpensTheMenu) {
  // What is tested: A click on the bar of a menu field showing "Medium",
  // 4 pixels before the bar's right end, far beside the item's label.
  // Success criteria: The menu opens and stays open, as with a click on
  // the label.
  // Why it matters: The bar is one button; a look draws it over its
  // whole width (macOS's popup button). The tracker took the item under
  // the mouse instead of the bar's only item: it decided in MenuBar's
  // constructor whether the bar was a menu field's, before it was one,
  // so a click beside the label did nothing (the macOS look's desktop
  // test, 2026-12-04).
  //
  // Given
  RunningField field;
  const FieldState before = field.ask();
  ASSERT_GT(before.bar.x1 - 4, before.item.x1 + 20);

  // When
  field.click({before.bar.x1 - 4, (before.bar.y0 + before.bar.y1) / 2});
  const FieldState opened = field.ask();

  // Then
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
}

// The marks MarginLook drew: their margin and flags.
struct DrawnMark {
  gfx::Rect margin;
  look::ControlStateFlags flags;
};
std::vector<DrawnMark>& marks() {
  static std::vector<DrawnMark> value;
  return value;
}

// A look with wider menu item margins (30 left, 3 top, 20 right, 1 bottom)
// that records the marks it draws into marks.
class MarginLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "menu-margins",
            .display_name = "Menu margins",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::Insets menu_item_margins(
      const text::TextSystem& /*text*/) const override {
    return {.left = 30, .top = 3, .right = 20, .bottom = 1};
  }

  void draw_menu_item_mark(look::DrawContext& /*context*/,
                           const gfx::Rect& margin, const gfx::Color& /*color*/,
                           look::ControlStateFlags flags) const override {
    marks().push_back({margin, flags});
  }
};

// The look "menu-margins" registered once.
void register_margin_look() {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("menu-margins",
               [] { return std::make_shared<const MarginLook>(); })
          .has_value();
  (void)registered;
}

// A menu item whose label's place the test may ask for.
class PlacedItem : public widgets::MenuItem {
 public:
  using widgets::MenuItem::content_location;
  using widgets::MenuItem::MenuItem;
};

TEST(MenuItemLookTest, TheMarginsAndTheMarkAreHaikusByDefault) {
  // What is tested: ControlLook's menu_item_margins() with a label spacing
  // of 5, and its draw_menu_item_mark() in a margin {0, 0, 14, 20}, recorded.
  // Success criteria: Haiku's margins {12, 2, 17, 0} (2.3, a third and ten
  // thirds of the spacing, rounded up); one polyline of width 2, Haiku's
  // check mark, in the margin.
  // Why it matters: A look that does not set them keeps Haiku's menus
  // pixel for pixel (L8).
  //
  // Given
  const test::StubLook look;
  const FixedTextSystem text;
  gfx::Canvas canvas({0, 0, 14, 20});
  const gfx::extension::Caps caps;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 1};

  // When
  const look::Insets margins = look.menu_item_margins(text);
  look.draw_menu_item_mark(context, {0, 0, 14, 20}, gfx::Color{0, 0, 0, 1}, {});
  const std::string dump = gfx::dump_text(*canvas.finish());

  // Then
  EXPECT_EQ(look.default_label_spacing(text), 5);
  EXPECT_EQ(margins, (look::Insets{12, 2, 17, 0}));
  EXPECT_NE(dump.find("StrokePolyline"), std::string::npos) << dump;
  EXPECT_NE(dump.find("width=2"), std::string::npos) << dump;
}

TEST(MenuItemLookTest, TheLooksMarginsAndMarkShapeTheItems) {
  // What is tested: A menu with "One" and "Two" (marked) made while the
  // current look is one with margins {30, 3, 20, 1} that records its
  // marks; laid out and recorded.
  // Success criteria: The menu's item margins are the look's; a label
  // starts 30 right of its item; the look draws one mark, for "Two", in
  // its left margin ({x0, y0, x0 + 30, y1} of the item), not disabled.
  // Why it matters: macOS's menus have a wider column for the check mark
  // than Haiku's, and draw it otherwise (18.16).
  //
  // Given
  register_margin_look();
  const test::ScopedLook look("menu-margins");
  marks().clear();
  widgets::Menu menu("menu");
  (void)menu.add_item(std::make_unique<PlacedItem>("One", nullptr));
  auto owned = std::make_unique<PlacedItem>("Two", nullptr);
  PlacedItem* two = owned.get();
  ASSERT_TRUE(menu.add_item(std::move(owned)));
  two->set_marked(true);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;

  // When
  menu.resize_to_preferred();
  (void)menu.record_tree({.caps = caps,
                          .palette = look::Palette::light(),
                          .text = text,
                          .scale = 1});
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  menu.get_item_margins(&left, &top, &right, &bottom);

  // Then
  EXPECT_EQ((look::Insets{left, top, right, bottom}),
            (look::Insets{30, 3, 20, 1}));
  const gfx::Rect frame = two->frame();
  EXPECT_EQ(two->content_location().x, frame.x0 + 30);
  ASSERT_EQ(marks().size(), 1U);
  EXPECT_EQ(marks()[0].margin,
            (gfx::Rect{frame.x0, frame.y0, frame.x0 + 30, frame.y1}));
  EXPECT_FALSE(marks()[0].flags.has(look::ControlState::disabled));
}

TEST(MenuItemLookTest, AWiderMarginKeepsTheFieldsLabelInPlace) {
  // What is tested: A click on a menu field's bar, the field made while
  // the current look's item margin is 30 on the left, wider than Haiku's
  // with the same label spacing.
  // Success criteria: The pop-up opens 8 left of the bar's item and by
  // what 30 exceeds Haiku's margin with the look's spacing, so that
  // "Medium" in it starts where it does on the bar.
  // Why it matters: The menu field lines its label up with the open
  // menu's (Haiku: 8 for its check mark column); a wider column must not
  // shift the text.
  //
  // Given
  register_margin_look();
  const test::ScopedLook look("menu-margins");
  RunningField field;
  const FieldState before = field.ask();
  const MarginLook margins;
  const float haiku =
      margins
          .look::ControlLook::menu_item_margins(text::TextSystem::get_default())
          .left;

  // When
  field.click(center(before.item));
  const FieldState opened = field.ask();

  // Then
  ASSERT_EQ(opened.items.size(), 3U);
  EXPECT_EQ(opened.items[1].x0, before.item.x0 - 8 - (30 - haiku));
}

// A look that leaves a menu field's label unhighlighted while its menu is
// open.
class PlainLabelLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "plain-label",
            .display_name = "Plain label",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool highlights_menu_field_label() const override { return false; }
};

TEST(MenuFieldTest, ALookMayLeaveTheLabelUnhighlighted) {
  // What is tested: A click on the bar of a menu field opening its menu,
  //   with the default look and with one whose highlights_menu_field_label()
  //   is false; the field recorded while the menu is open.
  // Success criteria: With the default the label is filled with
  //   menu_selected_background (BeOS R5, Haiku); with the other look it is
  //   not, and the menu is open all the same.
  // Why it matters: macOS does not highlight a popup button's label; the
  //   macOS look's menu field showed it blue while its menu was open (its
  //   desktop test, 2026-12-04).
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("plain-label",
               [] { return std::make_shared<const PlainLabelLook>(); })
          .has_value();
  (void)registered;
  const auto opened = [] {
    RunningField field;
    const FieldState before = field.ask();
    field.click(center(before.item));
    return field.ask();
  };

  // When
  const FieldState highlighted = opened();
  FieldState plain;
  {
    const test::ScopedLook look("plain-label");
    plain = opened();
  }

  // Then
  EXPECT_TRUE(highlighted.tracking);
  EXPECT_TRUE(highlighted.label_highlighted);
  EXPECT_TRUE(plain.tracking);
  EXPECT_FALSE(plain.label_highlighted);
}

TEST(MenuFieldTest, GoOnTheFieldsMenuStaysInThatMenu) {
  // What is tested: With a ManualClock: window code opens the menu of a
  // menu field showing "Medium" with go() at (250, 150), away from the
  // field (auto invoke); the clock is advanced past the click time; the
  // mouse is moved over the field's bar, pressed and released there.
  // The menu is opened again the same way, the mouse moved over the bar,
  // then onto "Large" and clicked.
  // Success criteria: go() opens the menu without the field's bar
  // tracking. With the mouse over the bar the menu stays open and the
  // bar's item is not selected; released over the bar, the menu closes
  // with nothing chosen ("-"), not with the bar's item. The second time
  // "Large" is chosen (23) and reported done, the field shows "Large",
  // and the bar's item is not selected afterwards.
  // Why it matters: go() on a menu that has a supermenu (here the field's
  // bar) is supported: the tracking must stay in the menu go() opened.
  // Climbing into the bar selected its item, left it selected after the
  // menu closed and could report the bar's item as the choice (open
  // question Q11 of the defect analysis of 2026-11-30).
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningField field;
    const FieldState before = field.ask();

    // When
    field.go_menu({250, 150});
    const FieldState opened = field.ask();
    clock.advance(1s);
    field.mouse(msg_mouse_moved, center(before.item), 0);
    const FieldState over_bar = field.ask();
    field.mouse(msg_mouse_down, center(before.item), 1);
    field.mouse(msg_mouse_up, center(before.item), 0);
    const FieldState released_over_bar = field.ask();
    field.go_menu({250, 150});
    const FieldState reopened = field.ask();
    ASSERT_EQ(reopened.items.size(), 3U);
    clock.advance(1s);
    field.mouse(msg_mouse_moved, center(before.item), 0);
    field.mouse(msg_mouse_moved, center(reopened.items[2]), 0);
    field.click(center(reopened.items[2]));
    const FieldState chosen = field.ask();

    // Then
    EXPECT_EQ(before.label, "Medium");
    EXPECT_TRUE(opened.go_tracking);
    EXPECT_FALSE(opened.tracking);
    EXPECT_EQ(opened.popups, 1);
    EXPECT_TRUE(over_bar.go_tracking);
    EXPECT_EQ(over_bar.popups, 1);
    EXPECT_FALSE(over_bar.bar_selected);
    EXPECT_FALSE(released_over_bar.go_tracking);
    EXPECT_EQ(released_over_bar.popups, 0);
    EXPECT_FALSE(released_over_bar.bar_selected);
    EXPECT_EQ(released_over_bar.label, "Medium");
    EXPECT_TRUE(released_over_bar.chosen.empty());
    EXPECT_EQ(released_over_bar.done, (std::vector<std::string>{"-"}));
    EXPECT_TRUE(reopened.go_tracking);
    EXPECT_FALSE(chosen.go_tracking);
    EXPECT_FALSE(chosen.tracking);
    EXPECT_EQ(chosen.popups, 0);
    EXPECT_FALSE(chosen.bar_selected);
    EXPECT_EQ(chosen.label, "Large");
    EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{23}));
    EXPECT_EQ(chosen.done, (std::vector<std::string>{"-", "Large"}));
  }
  Clock::set_default(nullptr);
}

TEST(MenuTest, AMenuIsNotRedrawnAfterSticky) {
  // What is tested: is_redraw_after_sticky() of a new menu.
  // Success criteria: False.
  // Why it matters: Haiku's BMenu answers false; ported code that asks
  // must get the same answer.
  //
  // Given
  const widgets::Menu menu("menu");

  // When
  const bool redraw = ngui::widgets::Menu::is_redraw_after_sticky();

  // Then
  EXPECT_FALSE(redraw);
}

TEST(MenuTest, ShortcutSymbolsFollowTheCommandKey) {
  // What is tested: A menu with a Command shortcut and one with a Control
  // shortcut, each laid out with Alt as the Command key (the default) and
  // with CommandKey::control; the symbols beside the shortcuts.
  // Success criteria: With Alt the Command shortcut shows the Alt symbol
  // (17 pixels wide) and the Control shortcut the Ctrl symbol (22 pixels);
  // with Control the two swap, so the Command menu grows by 5 pixels and
  // the Control menu shrinks by 5. On macOS the Command shortcut shows ⌘,
  // as wide as Alt, and the setting changes nothing. ⌘ is an image of its
  // own.
  // Why it matters: A menu shows the key the user presses; with Ctrl as
  // Command it must say Ctrl, not Alt.
  //
  // Given
  const auto width_of = [](Modifier modifier) {
    widgets::Menu menu("Edit");
    menu.add_item(item("Copy", 1, 'C', modifier));
    return menu.preferred_size().w;
  };
  const float command_with_alt = width_of(Modifier::command);
  const float control_with_alt = width_of(Modifier::control);
  const widgets::details::MenuSymbol command_symbol_with_alt =
      widgets::details::command_symbol();
  const widgets::details::MenuSymbol control_symbol_with_alt =
      widgets::details::control_symbol();

  // When
  Application::set_command_key(CommandKey::control);
  const float command_with_ctrl = width_of(Modifier::command);
  const float control_with_ctrl = width_of(Modifier::control);
  const widgets::details::MenuSymbol command_symbol_with_ctrl =
      widgets::details::command_symbol();
  const widgets::details::MenuSymbol control_symbol_with_ctrl =
      widgets::details::control_symbol();
  Application::set_command_key(CommandKey::alt);

  // Then
  EXPECT_EQ(
      widgets::details::menu_symbol_width(
          widgets::details::MenuSymbol::command),
      widgets::details::menu_symbol_width(widgets::details::MenuSymbol::alt));
  EXPECT_NE(widgets::details::menu_symbol_image(
                widgets::details::MenuSymbol::command),
            gfx::ImageHandle{});
  EXPECT_NE(
      widgets::details::menu_symbol_image(
          widgets::details::MenuSymbol::command),
      widgets::details::menu_symbol_image(widgets::details::MenuSymbol::alt));
  EXPECT_NE(
      widgets::details::menu_symbol_image(
          widgets::details::MenuSymbol::command),
      widgets::details::menu_symbol_image(widgets::details::MenuSymbol::menu));
  EXPECT_EQ(control_symbol_with_alt, widgets::details::MenuSymbol::control);
  EXPECT_EQ(control_with_alt - command_with_alt, 5);
#ifdef __APPLE__
  EXPECT_EQ(command_symbol_with_alt, widgets::details::MenuSymbol::command);
  EXPECT_EQ(command_symbol_with_ctrl, widgets::details::MenuSymbol::command);
  EXPECT_EQ(control_symbol_with_ctrl, widgets::details::MenuSymbol::control);
  EXPECT_EQ(command_with_ctrl, command_with_alt);
  EXPECT_EQ(control_with_ctrl, control_with_alt);
#else
  EXPECT_EQ(command_symbol_with_alt, widgets::details::MenuSymbol::alt);
  EXPECT_EQ(command_symbol_with_ctrl, widgets::details::MenuSymbol::control);
  EXPECT_EQ(control_symbol_with_ctrl, widgets::details::MenuSymbol::alt);
  EXPECT_EQ(command_with_ctrl, command_with_alt + 5);
  EXPECT_EQ(control_with_ctrl, control_with_alt - 5);
#endif
}

}  // namespace
