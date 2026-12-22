/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of MenuBar: tracking with the mouse and the keyboard, sticky
// mode, menus that end, begin or change while they are open, shortcuts,
// and the overflow menu.

#include <libngui/widgets/menu_bar.hpp>

#include "support/menu_items.hpp"
#include "support/one_slot.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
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
using namespace ngui::test::menu;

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
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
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
    (void)add_modifiers(message, modifiers);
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
  // Success criteria: The press opens the File menu in a popup below its title,
  // with Haiku's one pixel border: at (0, 16), 88 × 73 (the menu 86 × 71).
  // Releasing on "Open" sends its message (2) to the window and closes the
  // popup; menus_beginning() and menus_ended() are called once each. Why it
  // matters: This is the most common way to use a menu.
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
  const ScopedDefault<Clock> scoped_clock(&clock);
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
    EXPECT_EQ(moved.selected, (std::vector<std::string>{"File", "Recent"}));
    EXPECT_EQ(halfway.popups, 2);
    EXPECT_EQ(halfway.selected, (std::vector<std::string>{"File", "Recent"}));
    EXPECT_EQ(later.popups, 1);
    EXPECT_EQ(later.selected, (std::vector<std::string>{"File", "Quit"}));
    EXPECT_TRUE(later.tracking);
  }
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
constexpr std::uint32_t reopen_when_ended = four_char_code("ROPE");
constexpr std::uint32_t move_view_when_ended = four_char_code("MVVE");
constexpr std::uint32_t replace_view = four_char_code("RPLV");

// A running window whose bar (its width) has "File" (New: 1), "Edit"
// (Cut: 2), "View" (Zoom: 3) and "Help" (4, no submenu). msg_resize makes
// the window "width" wide; remove_view takes the third item ("View") out
// of the bar. After drop_bar_when_ended, menus_ended() removes and destroys
// the bar; after rebuild_bar_when_ended, it replaces the bar's items with
// "Other"; after reopen_when_ended, it opens "File" again; after
// move_view_when_ended, it moves the third item to the front. replace_view
// replaces the third item by "New". It answers msg_ask with whether it has the
// bar, the bar's items, the items in the overflow menu, the frames of "Edit"
// and "»", the open popups, the selected items from the bar down, what it got,
// whether each submenu's superitem is its item, how "View" came out (and the
// label of what was removed) and the bar's minimum width.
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
    if (message->what == replace_view) {
      const std::unique_ptr<widgets::MenuItem> old =
          bar_->replace_item(2, item("New", 3));
      removed_ = old != nullptr ? old->label() : "-";
      return;
    }
    if (message->what == drop_bar_when_ended ||
        message->what == rebuild_bar_when_ended ||
        message->what == reopen_when_ended ||
        message->what == move_view_when_ended) {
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
    const std::uint32_t when_ended = std::exchange(when_ended_, 0);
    if (when_ended == reopen_when_ended) {
      reopened_ = bar_->perform_accessible_item_action(
                          0, accessibility::AccessibleAction::click, Message())
                      .has_value();
    } else if (when_ended == move_view_when_ended) {
      (void)bar_->add_item(bar_->remove_item(2), 0);
    } else if (when_ended == drop_bar_when_ended && bar_ != nullptr) {
      (void)remove_child(bar_);
      bar_ = nullptr;
    } else if (when_ended == rebuild_bar_when_ended && bar_ != nullptr) {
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
    (void)reply.add_bool("reopened", reopened_);
    (void)reply.add_float("minWidth", bar_->min_size().w);
    (void)reply.add_float("preferredWidth", bar_->preferred_size().w);
    (void)message->send_reply(reply);
  }

  widgets::MenuBar* bar_ = nullptr;
  std::vector<std::int32_t> chosen_;
  bool removed_whole_ = false;
  bool reopened_ = false;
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
  bool reopened = false;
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
  state.reopened = reply.get_bool("reopened", false);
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
    (void)add_modifiers(message, modifiers);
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
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(narrow.hidden, (std::vector<std::string>{"View", "Help"}));
  EXPECT_EQ(narrow.items,
            (std::vector<std::string>{"File", "Edit", "View", "Help"}));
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
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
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

TEST(MenuBarTest, MenusEndedMayReopenTheMenusOrMoveTheItemThatLeaves) {
  // What is tested: Two running windows 150 wide whose bars have "File",
  // "Edit", "View" and "Help" ("View" and "Help" in the overflow menu), "File"
  // clicked open. In the first, "View" is removed from the bar and
  // menus_ended() opens "File" again; in the second, "View" is replaced by
  // "New" and menus_ended() moves "View" to the front.
  // Success criteria: The first opened the menu again, but it is closed; the
  // bar has "File", "Edit" and "Help", "View" came out with its submenu, and
  // each submenu belongs to its item. In the second "New" is where "View" was
  // moved to, in front.
  // Why it matters: The submenus lent to the overflow menu go back before an
  // item leaves; menus opened again in between showed them there. And the
  // replacement took the index the item had before the hook, which is another
  // item's by then.
  //
  // Given
  const auto open_and_change = [](std::uint32_t when_ended,
                                  std::uint32_t change) {
    const Messenger window = *Looper::run(std::make_unique<OverflowWindow>());
    EXPECT_TRUE(window.send_message(Message(when_ended)).has_value());
    for (const auto& [what, buttons] :
         {std::pair{msg_mouse_down, 1}, std::pair{msg_mouse_up, 0}}) {
      Message message(what);
      (void)message.add_point("where", {10, 8});
      (void)message.add_int32("buttons", buttons);
      EXPECT_TRUE(window.send_message(message).has_value());
    }
    EXPECT_EQ(ask_overflow(window).popups, 1);
    EXPECT_TRUE(window.send_message(Message(change)).has_value());
    OverflowState state = ask_overflow(window);
    (void)window.send_message(msg_quit_requested);
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
    return state;
  };

  // When
  const OverflowState reopened =
      open_and_change(reopen_when_ended, remove_view);
  const OverflowState moved =
      open_and_change(move_view_when_ended, replace_view);

  // Then
  EXPECT_TRUE(reopened.reopened);
  EXPECT_EQ(reopened.popups, 0);
  EXPECT_EQ(reopened.items, (std::vector<std::string>{"File", "Edit", "Help"}));
  EXPECT_TRUE(reopened.removed_whole);
  EXPECT_TRUE(reopened.own);
  EXPECT_EQ(moved.removed, "View");
  EXPECT_EQ(moved.items,
            (std::vector<std::string>{"New", "File", "Edit", "Help"}));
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
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(open.popups, 1);
  EXPECT_TRUE(rebuilt.same_address);
  EXPECT_EQ(rebuilt.popups, 0);
  EXPECT_EQ(rebuilt.items, std::vector<std::string>{"Other"});
  EXPECT_EQ(rebuilt.removed, "-");
}

TEST(MenuBarTest, AHiddenSubmenuWorksAgainWithItsBar) {
  // What is tested: A window 150 wide whose bar has "File", "Edit", "View" and
  // "Help", the last two in the overflow menu: the bar disabled, drawn at 160,
  // enabled and drawn at 150, then drawn at 400 where all items fit.
  // Success criteria: "View" and its submenu are enabled again, in the
  // overflow menu and in the bar.
  // Why it matters: The stand-in took over the disabled state the item had
  // from its bar, and gave it to the submenu for good (defect analysis
  // 2026-12-21T19-10-20, finding 6).
  //
  // Given
  // the bar is as wide as its window
  Window window({0, 0, 150, 200}, "overflow");
  ASSERT_TRUE(
      window.use_backend(std::make_unique<test::PixelBackend>()).has_value());
  window.show();
  auto* bar = dynamic_cast<widgets::MenuBar*>(window.add_child(
      std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 150, 20}, "bar")));
  for (const char* name : {"File", "Edit", "View"}) {
    auto menu = std::make_unique<widgets::Menu>(name);
    menu->add_item(item("Item", 1));
    bar->add_item(std::move(menu));
  }
  bar->add_item(item("Help", 4));
  const auto draw_at = [&](float width) {
    window.resize_to(width, 200);
    // the bar decides what fits as it is drawn
    (void)window.snapshot();
  };

  // When
  bar->set_enabled(false);
  draw_at(160);
  const bool hidden = bar->overflow_item() != nullptr;
  bar->set_enabled(true);
  draw_at(150);
  const bool still_hidden = bar->overflow_item() != nullptr;
  const bool in_overflow =
      still_hidden && bar->overflow_item()->submenu()->item_at(0)->is_enabled();
  draw_at(400);

  // Then
  EXPECT_TRUE(hidden);
  EXPECT_TRUE(still_hidden);
  EXPECT_TRUE(in_overflow);
  EXPECT_EQ(bar->overflow_item(), nullptr);
  EXPECT_TRUE(bar->item_at(2)->is_enabled());
  EXPECT_TRUE(bar->item_at(2)->submenu()->is_enabled());
}

}  // namespace
