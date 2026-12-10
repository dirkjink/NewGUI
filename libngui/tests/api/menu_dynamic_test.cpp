/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/menu.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t kAsk = FourCharCode("ASK ");
constexpr std::uint32_t kQuitMenus = FourCharCode("QUIT");

std::unique_ptr<BMenuItem> Item(std::string_view label) {
  return std::make_unique<BMenuItem>(label, std::make_unique<BMessage>(1));
}

// A menu whose items are made when it opens: InitialAdd empties it and
// adds "First", each Processing one more, up to "Third". It records the
// states it was asked with.
class DynamicMenu : public BMenu {
 public:
  explicit DynamicMenu(std::vector<std::string>& log)
      : BMenu("Recent"), fLog(log) {}

  bool AddDynamicItem(AddState state) override {
    static const char* const kLabels[] = {"First", "Second", "Third"};
    fLog.push_back(state == AddState::InitialAdd   ? "initial"
                   : state == AddState::Processing ? "processing"
                                                   : "abort");
    if (state == AddState::InitialAdd) {
      (void)RemoveItems(0, CountItems());
    }
    (void)AddItem(Item(kLabels[CountItems()]));
    return CountItems() < 3;
  }

 private:
  std::vector<std::string>& fLog;
};

// A menu bar that adds a menu "Help" when it is attached.
class DynamicBar : public BMenuBar {
 public:
  DynamicBar(std::vector<std::string>& log)
      : BMenuBar(gfx::Rect{0, 0, 300, 20}, "bar"), fLog(log) {}

  bool AddDynamicItem(AddState state) override {
    fLog.push_back(std::string("bar ") +
                   (state == AddState::InitialAdd ? "initial" : "processing"));
    if (state == AddState::InitialAdd) {
      (void)AddItem(std::make_unique<BMenu>("Help"));
    }
    return false;
  }

 private:
  std::vector<std::string>& fLog;
};

// A window with a DynamicBar holding a DynamicMenu "Recent" (first) and
// a menu "Edit" whose tracking hook counts its calls and ends the
// tracking once kQuitMenus came. kAsk is answered with the log, the
// labels of the bar and of "Recent", the open popups and the hook's calls.
class DynamicWindow : public BWindow {
 public:
  DynamicWindow() : BWindow({0, 0, 300, 200}, "dynamic") {
    auto bar = std::make_unique<DynamicBar>(fLog);
    auto recent = std::make_unique<DynamicMenu>(fLog);
    fRecent = recent.get();
    bar->AddItem(std::move(recent));
    auto edit = std::make_unique<BMenu>("Edit");
    edit->AddItem(Item("Cut"));
    edit->SetTrackingHook([this](BMenu* menu) {
      fHookCalls++;
      fHookMenu = menu->Name();
      return fQuit;
    });
    bar->AddItem(std::move(edit));
    fBar = static_cast<BMenuBar*>(AddChild(std::move(bar)));
  }

  void MessageReceived(BMessage* message) override {
    if (message->what == kQuitMenus) {
      fQuit = true;
      return;
    }
    if (message->what != kAsk) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kAsk);
    for (const std::string& entry : fLog) {
      (void)reply.AddString("log", entry);
    }
    for (int32 i = 0; i < fBar->CountItems(); i++) {
      (void)reply.AddString("bar", fBar->ItemAt(i)->Label());
    }
    for (int32 i = 0; i < fRecent->CountItems(); i++) {
      (void)reply.AddString("recent", fRecent->ItemAt(i)->Label());
    }
    (void)reply.AddInt32("popups", CountPopups());
    (void)reply.AddBool("tracking", fBar->IsTracking());
    (void)reply.AddInt32("hookCalls", fHookCalls);
    (void)reply.AddString("hookMenu", fHookMenu);
    (void)message->SendReply(reply);
  }

 private:
  BMenuBar* fBar = nullptr;
  DynamicMenu* fRecent = nullptr;
  std::vector<std::string> fLog;
  bool fQuit = false;
  int32 fHookCalls = 0;
  std::string fHookMenu;
};

struct DynamicState {
  std::vector<std::string> log;
  std::vector<std::string> bar;
  std::vector<std::string> recent;
  int32 popups = -1;
  bool tracking = false;
  int32 hookCalls = 0;
  std::string hookMenu;
};

DynamicState Ask(const BMessenger& window) {
  BMessage reply;
  EXPECT_TRUE(window.SendMessage(BMessage(kAsk), &reply).has_value());
  EXPECT_TRUE(window.SendMessage(BMessage(kAsk), &reply).has_value());
  DynamicState state;
  for (int32 i = 0; auto entry = reply.FindString("log", i); i++) {
    state.log.emplace_back(*entry);
  }
  for (int32 i = 0; auto entry = reply.FindString("bar", i); i++) {
    state.bar.emplace_back(*entry);
  }
  for (int32 i = 0; auto entry = reply.FindString("recent", i); i++) {
    state.recent.emplace_back(*entry);
  }
  state.popups = reply.GetInt32("popups", -1);
  state.tracking = reply.GetBool("tracking", false);
  state.hookCalls = reply.GetInt32("hookCalls", 0);
  state.hookMenu = reply.GetString("hookMenu", "");
  return state;
}

void Key(const BMessenger& window, char byte, BModifierFlags modifiers = {}) {
  BMessage message(kKeyDown);
  (void)message.AddString("bytes", std::string(1, byte));
  (void)message.AddInt32("modifiers",
                         static_cast<std::int32_t>(modifiers.Raw()));
  EXPECT_TRUE(window.SendMessage(message).has_value());
}

TEST(MenuDynamicTest, DynamicItemsComeWhenTheMenuOpens) {
  // What is tested: A running window whose menu bar adds "Help" when it
  // is attached, and whose first menu "Recent" makes its items when it
  // opens (InitialAdd empties it and adds "First", each Processing one
  // more up to "Third"): the state before opening; Command+Escape; Escape
  // and Command+Escape again.
  // Success criteria: The bar was asked once with InitialAdd and has
  // "Recent", "Edit" and "Help". Before it opens, "Recent" is empty and
  // was not asked; opening asks InitialAdd and Processing twice and shows
  // "First", "Second", "Third" in one popup; opening again makes them
  // anew (three items, not six).
  // Why it matters: Haiku's AddDynamicItem() lets menus show what is
  // current (recent files, windows) without keeping it up to date.
  //
  // Given
  const BMessenger window = *BLooper::Run(std::make_unique<DynamicWindow>());

  // When
  const DynamicState before = Ask(window);
  Key(window, keys::kEscape, BModifier::Command);
  const DynamicState opened = Ask(window);
  Key(window, keys::kEscape);
  Key(window, keys::kEscape, BModifier::Command);
  const DynamicState again = Ask(window);
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);

  // Then
  EXPECT_EQ(before.log, (std::vector<std::string>{"bar initial"}));
  EXPECT_EQ(before.bar, (std::vector<std::string>{"Recent", "Edit", "Help"}));
  EXPECT_TRUE(before.recent.empty());
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.log, (std::vector<std::string>{"bar initial", "initial",
                                                  "processing", "processing"}));
  EXPECT_EQ(opened.recent,
            (std::vector<std::string>{"First", "Second", "Third"}));
  EXPECT_EQ(again.recent, opened.recent);
  EXPECT_EQ(again.log.size(), 7u);
}

TEST(MenuDynamicTest, ATrackingHookEndsTheTracking) {
  // What is tested: The menu "Edit" of a running window's bar has a
  // tracking hook that ends the tracking once told: Command+Escape and
  // Right (from "Recent" to "Edit"); waiting until a poll asked the hook;
  // the hook told to end it; no event, waiting until the menus close.
  // Success criteria: While "Edit" is the deepest open menu its hook is
  // asked with that menu, and the menus stay open while it says no.
  // Once it says yes, a poll (every 50 ms, without any event) closes the
  // menus within 5 s without choosing anything.
  // Why it matters: Haiku's SetTrackingHook() lets applications end
  // menu tracking from their own state (e.g. Deskbar).
  //
  // Given
  const BMessenger window = *BLooper::Run(std::make_unique<DynamicWindow>());

  // When
  Key(window, keys::kEscape, BModifier::Command);
  Key(window, keys::kRightArrow);
  // until the hook was asked by a poll too, not only by the keys (a slow
  // machine may take longer than a few polls)
  DynamicState open = Ask(window);
  for (const auto deadline = std::chrono::steady_clock::now() + 5s;
       open.hookCalls < 2 && std::chrono::steady_clock::now() < deadline;
       open = Ask(window)) {
    std::this_thread::sleep_for(10ms);
  }
  EXPECT_TRUE(window.SendMessage(BMessage(kQuitMenus)).has_value());
  // without any event, until a poll closed the menus
  DynamicState closed = Ask(window);
  for (const auto deadline = std::chrono::steady_clock::now() + 5s;
       closed.tracking && std::chrono::steady_clock::now() < deadline;
       closed = Ask(window)) {
    std::this_thread::sleep_for(10ms);
  }
  (void)window.SendMessage(kQuitRequested);
  (void)window.WaitForLooperQuit(5s);

  // Then
  EXPECT_TRUE(open.tracking);
  EXPECT_EQ(open.popups, 1);
  EXPECT_GE(open.hookCalls, 2);
  EXPECT_EQ(open.hookMenu, "Edit");
  EXPECT_FALSE(closed.tracking);
  EXPECT_EQ(closed.popups, 0);
  EXPECT_GT(closed.hookCalls, open.hookCalls);
}

TEST(MenuDynamicTest, ListsOfItemsGoInAtOnce) {
  // What is tested: AddList() of "B" and "C" at index 1 of a menu with "A"
  // and "D"; of one item at index 9; BListView::Items() of a list with
  // three items.
  // Success criteria: The menu holds "A", "B", "C", "D"; index 9 is
  // refused (false, the menu unchanged). Items() gives the list's items
  // in order, the same objects ItemAt() gives.
  // Why it matters: Haiku's BMenu::AddList() and BListView::Items() are
  // used by ported code to fill and walk lists in one go.
  //
  // Given
  BMenu menu("menu");
  (void)menu.AddItem(Item("A"));
  (void)menu.AddItem(Item("D"));
  std::vector<std::unique_ptr<BMenuItem>> two;
  two.push_back(Item("B"));
  two.push_back(Item("C"));
  std::vector<std::unique_ptr<BMenuItem>> far;
  far.push_back(Item("Z"));
  BListView list(gfx::Rect{0, 0, 100, 100}, "list");
  for (const char* label : {"x", "y", "z"}) {
    (void)list.AddItem(std::make_unique<BStringItem>(label));
  }

  // When
  const bool added = menu.AddList(std::move(two), 1);
  const bool refused = menu.AddList(std::move(far), 9);
  const auto items = list.Items();

  // Then
  EXPECT_TRUE(added);
  EXPECT_FALSE(refused);
  ASSERT_EQ(menu.CountItems(), 4);
  for (const auto& [index, label] : {std::pair{0, "A"}, std::pair{1, "B"},
                                     std::pair{2, "C"}, std::pair{3, "D"}}) {
    EXPECT_EQ(menu.ItemAt(index)->Label(), label);
  }
  ASSERT_EQ(items.size(), 3u);
  for (int32 i = 0; i < 3; i++) {
    EXPECT_EQ(items[static_cast<std::size_t>(i)].get(), list.ItemAt(i));
  }
}

}  // namespace
