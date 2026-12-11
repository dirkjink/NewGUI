/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/menu.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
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

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <libngui/widgets/private/menu_symbols.hpp>
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/one_slot.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

std::unique_ptr<BMenuItem> Item(std::string_view label, std::uint32_t what,
                                uint32 shortcut = 0,
                                BModifierFlags modifiers = {}) {
  return std::make_unique<BMenuItem>(label, std::make_unique<BMessage>(what),
                                     shortcut, modifiers);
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
  BMenu menu("File");
  menu.AddItem(Item("New", 1, 'N', BModifier::Command));
  menu.AddItem(Item("Open", 2));
  menu.AddSeparatorItem();
  auto recent = std::make_unique<BMenu>("Recent");
  recent->AddItem(Item("a.txt", 3));
  menu.AddItem(std::move(recent));
  menu.AddItem(Item("Quit", 4, 'Q', BModifier::Command));
  BMenu row("bar", BMenuLayout::InRow);
  row.AddItem(Item("File", 5));
  row.AddItem(Item("Edit", 6));
  BWindow window({0, 0, 300, 300}, "menus");
  auto* edit =
      static_cast<BMenu*>(window.AddChild(std::make_unique<BMenu>("Edit")));
  edit->AddItem(Item("Cut", 7));
  edit->AddItem(Item("Copy", 8));

  // When
  window.Layout(false);

  // Then
  float left, top, right, bottom;
  menu.GetItemMargins(&left, &top, &right, &bottom);
  EXPECT_EQ((std::vector<float>{left, top, right, bottom}),
            (std::vector<float>{14, 2, 20, 0}));
  EXPECT_EQ(menu.PreferredSize(), (gfx::Size{103, 71}));
  EXPECT_EQ(menu.MinSize(), menu.MaxSize());
  EXPECT_EQ(row.PreferredSize(), (gfx::Size{129, 15}));
  EXPECT_EQ(edit->Frame(), (gfx::Rect{0, 0, 64, 30}));
  EXPECT_EQ(edit->ItemAt(0)->Frame(), (gfx::Rect{0, 0, 64, 15}));
  EXPECT_EQ(edit->ItemAt(1)->Frame(), (gfx::Rect{0, 15, 64, 30}));
  EXPECT_EQ(menu.ItemAt(3)->Label(), "Recent");
  EXPECT_EQ(menu.SubmenuAt(3)->Superitem(), menu.ItemAt(3));
  EXPECT_EQ(menu.SubmenuAt(3)->Supermenu(), &menu);
}

TEST(MenuTest, ItemsCanBeFoundMovedAndRemoved) {
  // What is tested: FindItem() by label and by command (also in a
  // submenu), IndexOf(), RemoveItem() by item and by index, RemoveItems(),
  // MoveItem(), SwapItems(), SortItems().
  // Success criteria: Items in submenus are found; a removed item is
  // given back without a menu and the others move up; moving, swapping
  // and sorting change the order as asked; RemoveItems() destroys them.
  // Why it matters: Programs build and change their menus at run time
  // (recent files, window lists).
  //
  // Given
  BMenu menu("menu");
  menu.AddItem(Item("Charlie", 3));
  menu.AddItem(Item("Alpha", 1));
  auto sub = std::make_unique<BMenu>("Sub");
  sub->AddItem(Item("Bravo", 2));
  menu.AddItem(std::move(sub));
  menu.AddItem(Item("Delta", 4));

  // When / Then
  EXPECT_EQ(menu.FindItem("Bravo"), menu.SubmenuAt(2)->ItemAt(0));
  EXPECT_EQ(menu.FindItem(std::uint32_t{4}), menu.ItemAt(3));
  EXPECT_EQ(menu.FindItem("Echo"), nullptr);
  EXPECT_EQ(menu.IndexOf(menu.SubmenuAt(2)), 2);

  std::unique_ptr<BMenuItem> alpha = menu.RemoveItem(menu.ItemAt(1));
  ASSERT_NE(alpha, nullptr);
  EXPECT_EQ(alpha->Menu(), nullptr);
  EXPECT_EQ(menu.CountItems(), 3);
  EXPECT_EQ(menu.ItemAt(1)->Label(), "Sub");
  EXPECT_TRUE(menu.AddItem(std::move(alpha), 0));

  EXPECT_TRUE(menu.MoveItem(0, 3));
  EXPECT_EQ(menu.ItemAt(3)->Label(), "Alpha");
  EXPECT_TRUE(menu.SwapItems(0, 3));
  EXPECT_EQ(menu.ItemAt(0)->Label(), "Alpha");
  EXPECT_EQ(menu.ItemAt(3)->Label(), "Charlie");
  menu.SortItems([](const BMenuItem* a, const BMenuItem* b) {
    return a->Label().compare(b->Label());
  });
  std::vector<std::string> labels;
  labels.reserve(static_cast<std::size_t>(menu.CountItems()));
  for (int32 i = 0; i < menu.CountItems(); i++) {
    labels.push_back(menu.ItemAt(i)->Label());
  }
  EXPECT_EQ(labels,
            (std::vector<std::string>{"Alpha", "Charlie", "Delta", "Sub"}));

  std::unique_ptr<BMenuItem> delta = menu.RemoveItem(2);
  EXPECT_EQ(delta->Label(), "Delta");
  EXPECT_TRUE(menu.RemoveItems(0, 10));
  EXPECT_EQ(menu.CountItems(), 0);
  EXPECT_EQ(menu.RemoveItem(0), nullptr);
}

TEST(MenuTest, RemoveItemsTakesAnyCount) {
  // What is tested: RemoveItems() of a menu with four items, at the
  // limits of int32: from index 2 the largest count, then from the
  // smallest index a count of 0, then from index -1 the largest count.
  // Success criteria: The largest count from 2 removes the last two
  // items and succeeds; a count of 0 from the smallest index removes
  // nothing and fails; the largest count from -1 removes the rest.
  // Why it matters: "All from here on" is naturally asked with the
  // largest count. The last index, index + count - 1, overflowed (undefined
  // behavior): the first call removed nothing, the second the first item.
  //
  // Given
  BMenu menu("menu");
  for (std::uint32_t i = 1; i <= 4; i++) {
    menu.AddItem(Item("Item", i));
  }
  constexpr int32 kLargest = std::numeric_limits<int32>::max();
  constexpr int32 kSmallest = std::numeric_limits<int32>::min();

  // When
  const bool fromTwo = menu.RemoveItems(2, kLargest);
  const int32 afterFromTwo = menu.CountItems();
  const bool none = menu.RemoveItems(kSmallest, 0);
  const int32 afterNone = menu.CountItems();
  const bool fromBefore = menu.RemoveItems(-1, kLargest);

  // Then
  EXPECT_TRUE(fromTwo);
  EXPECT_EQ(afterFromTwo, 2);
  EXPECT_FALSE(none);
  EXPECT_EQ(afterNone, 2);
  EXPECT_TRUE(fromBefore);
  EXPECT_EQ(menu.CountItems(), 0);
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
  BMenu menu("menu");
  auto size = std::make_unique<BMenu>("Size");
  size->SetLabelFromMarked(true);
  size->AddItem(Item("Small", 1));
  size->AddItem(Item("Large", 2));
  BMenu* sizes = size.get();
  menu.AddItem(std::move(size));
  BMenuItem* superitem = menu.ItemAt(0);
  BMenu checks("checks");
  checks.AddItem(Item("Bold", 3));
  checks.AddItem(Item("Italic", 4));

  // When / Then
  EXPECT_TRUE(sizes->IsRadioMode());
  EXPECT_EQ(superitem->Label(), "Size");
  sizes->ItemAt(0)->SetMarked(true);
  EXPECT_EQ(superitem->Label(), "Small");
  sizes->ItemAt(1)->SetMarked(true);
  EXPECT_FALSE(sizes->ItemAt(0)->IsMarked());
  EXPECT_EQ(sizes->FindMarkedIndex(), 1);
  EXPECT_EQ(superitem->Label(), "Large");
  auto huge = Item("Huge", 5);
  huge->SetMarked(true);
  sizes->AddItem(std::move(huge));
  EXPECT_EQ(sizes->FindMarked()->Label(), "Huge");
  EXPECT_FALSE(sizes->ItemAt(1)->IsMarked());

  checks.ItemAt(0)->SetMarked(true);
  checks.ItemAt(1)->SetMarked(true);
  EXPECT_TRUE(checks.ItemAt(0)->IsMarked());
  EXPECT_TRUE(checks.ItemAt(1)->IsMarked());

  sizes->SetEnabled(false);
  EXPECT_FALSE(sizes->ItemAt(0)->IsEnabled());
  EXPECT_FALSE(superitem->IsEnabled());
  EXPECT_TRUE(menu.IsEnabled());
  BSeparatorItem separator;
  separator.SetEnabled(true);
  EXPECT_FALSE(separator.IsEnabled());
}

TEST(MenuTest, InvokingSendsTheMessageToTheWindow) {
  // What is tested: A menu in a window whose items have no target, and
  // an item targeting a running looper: Invoke() of an enabled item,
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
  const BMenuItem* source = nullptr;
  auto looper = std::make_unique<RecordingLooper>(record);
  looper->action = [&](BMessage& message) {
    std::scoped_lock guard(lock);
    index = message.GetInt32("index", -1);
    source = static_cast<const BMenuItem*>(*message.FindPointer("source"));
  };
  const BMessenger target = *BLooper::Run(std::move(looper));
  BWindow window({0, 0, 300, 300}, "menus");
  auto* menu =
      static_cast<BMenu*>(window.AddChild(std::make_unique<BMenu>("menu")));
  menu->SetRadioMode(true);
  menu->AddItem(Item("First", 1));
  menu->AddItem(Item("Second", 2));
  menu->AddItem(std::make_unique<BMenuItem>("Empty", nullptr));
  BMenuItem* second = menu->ItemAt(1);
  second->SetTarget(target);

  // When
  const bool targetsWindow =
      menu->ItemAt(0)->Messenger() == BMessenger(&window);
  const bool sent = second->Invoke().has_value();
  const bool secondMarked = second->IsMarked();
  menu->ItemAt(0)->SetEnabled(false);
  const bool disabledSent = menu->ItemAt(0)->Invoke().has_value();
  const bool emptySent = menu->ItemAt(2)->Invoke().has_value();
  ASSERT_TRUE(record->WaitFor(1));
  ASSERT_TRUE(target.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(target.WaitForLooperQuit(5s).has_value());

  // Then
  EXPECT_TRUE(targetsWindow);
  EXPECT_TRUE(sent);
  EXPECT_FALSE(disabledSent);
  EXPECT_FALSE(emptySent);
  EXPECT_EQ(record->Received(), (std::vector<std::string>{"looper:2"}));
  EXPECT_EQ(index, 1);
  EXPECT_EQ(source, second);
  EXPECT_TRUE(secondMarked);
  EXPECT_TRUE(menu->ItemAt(2)->IsMarked());
}

// Whether \a item is selected: IsSelected() is protected, as in Haiku.
struct SelectedItem : BMenuItem {
  static bool Of(const BMenuItem* item) {
    return (item->*(&SelectedItem::IsSelected))();
  }
};

constexpr std::uint32_t kAsk = FourCharCode("ASK ");
constexpr std::uint32_t kRemoveShortcut = FourCharCode("RMSC");
constexpr std::uint32_t kMoveFile = FourCharCode("MVFL");
constexpr std::uint32_t kDropBarWhenEnded = FourCharCode("DRPB");
constexpr std::uint32_t kDisableSubmenus = FourCharCode("DSSM");
constexpr std::uint32_t kRemoveBar = FourCharCode("RMBR");

// A window with a menu bar "File" (New, Open, separator, Recent > a.txt,
// b.txt, Quit) and "Edit" (Cut) at the top, triggers enabled; the items
// send 1 .. 6 to it. Below the bar a button "button" has the focus. With
// \a shortcuts, New has Command+N, Open Command+O but is disabled, and the
// window has Command+K (7) and D without Command (8). It records what it
// gets and answers kAsk with the open popups, whether the bar tracks, the
// frame of the last popup, its menu hooks, the selected items from the bar
// down and the focus view's name. kRemoveShortcut removes Command+K.
// kMoveFile takes "File" out of the bar and adds it again after "Edit";
// after kDropBarWhenEnded, MenusEnded() removes and destroys the bar.
// kDisableSubmenus disables "Recent" and "Edit". kRemoveBar removes and
// destroys the bar.
class MenuWindow : public BWindow {
 public:
  explicit MenuWindow(bool shortcuts) : BWindow({0, 0, 400, 300}, "menus") {
    auto bar = std::make_unique<BMenuBar>(gfx::Rect{0, 0, 400, 20}, "bar");
    auto file = std::make_unique<BMenu>("File");
    file->AddItem(shortcuts ? Item("New", 1, 'N', BModifier::Command)
                            : Item("New", 1));
    file->AddItem(shortcuts ? Item("Open", 2, 'O', BModifier::Command)
                            : Item("Open", 2));
    if (shortcuts) {
      file->ItemAt(1)->SetEnabled(false);
    }
    file->AddSeparatorItem();
    auto recent = std::make_unique<BMenu>("Recent");
    recent->AddItem(Item("a.txt", 3));
    recent->AddItem(Item("b.txt", 4));
    recent->SetTriggersEnabled(true);
    file->AddItem(std::move(recent));
    file->AddItem(Item("Quit", 5));
    file->SetTriggersEnabled(true);
    auto edit = std::make_unique<BMenu>("Edit");
    edit->AddItem(Item("Cut", 6));
    bar->AddItem(std::move(file));
    bar->AddItem(std::move(edit));
    fBar = static_cast<BMenuBar*>(AddChild(std::move(bar)));
    AddChild(std::make_unique<BButton>(gfx::Rect{10, 100, 90, 130}, "button",
                                       "Button", nullptr))
        ->MakeFocus(true);
    if (shortcuts) {
      AddShortcut('K', BModifier::Command, std::make_unique<BMessage>(7));
      AddShortcut('D', BModifier::NoCommand, std::make_unique<BMessage>(8));
    }
  }

  void MenusBeginning() override { fBeginnings++; }

  void MenusEnded() override {
    fEnds++;
    if (fDropBar && fBar != nullptr) {
      (void)RemoveChild(fBar);
      fBar = nullptr;
    }
  }

  void MessageReceived(BMessage* message) override {
    if (message->what >= 1 && message->what <= 8) {
      fChosen.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == kRemoveShortcut) {
      RemoveShortcut('k', BModifier::Command);
      return;
    }
    if (message->what == kMoveFile) {
      const int32 file = 0;
      std::unique_ptr<BMenuItem> item = fBar->RemoveItem(file);
      (void)fBar->AddItem(std::move(item), 1);
      return;
    }
    if (message->what == kDropBarWhenEnded) {
      fDropBar = true;
      return;
    }
    if (message->what == kRemoveBar) {
      std::unique_ptr<BView> removed = RemoveChild(fBar);
      fBar = nullptr;
      return;
    }
    if (message->what == kDisableSubmenus) {
      fBar->ItemAt(0)->Submenu()->ItemAt(3)->SetEnabled(false);
      fBar->ItemAt(1)->SetEnabled(false);
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    (void)reply.AddInt32("popups", CountPopups());
    (void)reply.AddBool("tracking", fBar != nullptr && fBar->IsTracking());
    (void)reply.AddBool("bar", fBar != nullptr);
    if (CountPopups() > 0) {
      (void)reply.AddRect("last", PopupAt(CountPopups() - 1)->Frame());
    }
    for (std::int32_t chosen : fChosen) {
      (void)reply.AddInt32("chosen", chosen);
    }
    (void)reply.AddInt32("beginnings", fBeginnings);
    (void)reply.AddInt32("ends", fEnds);
    // the selected items, from the bar down through the open menus
    for (BMenu* menu = fBar; menu != nullptr;) {
      BMenu* next = nullptr;
      for (std::int32_t i = 0; i < menu->CountItems(); i++) {
        BMenuItem* item = menu->ItemAt(i);
        if (!SelectedItem::Of(item)) {
          continue;
        }
        (void)reply.AddString("selected", item->Label());
        if (item->Submenu() != nullptr &&
            item->Submenu()->Window() != nullptr) {
          next = item->Submenu();
        }
      }
      menu = next;
    }
    (void)reply.AddString(
        "focus", CurrentFocus() != nullptr ? CurrentFocus()->Name() : "");
    (void)reply.AddBool("hasK", HasShortcut('K', BModifier::Command));
    (void)message->SendReply(reply);
  }

 private:
  BMenuBar* fBar = nullptr;
  std::vector<std::int32_t> fChosen;
  int fBeginnings = 0;
  int fEnds = 0;
  bool fDropBar = false;
};

// The state a MenuWindow answers.
struct MenuState {
  std::int32_t popups = -1;
  bool tracking = false;
  gfx::Rect last;
  std::vector<std::int32_t> chosen;
  std::int32_t beginnings = 0;
  std::int32_t ends = 0;
  std::vector<std::string> selected;
  std::string focus;
  bool hasK = false;
  bool bar = false;
};

class RunningMenus {
 public:
  explicit RunningMenus(bool shortcuts = false)
      : fWindow(*BLooper::Run(std::make_unique<MenuWindow>(shortcuts))) {}

  ~RunningMenus() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Click(gfx::Point where) {
    Mouse(kMouseDown, where, 1);
    Mouse(kMouseUp, where, 0);
  }

  void Key(char byte, BModifierFlags modifiers = {}) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    (void)message.AddInt32("modifiers",
                           static_cast<std::int32_t>(modifiers.Raw()));
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Send(std::uint32_t what) {
    EXPECT_TRUE(fWindow.SendMessage(BMessage(what)).has_value());
  }

  void Deactivate() {
    BMessage message(kWindowActivated);
    (void)message.AddBool("active", false);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  MenuState Ask() {
    // Twice: messages the window sent itself while handling the events
    // (a chosen item's) are in its queue before the second question.
    BMessage reply;
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    MenuState state;
    state.popups = reply.GetInt32("popups", -1);
    state.tracking = reply.GetBool("tracking", false);
    state.last = reply.GetRect("last", {});
    for (std::int32_t i = 0; auto chosen = reply.FindInt32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    state.beginnings = reply.GetInt32("beginnings", 0);
    state.ends = reply.GetInt32("ends", 0);
    for (std::int32_t i = 0; auto selected = reply.FindString("selected", i);
         i++) {
      state.selected.emplace_back(*selected);
    }
    state.focus = reply.GetString("focus", "?");
    state.hasK = reply.GetBool("hasK", false);
    state.bar = reply.GetBool("bar", false);
    return state;
  }

 private:
  BMessenger fWindow;
};

TEST(MenuBarTest, PressDragAndReleaseChooses) {
  // What is tested: The menu bar of a running window (placeholder font):
  // the mouse pressed on "File", dragged onto "Open" and released there.
  // Success criteria: The bar is 17 high and "File" (0, 0, 46, 17). The
  // press opens the File menu in a popup below its title, with Haiku's
  // one pixel border: at (0, 16), 88 × 73 (the menu 86 × 71). Releasing
  // on "Open" sends its message (2) to the window and closes the popup;
  // MenusBeginning() and MenusEnded() are called once each.
  // Why it matters: This is the most common way to use a menu.
  //
  // Given
  RunningMenus menus;

  // When
  menus.Mouse(kMouseDown, {10, 8}, 1);
  const MenuState pressed = menus.Ask();
  menus.Mouse(kMouseMoved, {20, 40}, 1);
  menus.Mouse(kMouseUp, {20, 40}, 0);
  const MenuState released = menus.Ask();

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
  // What is tested: A window whose MenusEnded() removes and destroys its
  // menu bar: the mouse pressed on "File", dragged onto "Open" and
  // released there.
  // Success criteria: "Open" is chosen (2), MenusEnded() is called once,
  // the popup is closed and the bar is gone; the window goes on handling
  // messages.
  // Why it matters: MenusEnded() is the window's hook; rebuilding the
  // menus there is natural. The bar's tracking, which calls it, must not
  // go on with the destroyed bar (a use-after-free).
  //
  // Given
  RunningMenus menus;
  menus.Send(kDropBarWhenEnded);

  // When
  menus.Mouse(kMouseDown, {10, 8}, 1);
  menus.Mouse(kMouseMoved, {20, 40}, 1);
  menus.Mouse(kMouseUp, {20, 40}, 0);
  const MenuState released = menus.Ask();

  // Then
  EXPECT_EQ(released.chosen, (std::vector<std::int32_t>{2}));
  EXPECT_EQ(released.ends, 1);
  EXPECT_EQ(released.popups, 0);
  EXPECT_FALSE(released.bar);
  EXPECT_FALSE(released.tracking);
}

TEST(MenuBarTest, MenusEndedMayRemoveTheBarThatIsBeingRemoved) {
  // What is tested: A window whose MenusEnded() removes and destroys its
  // menu bar: the File menu clicked open, then the bar removed from the
  // window and destroyed while the menu is open.
  // Success criteria: The menus close (no popup), MenusEnded() is called
  // once, the bar is gone and the window goes on handling messages.
  // Why it matters: Removing the bar closes its menus, which calls
  // MenusEnded() while the bar is being detached; a MenusEnded() that
  // drops the bar removes it a second time from there.
  //
  // Given
  RunningMenus menus;
  menus.Send(kDropBarWhenEnded);
  menus.Click({10, 8});
  const MenuState opened = menus.Ask();

  // When
  menus.Send(kRemoveBar);
  const MenuState removed = menus.Ask();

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
  menus.Key(keys::kEscape, BModifier::Command);
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kRightArrow);
  const MenuState opened = menus.Ask();

  // When
  menus.Send(kMoveFile);
  const MenuState moved = menus.Ask();
  menus.Key(keys::kEscape);
  const MenuState closed = menus.Ask();
  menus.Key(keys::kEscape, BModifier::Command);
  menus.Key(keys::kRightArrow);
  const MenuState again = menus.Ask();
  menus.Key(keys::kEscape);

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
  menus.Click({10, 8});
  EXPECT_TRUE(menus.Ask().tracking);
  EXPECT_EQ(menus.Ask().popups, 1);
  menus.Mouse(kMouseMoved, {20, 64}, 0);
  const MenuState submenu = menus.Ask();
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(submenu.last, (gfx::Rect{86, 58, 159, 90}));
  menus.Mouse(kMouseMoved, {100, 80}, 0);
  menus.Click({100, 80});
  MenuState chosen = menus.Ask();
  EXPECT_FALSE(chosen.tracking);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{4}));

  menus.Click({10, 8});
  menus.Click({390, 290});
  EXPECT_FALSE(menus.Ask().tracking);

  menus.Click({10, 8});
  EXPECT_TRUE(menus.Ask().tracking);
  menus.Key(keys::kEscape);
  EXPECT_FALSE(menus.Ask().tracking);

  menus.Click({10, 8});
  menus.Deactivate();
  EXPECT_FALSE(menus.Ask().tracking);

  menus.Click({10, 8});
  menus.Click({10, 8});
  const MenuState toggled = menus.Ask();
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
  menus.Send(kDisableSubmenus);

  // When
  menus.Click({10, 8});
  menus.Mouse(kMouseMoved, {20, 64}, 0);
  const MenuState overRecent = menus.Ask();
  menus.Key(keys::kRightArrow);
  const MenuState right = menus.Ask();
  menus.Mouse(kMouseMoved, {60, 8}, 0);
  const MenuState overEdit = menus.Ask();
  menus.Mouse(kMouseMoved, {10, 8}, 0);
  const MenuState backOverFile = menus.Ask();
  menus.Mouse(kMouseMoved, {20, 64}, 0);
  menus.Click({20, 64});
  const MenuState clickedRecent = menus.Ask();

  // Then
  EXPECT_EQ(overRecent.popups, 1);
  EXPECT_EQ(overRecent.selected, (std::vector<std::string>{"File"}));
  EXPECT_EQ(right.popups, 1);
  EXPECT_EQ(right.selected, (std::vector<std::string>{"File"}));
  EXPECT_TRUE(overEdit.tracking);
  EXPECT_EQ(overEdit.popups, 0);
  EXPECT_TRUE(overEdit.selected.empty());
  EXPECT_EQ(backOverFile.popups, 1);
  EXPECT_EQ(backOverFile.selected, (std::vector<std::string>{"File"}));
  EXPECT_FALSE(clickedRecent.tracking);
  EXPECT_EQ(clickedRecent.popups, 0);
  EXPECT_TRUE(clickedRecent.chosen.empty());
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
  Clock::SetDefault(&clock);
  {
    RunningMenus menus;
    menus.Click({10, 8});
    menus.Mouse(kMouseMoved, {20, 64}, 0);

    // When
    menus.Mouse(kMouseMoved, {60, 74}, 0);
    const MenuState moved = menus.Ask();
    clock.Advance(500ms);
    const MenuState halfway = menus.Ask();
    clock.Advance(600ms);
    const MenuState later = menus.Ask();

    // Then
    EXPECT_EQ(moved.popups, 2);
    EXPECT_EQ(halfway.popups, 2);
    EXPECT_EQ(later.popups, 1);
    EXPECT_TRUE(later.tracking);
  }
  Clock::SetDefault(nullptr);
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
  const std::string before = menus.Ask().focus;

  // When
  menus.Key(keys::kEscape, BModifier::Command);
  const MenuState opened = menus.Ask();
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kDownArrow);
  const MenuState recent = menus.Ask();
  menus.Key(keys::kRightArrow);
  const MenuState submenu = menus.Ask();
  menus.Key(keys::kDownArrow);
  menus.Key(keys::kLeftArrow);
  const MenuState left = menus.Ask();
  menus.Key(keys::kLeftArrow);
  menus.Key(keys::kDownArrow);
  const MenuState edit = menus.Ask();
  menus.Key(keys::kEnter);
  const MenuState chosen = menus.Ask();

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
  // is gone. MenusBeginning() and MenusEnded() come with each key typed
  // with Command, as in Haiku. The trigger "r" opens the Recent submenu
  // with "a.txt" selected; "b" chooses b.txt (4).
  // Why it matters: Shortcuts and triggers are the fast way to the
  // commands of an application.
  //
  // Given
  RunningMenus menus(true);

  // When
  menus.Key('n', BModifier::Command);
  menus.Key('n', BModifier::Command | BModifier::Shift);
  menus.Key('o', BModifier::Command);
  menus.Key('k', BModifier::Command);
  menus.Key('d');
  menus.Key('d', BModifier::Command);
  const MenuState shortcuts = menus.Ask();
  menus.Send(kRemoveShortcut);
  menus.Key('k', BModifier::Command);
  const MenuState removed = menus.Ask();
  menus.Key(keys::kEscape, BModifier::Command);
  menus.Key('r');
  const MenuState triggered = menus.Ask();
  menus.Key('b');
  const MenuState chosen = menus.Ask();

  // Then
  EXPECT_EQ(shortcuts.chosen, (std::vector<std::int32_t>{1, 7, 8}));
  EXPECT_FALSE(shortcuts.tracking);
  EXPECT_EQ(shortcuts.beginnings, 5);
  EXPECT_EQ(shortcuts.ends, 5);
  EXPECT_FALSE(removed.hasK);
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
  BWindow window({0, 0, 200, 100}, "shortcuts");
  auto bar = std::make_unique<BMenuBar>(gfx::Rect{0, 0, 200, 20}, "bar");
  auto edit = std::make_unique<BMenu>("Edit");
  BMenu* menu = edit.get();
  (void)menu->AddItem(Item("Cut", 1, 'X', BModifier::NoCommand));
  (void)menu->AddItem(Item("Paste", 2, 'P', BModifier::Command));
  BMenuItem* cut = menu->ItemAt(0);
  (void)bar->AddItem(std::move(edit));
  BView* added = window.AddChild(std::move(bar));

  // When
  const bool attachedX = window.HasShortcut('X', BModifier::NoCommand);
  const bool attachedP = window.HasShortcut('p', BModifier::Command);
  const bool keyMenuBar = window.KeyMenuBar() == added;
  cut->SetShortcut('Y', BModifier::NoCommand);
  const bool movedX = window.HasShortcut('X', BModifier::NoCommand);
  const bool movedY = window.HasShortcut('Y', BModifier::NoCommand);
  std::unique_ptr<BMenuItem> paste = menu->RemoveItem(1);
  const bool removedP = window.HasShortcut('P', BModifier::Command);
  std::unique_ptr<BView> detached = window.RemoveChild(added);
  const bool detachedY = window.HasShortcut('Y', BModifier::NoCommand);

  // Then
  EXPECT_TRUE(attachedX);
  EXPECT_TRUE(attachedP);
  EXPECT_TRUE(keyMenuBar);
  EXPECT_FALSE(movedX);
  EXPECT_TRUE(movedY);
  EXPECT_NE(paste, nullptr);
  EXPECT_FALSE(removedP);
  EXPECT_NE(detached, nullptr);
  EXPECT_FALSE(detachedY);
  EXPECT_EQ(window.KeyMenuBar(), nullptr);
  EXPECT_TRUE(window.HasShortcut('W', BModifier::Command));
}

constexpr std::uint32_t kPopUpMode = FourCharCode("PMOD");

// Pop-up menus destroyed so far.
std::atomic<int> sMenusDestroyed = 0;

constexpr std::uint32_t kResize = FourCharCode("RSZE");
// A menu item in the one slot of OneSlot: a new one takes the address of
// the one destroyed last.
class SlotMenuItem : public BMenuItem {
 public:
  using BMenuItem::BMenuItem;

  static void* operator new(std::size_t size) {
    return test::OneSlot<SlotMenuItem>::Allocate(size);
  }

  static void operator delete(void* item) {
    test::OneSlot<SlotMenuItem>::Free(item);
  }
};

static_assert(sizeof(SlotMenuItem) <= test::OneSlot<SlotMenuItem>::kSize);

constexpr std::uint32_t kRemoveView = FourCharCode("RMVV");
constexpr std::uint32_t kRebuildBarWhenEnded = FourCharCode("RBBE");

// A running window whose bar (its width) has "File" (New: 1), "Edit"
// (Cut: 2), "View" (Zoom: 3) and "Help" (4, no submenu). kResize makes
// the window "width" wide; kRemoveView takes the third item ("View") out
// of the bar. After kDropBarWhenEnded, MenusEnded() removes and destroys
// the bar; after kRebuildBarWhenEnded, it replaces the bar's items with
// "Other". It answers kAsk with whether it has the bar, the bar's items,
// the items in the overflow menu, the frames of "Edit" and "»", the open
// popups, the selected items from the bar down, what it got, whether each
// submenu's superitem is its item, how "View" came out (and the label of
// what was removed) and the bar's minimum width.
class OverflowWindow : public BWindow {
 public:
  explicit OverflowWindow(bool sameAddress = false)
      : BWindow({0, 0, 150, 200}, "overflow"), fSameAddress(sameAddress) {
    auto bar = std::make_unique<BMenuBar>(gfx::Rect{0, 0, 150, 20}, "bar");
    for (const auto& [name, label, what] :
         {std::tuple{"File", "New", 1}, std::tuple{"Edit", "Cut", 2},
          std::tuple{"View", "Zoom", 3}}) {
      auto menu = std::make_unique<BMenu>(name);
      menu->AddItem(Item(label, static_cast<std::uint32_t>(what)));
      if (fSameAddress && std::string_view(name) == "View") {
        auto item = std::make_unique<SlotMenuItem>(std::move(menu));
        fViewAddress = reinterpret_cast<std::uintptr_t>(item.get());
        bar->AddItem(std::move(item));
      } else {
        bar->AddItem(std::move(menu));
      }
    }
    bar->AddItem(Item("Help", 4));
    fBar = static_cast<BMenuBar*>(AddChild(std::move(bar)));
  }

  void MessageReceived(BMessage* message) override {
    if (message->what >= 1 && message->what <= 4) {
      fChosen.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == kResize) {
      ResizeTo(message->GetFloat("width", 150), 200);
      UpdateIfNeeded();
      return;
    }
    if (message->what == kRemoveView) {
      std::unique_ptr<BMenuItem> view = fBar->RemoveItem(2);
      fRemovedWhole = view != nullptr && view->Submenu() != nullptr &&
                      view->Submenu()->Superitem() == view.get() &&
                      view->Submenu()->Supermenu() == nullptr;
      fRemoved = view != nullptr ? view->Label() : "-";
      return;
    }
    if (message->what == kDropBarWhenEnded ||
        message->what == kRebuildBarWhenEnded) {
      fWhenEnded = message->what;
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    UpdateIfNeeded();
    BMessage reply(kAsk);
    (void)reply.AddBool("bar", fBar != nullptr);
    (void)reply.AddString("removed", fRemoved);
    (void)reply.AddBool("sameAddress", fOtherHadViewsAddress);
    if (fBar == nullptr) {
      (void)reply.AddInt32("popups", CountPopups());
      (void)message->SendReply(reply);
      return;
    }
    for (std::int32_t i = 0; i < fBar->CountItems(); i++) {
      (void)reply.AddString("item", fBar->ItemAt(i)->Label());
    }
    if (BMenuItem* overflow = fBar->OverflowItem(); overflow != nullptr) {
      (void)reply.AddRect("overflow", overflow->Frame());
      for (std::int32_t i = 0; i < overflow->Submenu()->CountItems(); i++) {
        (void)reply.AddString("hidden",
                              overflow->Submenu()->ItemAt(i)->Label());
      }
    }
    if (fBar->ItemAt(1) != nullptr) {
      (void)reply.AddRect("edit", fBar->ItemAt(1)->Frame());
    }
    (void)reply.AddInt32("popups", CountPopups());
    for (BMenu* menu = fBar; menu != nullptr;) {
      BMenu* next = nullptr;
      std::vector<BMenuItem*> items;
      items.reserve(static_cast<std::size_t>(menu->CountItems()));
      for (std::int32_t i = 0; i < menu->CountItems(); i++) {
        items.push_back(menu->ItemAt(i));
      }
      if (menu == fBar && fBar->OverflowItem() != nullptr) {
        items.push_back(fBar->OverflowItem());
      }
      for (BMenuItem* item : items) {
        if (!SelectedItem::Of(item)) {
          continue;
        }
        (void)reply.AddString("selected", item->Label());
        if (item->Submenu() != nullptr &&
            item->Submenu()->Window() != nullptr) {
          next = item->Submenu();
        }
      }
      menu = next;
    }
    for (std::int32_t chosen : fChosen) {
      (void)reply.AddInt32("chosen", chosen);
    }
    bool own = true;
    for (std::int32_t i = 0; i < fBar->CountItems(); i++) {
      BMenu* submenu = fBar->ItemAt(i)->Submenu();
      if (submenu != nullptr && submenu->Superitem() != fBar->ItemAt(i)) {
        own = false;
      }
    }
    (void)reply.AddBool("own", own);
    (void)reply.AddBool("removedWhole", fRemovedWhole);
    (void)reply.AddFloat("minWidth", fBar->MinSize().w);
    (void)reply.AddFloat("preferredWidth", fBar->PreferredSize().w);
    (void)message->SendReply(reply);
  }

  void MenusEnded() override {
    if (fWhenEnded == kDropBarWhenEnded && fBar != nullptr) {
      (void)RemoveChild(fBar);
      fBar = nullptr;
    } else if (fWhenEnded == kRebuildBarWhenEnded && fBar != nullptr) {
      (void)fBar->RemoveItems(0, fBar->CountItems());
      if (fSameAddress) {
        auto other = std::make_unique<SlotMenuItem>(
            "Other", std::make_unique<BMessage>(5));
        fOtherHadViewsAddress =
            reinterpret_cast<std::uintptr_t>(other.get()) == fViewAddress;
        (void)fBar->AddItem(std::move(other));
      } else {
        (void)fBar->AddItem(Item("Other", 5));
      }
    }
    fWhenEnded = 0;
  }

 private:
  BMenuBar* fBar = nullptr;
  std::vector<std::int32_t> fChosen;
  bool fRemovedWhole = false;
  std::string fRemoved;
  std::uint32_t fWhenEnded = 0;
  bool fSameAddress = false;
  std::uintptr_t fViewAddress = 0;
  bool fOtherHadViewsAddress = false;
};

// The state an OverflowWindow answers.
struct OverflowState {
  bool bar = false;
  bool sameAddress = false;
  std::vector<std::string> items;
  std::string removed;
  std::vector<std::string> hidden;
  std::optional<gfx::Rect> overflow;
  gfx::Rect edit;
  std::int32_t popups = -1;
  std::vector<std::string> selected;
  std::vector<std::int32_t> chosen;
  bool own = false;
  bool removedWhole = false;
  float minWidth = 0;
  float preferredWidth = 0;
};

// What an OverflowWindow answers to kAsk (the second of two answers).
OverflowState AskOverflow(const BMessenger& window) {
  BMessage reply;
  EXPECT_TRUE(window.SendMessage(BMessage(kAsk), &reply).has_value());
  EXPECT_TRUE(window.SendMessage(BMessage(kAsk), &reply).has_value());
  OverflowState state;
  state.bar = reply.GetBool("bar", false);
  state.sameAddress = reply.GetBool("sameAddress", false);
  for (std::int32_t i = 0; auto item = reply.FindString("item", i); i++) {
    state.items.emplace_back(*item);
  }
  state.removed = reply.GetString("removed", "");
  for (std::int32_t i = 0; auto hidden = reply.FindString("hidden", i); i++) {
    state.hidden.emplace_back(*hidden);
  }
  if (reply.HasRect("overflow")) {
    state.overflow = reply.GetRect("overflow", {});
  }
  state.edit = reply.GetRect("edit", {});
  state.popups = reply.GetInt32("popups", -1);
  for (std::int32_t i = 0; auto selected = reply.FindString("selected", i);
       i++) {
    state.selected.emplace_back(*selected);
  }
  for (std::int32_t i = 0; auto chosen = reply.FindInt32("chosen", i); i++) {
    state.chosen.push_back(*chosen);
  }
  state.own = reply.GetBool("own", false);
  state.removedWhole = reply.GetBool("removedWhole", false);
  state.minWidth = reply.GetFloat("minWidth", 0);
  state.preferredWidth = reply.GetFloat("preferredWidth", 0);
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
  const BMessenger window = *BLooper::Run(std::make_unique<OverflowWindow>());
  const auto ask = [&window] { return AskOverflow(window); };
  const auto key = [&window](char byte, BModifierFlags modifiers = {}) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    (void)message.AddInt32("modifiers",
                           static_cast<std::int32_t>(modifiers.Raw()));
    EXPECT_TRUE(window.SendMessage(message).has_value());
  };
  const auto mouse = [&window](std::uint32_t what, gfx::Point where,
                               std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    EXPECT_TRUE(window.SendMessage(message).has_value());
  };
  const auto resize = [&window](float width) {
    BMessage message(kResize);
    (void)message.AddFloat("width", width);
    EXPECT_TRUE(window.SendMessage(message).has_value());
  };

  // When
  const OverflowState narrow = ask();
  ASSERT_TRUE(narrow.overflow.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): asserted above
  const gfx::Point overflowMiddle = {
      (narrow.overflow->x0 + narrow.overflow->x1) / 2, 8};
  // NOLINTEND(bugprone-unchecked-optional-access)
  mouse(kMouseDown, overflowMiddle, 1);
  mouse(kMouseUp, overflowMiddle, 0);
  const OverflowState clicked = ask();
  key(keys::kEscape);
  key(keys::kEscape, BModifier::Command);
  key(keys::kLeftArrow);
  key(keys::kDownArrow);
  key(keys::kRightArrow);
  const OverflowState submenu = ask();
  key(keys::kEnter);
  key(keys::kEscape, BModifier::Command);
  key(keys::kLeftArrow);
  key(keys::kDownArrow);
  key(keys::kDownArrow);
  key(keys::kEnter);
  const OverflowState chosen = ask();
  resize(400);
  const OverflowState wide = ask();
  resize(150);
  const OverflowState again = ask();
  EXPECT_TRUE(window.SendMessage(BMessage(kRemoveView)).has_value());
  const OverflowState removed = ask();
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);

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
  EXPECT_TRUE(removed.removedWhole);
  EXPECT_LT(narrow.minWidth, narrow.preferredWidth);
}

TEST(MenuBarTest, MenusEndedMayChangeTheBarWhileAnItemLeaves) {
  // What is tested: Two running windows 150 wide whose bars have "File",
  // "Edit", "View" and "Help" ("View" and "Help" in the overflow menu):
  // "File" clicked open, then the third item ("View") removed from the
  // bar while the menus are open. The first window's MenusEnded()
  // removes and destroys the bar, the second's replaces the bar's items
  // with "Other".
  // Success criteria: Both windows close the menus and go on answering;
  // the first has no bar any more, the second's bar holds "Other" alone.
  // RemoveItem() gives nothing back in both: "View" was gone with the bar
  // or the old items.
  // Why it matters: Removing an item of a bar with an overflow menu
  // closes the menus first, and MenusEnded() may rebuild the menus. The
  // removal went on with the destroyed bar (a use-after-free) or with
  // the old index past the end of the new items.
  //
  // Given
  const BMessenger dropping = *BLooper::Run(std::make_unique<OverflowWindow>());
  const BMessenger rebuilding =
      *BLooper::Run(std::make_unique<OverflowWindow>());
  const auto openAndRemove = [](const BMessenger& window,
                                std::uint32_t whenEnded) {
    EXPECT_TRUE(window.SendMessage(BMessage(whenEnded)).has_value());
    for (const auto& [what, buttons] :
         {std::pair{kMouseDown, 1}, std::pair{kMouseUp, 0}}) {
      BMessage message(what);
      (void)message.AddPoint("where", {10, 8});
      (void)message.AddInt32("buttons", buttons);
      EXPECT_TRUE(window.SendMessage(message).has_value());
    }
    const OverflowState open = AskOverflow(window);
    EXPECT_EQ(open.popups, 1);
    EXPECT_TRUE(window.SendMessage(BMessage(kRemoveView)).has_value());
    return AskOverflow(window);
  };

  // When
  const OverflowState dropped = openAndRemove(dropping, kDropBarWhenEnded);
  const OverflowState rebuilt = openAndRemove(rebuilding, kRebuildBarWhenEnded);
  for (const BMessenger& window : {dropping, rebuilding}) {
    (void)window.SendMessage(kQuitRequested);
    (void)window.WaitForLooperQuit(5s);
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
  // are open; MenusEnded() replaces the bar's items with "Other", which
  // gets the address "View" had (SlotMenuItem, as MSVC's allocator did in
  // the CI of 2026-12-06).
  // Success criteria: "Other" had the address of "View" (the case is
  // really made); the menus close; the bar holds "Other" alone, and
  // RemoveItem() gives nothing back.
  // Why it matters: The removal looked "View" up again by its pointer
  // after MenusEnded() and found "Other" there: it removed the wrong item
  // (and compared a pointer to a destroyed object).
  //
  // Given
  const BMessenger window =
      *BLooper::Run(std::make_unique<OverflowWindow>(true));
  EXPECT_TRUE(window.SendMessage(BMessage(kRebuildBarWhenEnded)).has_value());
  for (const auto& [what, buttons] :
       {std::pair{kMouseDown, 1}, std::pair{kMouseUp, 0}}) {
    BMessage message(what);
    (void)message.AddPoint("where", {10, 8});
    (void)message.AddInt32("buttons", buttons);
    EXPECT_TRUE(window.SendMessage(message).has_value());
  }
  const OverflowState open = AskOverflow(window);

  // When
  EXPECT_TRUE(window.SendMessage(BMessage(kRemoveView)).has_value());
  const OverflowState rebuilt = AskOverflow(window);
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);

  // Then
  EXPECT_EQ(open.popups, 1);
  EXPECT_TRUE(rebuilt.sameAddress);
  EXPECT_EQ(rebuilt.popups, 0);
  EXPECT_EQ(rebuilt.items, std::vector<std::string>{"Other"});
  EXPECT_EQ(rebuilt.removed, "-");
}

// A pop-up menu that counts its destruction.
class CountingMenu : public BPopUpMenu {
 public:
  CountingMenu() : BPopUpMenu("context", false, false) {
    AddItem(Item("One", 11));
    AddItem(Item("Two", 12));
    AddSeparatorItem();
    auto more = std::make_unique<BMenu>("More");
    more->AddItem(Item("Three", 13));
    AddItem(std::move(more));
    AddItem(Item("Four", 14));
  }

  ~CountingMenu() override { sMenusDestroyed++; }
};

// A view that opens a pop-up menu where the mouse is pressed: its own
// (mode 0: auto invoke; mode 1: kept open; mode 3: auto invoke, destroyed
// when done and made anew for the next press) or a new one it hands over
// (mode 2, without auto invoke; mode 4: as 2, and the first menu closed
// without a choice opens another one from its done callback). It records
// the labels the menus report done ("-" for none) and, in mode 4, whether
// opening the other menu succeeded ("reopened", "not reopened").
class ContextView : public BView {
 public:
  ContextView()
      : BView({0, 0, 400, 300}, "context", {}, {}),
        fMenu(std::make_unique<CountingMenu>()) {}

  void MouseDown(gfx::Point where) override {
    const gfx::Point screen = ConvertToScreen(where);
    auto done = [this](BMenuItem* item) {
      fDone.push_back(item != nullptr ? item->Label() : "-");
    };
    if (mode == 2) {
      (void)BPopUpMenu::Go(std::make_unique<CountingMenu>(), screen, {}, done);
      return;
    }
    if (mode == 4) {
      (void)BPopUpMenu::Go(
          std::make_unique<CountingMenu>(), screen, {},
          [this, screen, done](BMenuItem* item) {
            done(item);
            if (item != nullptr || fReopened) {
              return;
            }
            fReopened = true;
            const bool opened = BPopUpMenu::Go(std::make_unique<CountingMenu>(),
                                               screen, {}, done)
                                    .has_value();
            fDone.emplace_back(opened ? "reopened" : "not reopened");
          });
      return;
    }
    if (mode == 3) {
      if (fMenu == nullptr) {
        fMenu = std::make_unique<CountingMenu>();
      }
      (void)fMenu->Go(screen, {.autoInvoke = true},
                      [this, done](BMenuItem* item) {
                        done(item);
                        fMenu.reset();
                      });
      return;
    }
    (void)fMenu->Go(screen, {.autoInvoke = true, .keepOpen = mode == 1}, done);
  }

  BPopUpMenu* Menu() const { return fMenu.get(); }

  const std::vector<std::string>& Done() const { return fDone; }

  int mode = 0;

 private:
  std::unique_ptr<CountingMenu> fMenu;
  std::vector<std::string> fDone;
  bool fReopened = false;
};

// A window covered by a ContextView. It records the messages 11 .. 14 and
// answers kAsk with the open popups, whether its menu tracks, the frame of
// the last popup, the chosen messages and the labels done.
class PopUpWindow : public BWindow {
 public:
  PopUpWindow() : BWindow({0, 0, 400, 300}, "pop-up") {
    fView =
        static_cast<ContextView*>(AddChild(std::make_unique<ContextView>()));
  }

  void MessageReceived(BMessage* message) override {
    if (message->what >= 11 && message->what <= 14) {
      fChosen.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == kPopUpMode) {
      fView->mode = message->GetInt32("mode", 0);
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    (void)reply.AddInt32("popups", CountPopups());
    (void)reply.AddBool(
        "tracking", fView->Menu() != nullptr && fView->Menu()->IsTracking());
    if (CountPopups() > 0) {
      (void)reply.AddRect("last", PopupAt(CountPopups() - 1)->Frame());
    }
    for (std::int32_t chosen : fChosen) {
      (void)reply.AddInt32("chosen", chosen);
    }
    for (const std::string& done : fView->Done()) {
      (void)reply.AddString("done", done);
    }
    (void)message->SendReply(reply);
  }

 private:
  ContextView* fView = nullptr;
  std::vector<std::int32_t> fChosen;
};

// The state a PopUpWindow answers.
struct PopUpState {
  std::int32_t popups = -1;
  bool tracking = false;
  gfx::Rect last;
  std::vector<std::int32_t> chosen;
  std::vector<std::string> done;
};

class RunningPopUps {
 public:
  RunningPopUps() : fWindow(*BLooper::Run(std::make_unique<PopUpWindow>())) {}

  ~RunningPopUps() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Click(gfx::Point where) {
    Mouse(kMouseDown, where, 1);
    Mouse(kMouseUp, where, 0);
  }

  void Key(char byte) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Mode(std::int32_t mode) {
    BMessage message(kPopUpMode);
    (void)message.AddInt32("mode", mode);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  PopUpState Ask() {
    // Twice, as RunningMenus::Ask().
    BMessage reply;
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    PopUpState state;
    state.popups = reply.GetInt32("popups", -1);
    state.tracking = reply.GetBool("tracking", false);
    state.last = reply.GetRect("last", {});
    for (std::int32_t i = 0; auto chosen = reply.FindInt32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    for (std::int32_t i = 0; auto done = reply.FindString("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  BMessenger fWindow;
};

TEST(PopUpMenuTest, GoOpensWhereTheMouseIsAndChooses) {
  // What is tested: With a ManualClock: the mouse pressed at (100, 100),
  // the clock advanced past the click time, the mouse dragged onto "Two"
  // and released; then a quick click at (100, 100) and a click outside the
  // menu; then the menu opened kept open and chosen with Down and Enter.
  // Success criteria: Go() opens the menu with its left top corner at the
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
  Clock::SetDefault(&clock);
  {
    RunningPopUps popUps;

    // When
    popUps.Mouse(kMouseDown, {100, 100}, 1);
    const PopUpState opened = popUps.Ask();
    clock.Advance(1s);
    popUps.Mouse(kMouseMoved, {120, 123}, 1);
    popUps.Mouse(kMouseUp, {120, 123}, 0);
    const PopUpState dragged = popUps.Ask();
    popUps.Click({100, 100});
    const PopUpState clicked = popUps.Ask();
    popUps.Click({390, 290});
    const PopUpState outside = popUps.Ask();
    popUps.Mode(1);
    popUps.Click({100, 100});
    popUps.Key(keys::kDownArrow);
    popUps.Key(keys::kEnter);
    const PopUpState keys = popUps.Ask();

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
  Clock::SetDefault(nullptr);
}

TEST(PopUpMenuTest, AHandedOverMenuDestroysItself) {
  // What is tested: Menus handed over to Go(): one opened with a quick
  // click and closed by a click on "Four", one opened through the
  // submenu "More" and left open when the window quits; Go() of a menu
  // outside any window's message.
  // Success criteria: The chosen "Four" is reported done but not
  // invoked (no auto invoke); its menu is destroyed afterwards. The menu
  // left open is closed and destroyed with the window (three menus in
  // all, with the view's own). Go() outside a window's message fails and
  // opens nothing.
  // Why it matters: A context menu made on the fly must not outlive its
  // use, nor leave a popup behind (Haiku's SetAsyncAutoDestruct()).
  //
  // Given
  const int destroyedBefore = sMenusDestroyed;
  CountingMenu standalone;
  PopUpState chosen;
  PopUpState submenu;

  // When
  const bool outsideFails = !standalone.Go({10, 10}).has_value();
  {
    RunningPopUps popUps;
    popUps.Mode(2);
    popUps.Click({100, 100});
    popUps.Click({120, 168});
    chosen = popUps.Ask();
    popUps.Click({100, 100});
    popUps.Mouse(kMouseMoved, {120, 147}, 0);
    submenu = popUps.Ask();
  }
  const int destroyed = sMenusDestroyed - destroyedBefore;

  // Then
  EXPECT_TRUE(outsideFails);
  EXPECT_FALSE(standalone.IsTracking());
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_TRUE(chosen.chosen.empty());
  EXPECT_EQ(chosen.done, (std::vector<std::string>{"Four"}));
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(destroyed, 3);
}

TEST(PopUpMenuTest, AMenuOpenedWhileTheWindowQuitsIsDestroyedOnce) {
  // What is tested: A menu handed over to Go() and left open when the
  // window quits; its done callback, called without a choice, hands over
  // another menu to Go().
  // Success criteria: The first menu opens (one popup). The window quits;
  // both handed-over menus and the view's own menu are destroyed, each
  // once (three in all).
  // Why it matters: Quit() closes the menus while the window is whole,
  // and their done callbacks are application code. A menu opened there
  // is closed with the other popups; it must neither stay open nor be
  // destroyed twice, by its popup and by its owner.
  //
  // Given
  const int destroyedBefore = sMenusDestroyed;
  auto popUps = std::make_unique<RunningPopUps>();
  popUps->Mode(4);
  popUps->Click({100, 100});
  const PopUpState opened = popUps->Ask();

  // When
  popUps.reset();
  const int destroyed = sMenusDestroyed - destroyedBefore;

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
  const int destroyedBefore = sMenusDestroyed;
  PopUpState state;
  int destroyed = 0;
  {
    RunningPopUps popUps;
    popUps.Mode(3);

    // When
    popUps.Click({100, 100});
    popUps.Click({120, 168});
    popUps.Click({100, 100});
    popUps.Key(keys::kDownArrow);
    popUps.Key(keys::kEnter);
    popUps.Click({100, 100});
    popUps.Key(keys::kEscape);
    state = popUps.Ask();
    destroyed = sMenusDestroyed - destroyedBefore;
  }

  // Then
  EXPECT_EQ(state.chosen, (std::vector<std::int32_t>{14, 12}));
  EXPECT_EQ(state.done, (std::vector<std::string>{"Four", "Two", "-"}));
  EXPECT_EQ(state.popups, 0);
  EXPECT_FALSE(state.tracking);
  EXPECT_EQ(destroyed, 3);
}

// A pop-up menu Small, Medium, Large (21 .. 23), Medium marked.
std::unique_ptr<BPopUpMenu> SizeMenu() {
  auto menu = std::make_unique<BPopUpMenu>("size");
  menu->AddItem(Item("Small", 21));
  menu->AddItem(Item("Medium", 22));
  menu->AddItem(Item("Large", 23));
  menu->ItemAt(1)->SetMarked(true);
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
  BWindow window({0, 0, 300, 200}, "fields");
  auto* field = static_cast<BMenuField*>(window.AddChild(
      std::make_unique<BMenuField>("size", "Size:", SizeMenu())));
  auto* framed =
      static_cast<BMenuField*>(window.AddChild(std::make_unique<BMenuField>(
          gfx::Rect{0, 100, 200, 124}, "framed", "Label", SizeMenu(), true)));
  auto plain = std::make_unique<BMenu>("plain");
  plain->AddItem(Item("Off", 31));
  plain->ItemAt(0)->SetEnabled(false);
  plain->AddSeparatorItem();
  plain->AddItem(Item("On", 32));
  auto* first = static_cast<BMenuField*>(window.AddChild(
      std::make_unique<BMenuField>("plain", "Plain", std::move(plain))));

  // When
  const gfx::Size min = field->MinSize();
  field->ResizeTo(min.w, min.h);
  field->Layout(true);
  const gfx::Rect bar = field->MenuBar()->Frame();
  const gfx::Size barMin = field->MenuBar()->MinSize();
  const float divider =
      std::ceil(text::TextSystem::get_default().string_width(
          "Size:", text::FontRole::plain)) +
      field->Look().default_label_spacing(text::TextSystem::get_default());
  field->SetEnabled(false);

  // Then
  EXPECT_EQ(field->MenuItem()->Label(), "Medium");
  EXPECT_EQ(first->MenuItem()->Label(), "On");
  EXPECT_EQ(window.KeyMenuBar(), nullptr);
  EXPECT_EQ(field->Divider(), divider);
  EXPECT_EQ(bar.x0, divider + 2);
  EXPECT_EQ(bar.y0, 2);
  EXPECT_EQ(min.w, barMin.w + divider + 4);
  EXPECT_EQ(min.h, barMin.h + 4);
  EXPECT_EQ(field->MaxSize().w, layout::size_unlimited);
  EXPECT_EQ(framed->Divider(), 99);
  EXPECT_EQ(framed->MenuBar()->Frame().x0, 101);
  EXPECT_EQ(framed->MenuBar()->Frame().x1, 198);
  EXPECT_FALSE(field->IsEnabled());
  EXPECT_FALSE(field->MenuBar()->IsEnabled());
}

constexpr std::uint32_t kDisableField = FourCharCode("DSFD");
constexpr std::uint32_t kGoFieldMenu = FourCharCode("GOFM");

// A window with a menu field "Size:" at (10, 100), 200 wide, a fixed bar,
// with SizeMenu(); the field has the focus. It records the messages
// 21 .. 23 and answers kAsk with the field's label, whether it tracks, the
// open popups and the last one's frame, the bar item's frame and the menu
// items' frames on the screen while open, and the focus view's name. On
// kGoFieldMenu it opens the field's menu with Go() at the message's
// "where" (auto invoke) and records the labels Go() reports done ("-" for
// none); it answers whether the bar's item is selected and the menu tracks
// after Go().
class FieldWindow : public BWindow {
 public:
  FieldWindow() : BWindow({0, 0, 400, 300}, "field") {
    fField = static_cast<BMenuField*>(AddChild(std::make_unique<BMenuField>(
        gfx::Rect{10, 100, 210, 124}, "field", "Size:", SizeMenu(), true)));
    fField->MakeFocus(true);
  }

  void MessageReceived(BMessage* message) override {
    if (message->what >= 21 && message->what <= 23) {
      fChosen.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == kDisableField) {
      fField->SetEnabled(false);
      return;
    }
    if (message->what == kGoFieldMenu) {
      auto* menu = dynamic_cast<BPopUpMenu*>(fField->Menu());
      const gfx::Point where = message->GetPoint("where", {0, 0});
      if (menu == nullptr ||
          !menu->Go(where, {.autoInvoke = true},
                    [this](BMenuItem* item) {
                      fDone.push_back(item != nullptr ? item->Label() : "-");
                    })
               .has_value()) {
        fDone.emplace_back("Go() failed");
      }
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    (void)reply.AddString("label", fField->MenuItem()->Label());
    (void)reply.AddBool("tracking", fField->MenuBar()->IsTracking());
    (void)reply.AddBool("barSelected", SelectedItem::Of(fField->MenuItem()));
    auto* popUp = dynamic_cast<BPopUpMenu*>(fField->Menu());
    (void)reply.AddBool("goTracking", popUp != nullptr && popUp->IsTracking());
    for (const std::string& done : fDone) {
      (void)reply.AddString("done", done);
    }
    (void)reply.AddInt32("popups", CountPopups());
    if (CountPopups() > 0) {
      (void)reply.AddRect("last", PopupAt(CountPopups() - 1)->Frame());
    }
    const gfx::Rect item = fField->MenuItem()->Frame();
    const gfx::Point itemOrigin =
        fField->MenuBar()->ConvertToScreen({item.x0, item.y0});
    (void)reply.AddRect(
        "item", {itemOrigin.x, itemOrigin.y, itemOrigin.x + item.width(),
                 itemOrigin.y + item.height()});
    const gfx::Rect bar = fField->MenuBar()->Bounds();
    const gfx::Point barOrigin =
        fField->MenuBar()->ConvertToScreen({bar.x0, bar.y0});
    (void)reply.AddRect("bar",
                        {barOrigin.x, barOrigin.y, barOrigin.x + bar.width(),
                         barOrigin.y + bar.height()});
    // whether the field fills its label in menu_selected_background: in
    // its own list, the first one drawn, before its bar's
    const gfx::extension::Caps caps;
    const look::Palette palette = look::Palette::current();
    gfx::Canvas probe({0, 0, 1, 1});
    probe.fill_rect(
        {0, 0, 1, 1},
        {.color = palette.get(look::ColorRole::menu_selected_background)});
    const std::string probeDump = gfx::dump_text(*probe.finish());
    const std::size_t colorAt = probeDump.find("color=");
    const std::string color =
        probeDump.substr(colorAt, probeDump.find(')', colorAt) - colorAt + 1);
    const std::string tree = gfx::dump_text(*fField->RecordTree(
        {caps, palette, text::TextSystem::get_default(), 1}));
    const std::size_t own = tree.find("DrawList offset=");
    const std::string field =
        tree.substr(own, tree.find("DrawList offset=", own + 1) - own);
    bool labelHighlighted = false;
    for (std::size_t at = 0; at < field.size();) {
      const std::size_t end = std::min(field.find('\n', at), field.size());
      const std::string line = field.substr(at, end - at);
      if (line.starts_with("  FillRect rect=[0 ") &&
          line.find(color) != std::string::npos) {
        labelHighlighted = true;
      }
      at = end + 1;
    }
    (void)reply.AddBool("labelHighlighted", labelHighlighted);
    BMenu* menu = fField->Menu();
    for (std::int32_t i = 0; i < menu->CountItems(); i++) {
      const gfx::Rect frame = menu->ItemAt(i)->Frame();
      const gfx::Point origin =
          menu->Window() != nullptr
              ? menu->ConvertToScreen({frame.x0, frame.y0})
              : gfx::Point{0, 0};
      (void)reply.AddRect("items",
                          {origin.x, origin.y, origin.x + frame.width(),
                           origin.y + frame.height()});
    }
    for (std::int32_t chosen : fChosen) {
      (void)reply.AddInt32("chosen", chosen);
    }
    (void)reply.AddString(
        "focus", CurrentFocus() != nullptr ? CurrentFocus()->Name() : "");
    (void)message->SendReply(reply);
  }

 private:
  BMenuField* fField = nullptr;
  std::vector<std::int32_t> fChosen;
  std::vector<std::string> fDone;
};

// The state a FieldWindow answers.
struct FieldState {
  std::string label;
  bool tracking = false;
  std::int32_t popups = -1;
  gfx::Rect last;
  gfx::Rect item;
  gfx::Rect bar;
  std::vector<gfx::Rect> items;
  std::vector<std::int32_t> chosen;
  std::string focus;
  bool barSelected = false;
  bool goTracking = false;
  bool labelHighlighted = false;
  std::vector<std::string> done;
};

class RunningField {
 public:
  RunningField() : fWindow(*BLooper::Run(std::make_unique<FieldWindow>())) {}

  ~RunningField() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Click(gfx::Point where) {
    Mouse(kMouseDown, where, 1);
    Mouse(kMouseUp, where, 0);
  }

  void Key(char byte) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  void Send(std::uint32_t what) {
    EXPECT_TRUE(fWindow.SendMessage(BMessage(what)).has_value());
  }

  void GoMenu(gfx::Point where) {
    BMessage message(kGoFieldMenu);
    (void)message.AddPoint("where", where);
    EXPECT_TRUE(fWindow.SendMessage(message).has_value());
  }

  FieldState Ask() {
    // Twice, as RunningMenus::Ask().
    BMessage reply;
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    EXPECT_TRUE(fWindow.SendMessage(BMessage(kAsk), &reply).has_value());
    FieldState state;
    state.label = reply.GetString("label", "?");
    state.tracking = reply.GetBool("tracking", false);
    state.popups = reply.GetInt32("popups", -1);
    state.last = reply.GetRect("last", {});
    state.item = reply.GetRect("item", {});
    state.bar = reply.GetRect("bar", {});
    state.labelHighlighted = reply.GetBool("labelHighlighted", false);
    for (std::int32_t i = 0; auto item = reply.FindRect("items", i); i++) {
      state.items.push_back(*item);
    }
    for (std::int32_t i = 0; auto chosen = reply.FindInt32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    state.focus = reply.GetString("focus", "?");
    state.barSelected = reply.GetBool("barSelected", true);
    state.goTracking = reply.GetBool("goTracking", false);
    for (std::int32_t i = 0; auto done = reply.FindString("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  BMessenger fWindow;
};

gfx::Point Center(const gfx::Rect& rect) {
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
  const FieldState before = field.Ask();

  // When
  field.Click(Center(before.item));
  const FieldState opened = field.Ask();
  ASSERT_EQ(opened.items.size(), 3u);
  field.Click(Center(opened.items[2]));
  const FieldState chosen = field.Ask();
  field.Key(keys::kDownArrow);
  const FieldState keyOpened = field.Ask();
  field.Key(keys::kUpArrow);
  field.Key(keys::kUpArrow);
  field.Key(keys::kEnter);
  const FieldState keyChosen = field.Ask();
  field.Send(kDisableField);
  field.Click(Center(before.item));
  const FieldState disabled = field.Ask();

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
  EXPECT_TRUE(keyOpened.tracking);
  EXPECT_EQ(keyOpened.popups, 1);
  EXPECT_EQ(keyOpened.focus, "_mc_mb_");
  EXPECT_EQ(keyChosen.label, "Medium");
  EXPECT_EQ(keyChosen.chosen, (std::vector<std::int32_t>{23, 22}));
  EXPECT_EQ(keyChosen.focus, "field");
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
  // the mouse instead of the bar's only item: it decided in BMenuBar's
  // constructor whether the bar was a menu field's, before it was one,
  // so a click beside the label did nothing (the macOS look's desktop
  // test, 2026-12-04).
  //
  // Given
  RunningField field;
  const FieldState before = field.Ask();
  ASSERT_GT(before.bar.x1 - 4, before.item.x1 + 20);

  // When
  field.Click({before.bar.x1 - 4, (before.bar.y0 + before.bar.y1) / 2});
  const FieldState opened = field.Ask();

  // Then
  EXPECT_TRUE(opened.tracking);
  EXPECT_EQ(opened.popups, 1);
}

// The marks MarginLook drew: their margin and flags.
struct DrawnMark {
  gfx::Rect margin;
  look::ControlStateFlags flags;
};
std::vector<DrawnMark> gMarks;

// A look with wider menu item margins (30 left, 3 top, 20 right, 1 bottom)
// that records the marks it draws into gMarks.
class MarginLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {"menu-margins", "Menu margins", 1, look::ConformanceLevel::c1, {}};
  }

  look::Insets menu_item_margins(const text::TextSystem&) const override {
    return {30, 3, 20, 1};
  }

  void draw_menu_item_mark(look::DrawContext&, const gfx::Rect& margin,
                           const gfx::Color&,
                           look::ControlStateFlags flags) const override {
    gMarks.push_back({margin, flags});
  }
};

// The look "menu-margins" registered once.
void RegisterMarginLook() {
  static const bool registered = look::LookRegistry::get_default().add(
      "menu-margins", [] { return std::make_shared<const MarginLook>(); });
  (void)registered;
}

// A menu item whose label's place the test may ask for.
class PlacedItem : public BMenuItem {
 public:
  using BMenuItem::BMenuItem;
  using BMenuItem::ContentLocation;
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
  look::DrawContext context{canvas, caps, look::Palette::get_default(), text,
                            1};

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
  RegisterMarginLook();
  const test::ScopedLook look("menu-margins");
  gMarks.clear();
  BMenu menu("menu");
  (void)menu.AddItem(std::make_unique<PlacedItem>("One", nullptr));
  auto owned = std::make_unique<PlacedItem>("Two", nullptr);
  PlacedItem* two = owned.get();
  ASSERT_TRUE(menu.AddItem(std::move(owned)));
  two->SetMarked(true);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;

  // When
  menu.ResizeToPreferred();
  (void)menu.RecordTree({caps, look::Palette::get_default(), text, 1});
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  menu.GetItemMargins(&left, &top, &right, &bottom);

  // Then
  EXPECT_EQ((look::Insets{left, top, right, bottom}),
            (look::Insets{30, 3, 20, 1}));
  const gfx::Rect frame = two->Frame();
  EXPECT_EQ(two->ContentLocation().x, frame.x0 + 30);
  ASSERT_EQ(gMarks.size(), 1u);
  EXPECT_EQ(gMarks[0].margin,
            (gfx::Rect{frame.x0, frame.y0, frame.x0 + 30, frame.y1}));
  EXPECT_FALSE(gMarks[0].flags.Has(look::ControlState::disabled));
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
  RegisterMarginLook();
  const test::ScopedLook look("menu-margins");
  RunningField field;
  const FieldState before = field.Ask();
  const MarginLook margins;
  const float haiku =
      margins
          .look::ControlLook::menu_item_margins(text::TextSystem::get_default())
          .left;

  // When
  field.Click(Center(before.item));
  const FieldState opened = field.Ask();

  // Then
  ASSERT_EQ(opened.items.size(), 3u);
  EXPECT_EQ(opened.items[1].x0, before.item.x0 - 8 - (30 - haiku));
}

// A look that leaves a menu field's label unhighlighted while its menu is
// open.
class PlainLabelLook : public test::StubLook {
 public:
  look::LookInfo info() const override {
    return {"plain-label", "Plain label", 1, look::ConformanceLevel::c1, {}};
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
  static const bool registered = look::LookRegistry::get_default().add(
      "plain-label", [] { return std::make_shared<const PlainLabelLook>(); });
  (void)registered;
  const auto opened = [] {
    RunningField field;
    const FieldState before = field.Ask();
    field.Click(Center(before.item));
    return field.Ask();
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
  EXPECT_TRUE(highlighted.labelHighlighted);
  EXPECT_TRUE(plain.tracking);
  EXPECT_FALSE(plain.labelHighlighted);
}

TEST(MenuFieldTest, GoOnTheFieldsMenuStaysInThatMenu) {
  // What is tested: With a ManualClock: window code opens the menu of a
  // menu field showing "Medium" with Go() at (250, 150), away from the
  // field (auto invoke); the clock is advanced past the click time; the
  // mouse is moved over the field's bar, pressed and released there.
  // The menu is opened again the same way, the mouse moved over the bar,
  // then onto "Large" and clicked.
  // Success criteria: Go() opens the menu without the field's bar
  // tracking. With the mouse over the bar the menu stays open and the
  // bar's item is not selected; released over the bar, the menu closes
  // with nothing chosen ("-"), not with the bar's item. The second time
  // "Large" is chosen (23) and reported done, the field shows "Large",
  // and the bar's item is not selected afterwards.
  // Why it matters: Go() on a menu that has a supermenu (here the field's
  // bar) is supported: the tracking must stay in the menu Go() opened.
  // Climbing into the bar selected its item, left it selected after the
  // menu closed and could report the bar's item as the choice (open
  // question Q11 of the defect analysis).
  //
  // Given
  ManualClock clock;
  Clock::SetDefault(&clock);
  {
    RunningField field;
    const FieldState before = field.Ask();

    // When
    field.GoMenu({250, 150});
    const FieldState opened = field.Ask();
    clock.Advance(1s);
    field.Mouse(kMouseMoved, Center(before.item), 0);
    const FieldState overBar = field.Ask();
    field.Mouse(kMouseDown, Center(before.item), 1);
    field.Mouse(kMouseUp, Center(before.item), 0);
    const FieldState releasedOverBar = field.Ask();
    field.GoMenu({250, 150});
    const FieldState reopened = field.Ask();
    ASSERT_EQ(reopened.items.size(), 3u);
    clock.Advance(1s);
    field.Mouse(kMouseMoved, Center(before.item), 0);
    field.Mouse(kMouseMoved, Center(reopened.items[2]), 0);
    field.Click(Center(reopened.items[2]));
    const FieldState chosen = field.Ask();

    // Then
    EXPECT_EQ(before.label, "Medium");
    EXPECT_TRUE(opened.goTracking);
    EXPECT_FALSE(opened.tracking);
    EXPECT_EQ(opened.popups, 1);
    EXPECT_TRUE(overBar.goTracking);
    EXPECT_EQ(overBar.popups, 1);
    EXPECT_FALSE(overBar.barSelected);
    EXPECT_FALSE(releasedOverBar.goTracking);
    EXPECT_EQ(releasedOverBar.popups, 0);
    EXPECT_FALSE(releasedOverBar.barSelected);
    EXPECT_EQ(releasedOverBar.label, "Medium");
    EXPECT_TRUE(releasedOverBar.chosen.empty());
    EXPECT_EQ(releasedOverBar.done, (std::vector<std::string>{"-"}));
    EXPECT_TRUE(reopened.goTracking);
    EXPECT_FALSE(chosen.goTracking);
    EXPECT_FALSE(chosen.tracking);
    EXPECT_EQ(chosen.popups, 0);
    EXPECT_FALSE(chosen.barSelected);
    EXPECT_EQ(chosen.label, "Large");
    EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{23}));
    EXPECT_EQ(chosen.done, (std::vector<std::string>{"-", "Large"}));
  }
  Clock::SetDefault(nullptr);
}

TEST(MenuTest, AMenuIsNotRedrawnAfterSticky) {
  // What is tested: IsRedrawAfterSticky() of a new menu.
  // Success criteria: False.
  // Why it matters: Haiku's BMenu answers false; ported code that asks
  // must get the same answer.
  //
  // Given
  const BMenu menu("menu");

  // When
  const bool redraw = menu.IsRedrawAfterSticky();

  // Then
  EXPECT_FALSE(redraw);
}

TEST(MenuTest, ShortcutSymbolsFollowTheCommandKey) {
  // What is tested: A menu with a Command shortcut and one with a Control
  // shortcut, each laid out with Alt as the Command key (the default) and
  // with BCommandKey::Control; the symbols beside the shortcuts.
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
  const auto widthOf = [](BModifier modifier) {
    BMenu menu("Edit");
    menu.AddItem(Item("Copy", 1, 'C', modifier));
    return menu.PreferredSize().w;
  };
  const float commandWithAlt = widthOf(BModifier::Command);
  const float controlWithAlt = widthOf(BModifier::Control);
  const MenuSymbol commandSymbolWithAlt = CommandSymbol();
  const MenuSymbol controlSymbolWithAlt = ControlSymbol();

  // When
  BApplication::SetCommandKey(BCommandKey::Control);
  const float commandWithCtrl = widthOf(BModifier::Command);
  const float controlWithCtrl = widthOf(BModifier::Control);
  const MenuSymbol commandSymbolWithCtrl = CommandSymbol();
  const MenuSymbol controlSymbolWithCtrl = ControlSymbol();
  BApplication::SetCommandKey(BCommandKey::Alt);

  // Then
  EXPECT_EQ(MenuSymbolWidth(MenuSymbol::Command),
            MenuSymbolWidth(MenuSymbol::Alt));
  EXPECT_NE(MenuSymbolImage(MenuSymbol::Command), gfx::ImageHandle{});
  EXPECT_NE(MenuSymbolImage(MenuSymbol::Command),
            MenuSymbolImage(MenuSymbol::Alt));
  EXPECT_NE(MenuSymbolImage(MenuSymbol::Command),
            MenuSymbolImage(MenuSymbol::Menu));
  EXPECT_EQ(controlSymbolWithAlt, MenuSymbol::Control);
  EXPECT_EQ(controlWithAlt - commandWithAlt, 5);
#ifdef __APPLE__
  EXPECT_EQ(commandSymbolWithAlt, MenuSymbol::Command);
  EXPECT_EQ(commandSymbolWithCtrl, MenuSymbol::Command);
  EXPECT_EQ(controlSymbolWithCtrl, MenuSymbol::Control);
  EXPECT_EQ(commandWithCtrl, commandWithAlt);
  EXPECT_EQ(controlWithCtrl, controlWithAlt);
#else
  EXPECT_EQ(commandSymbolWithAlt, MenuSymbol::Alt);
  EXPECT_EQ(commandSymbolWithCtrl, MenuSymbol::Control);
  EXPECT_EQ(controlSymbolWithCtrl, MenuSymbol::Alt);
  EXPECT_EQ(commandWithCtrl, commandWithAlt + 5);
  EXPECT_EQ(controlWithCtrl, controlWithAlt - 5);
#endif
}

}  // namespace
