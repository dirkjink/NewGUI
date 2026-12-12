/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/view.hpp>

#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kAsk = four_char_code("ASK ");
constexpr std::uint32_t kDecline = four_char_code("DECL");

// A view that records the context menu requests and keys it gets; it
// answers requests with \a answer.
class AskedView : public BView {
 public:
  AskedView(gfx::Rect frame, std::string_view name, bool answer,
            std::vector<std::string>& log)
      : BView(frame, name, kFollowLeftTop,
              BViewFlag::WillDraw | BViewFlag::Navigable),
        fAnswer(answer),
        fLog(log) {}

  bool ContextMenuRequested(gfx::Point where) override {
    fLog.push_back(std::string(name()) + " asked at " +
                   std::to_string(std::lround(where.x)) + "," +
                   std::to_string(std::lround(where.y)));
    return fAnswer;
  }

  void KeyDown(std::string_view bytes) override {
    fLog.push_back(std::string(name()) + " key " +
                   std::to_string(bytes.size()));
  }

  void SetAnswer(bool answer) { fAnswer = answer; }

 private:
  bool fAnswer;
  std::vector<std::string>& fLog;
};

// A window with a view "parent" (200 × 100 at 10, 10) that shows context
// menus, and in it a focused view "child" (40 × 20 at 20, 20) that does
// not; kDecline makes the parent decline too; kAsk is answered with the
// log.
class AskWindow : public BWindow {
 public:
  AskWindow() : BWindow({0, 0, 300, 200}, "asks") {
    auto parent = std::make_unique<AskedView>(gfx::Rect{10, 10, 210, 110},
                                              "parent", true, fLog);
    fParent = parent.get();
    BView* child = parent->AddChild(std::make_unique<AskedView>(
        gfx::Rect{20, 20, 60, 40}, "child", false, fLog));
    AddChild(std::move(parent));
    child->MakeFocus(true);
  }

  void message_received(Message* message) override {
    if (message->what == kDecline) {
      fParent->SetAnswer(false);
      return;
    }
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    for (const std::string& entry : fLog) {
      (void)reply.add_string("log", entry);
    }
    (void)message->send_reply(reply);
  }

 private:
  AskedView* fParent = nullptr;
  std::vector<std::string> fLog;
};

// A key with its code, bytes and modifiers sent to \a window.
void SendKey(const Messenger& window, std::int32_t code, std::string_view bytes,
             BModifierFlags modifiers = {}) {
  Message message(msg_key_down);
  (void)message.add_int32("key", code);
  (void)message.add_string("bytes", bytes);
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
  EXPECT_TRUE(window.send_message(message).has_value());
}

TEST(ContextMenuKeyTest, TheFocusAndItsParentsAreAsked) {
  // What is tested: A running window whose focused view does not show
  // context menus, inside a parent that does: the Menu key; Shift+F10;
  // F10 alone; Control+Shift+F10; then, with the parent declining, the
  // Menu key again.
  // Success criteria: The Menu key and Shift+F10 ask the focus view (at
  // the middle of its bounds, 20, 10), then the parent (100, 50), which
  // shows its menu: the key goes no further. F10 and Control+Shift+F10
  // ask nobody and reach the focus view as keys (one byte: Haiku's
  // B_FUNCTION_KEY). With nobody answering, the Menu key reaches the
  // focus view as a key that types nothing.
  // Why it matters: Windows and the Linux desktops open context menus with
  // the Menu key and Shift+F10; without a mouse they are reachable only
  // so.
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<AskWindow>());
  const std::string function(1, keys::kFunctionKey);

  // When
  SendKey(window, keys::kMenuKeyCode, "");
  SendKey(window, keys::kF10KeyCode, function, BModifier::Shift);
  SendKey(window, keys::kF10KeyCode, function);
  SendKey(window, keys::kF10KeyCode, function,
          BModifier::Shift | BModifier::Control);
  EXPECT_TRUE(window.send_message(Message(kDecline)).has_value());
  SendKey(window, keys::kMenuKeyCode, "");
  Message reply;
  EXPECT_TRUE(window.send_message(Message(kAsk), &reply).has_value());
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  std::vector<std::string> log;
  for (std::int32_t i = 0; auto entry = reply.find_string("log", i); i++) {
    log.emplace_back(*entry);
  }
  EXPECT_EQ(log, (std::vector<std::string>{
                     "child asked at 20,10", "parent asked at 100,50",
                     "child asked at 20,10", "parent asked at 100,50",
                     "child key 1", "child key 1", "child asked at 20,10",
                     "parent asked at 100,50", "child key 0"}));
}

// A window with a focused text view (200 × 60 at 10, 10) holding "Hello",
// the caret at its end; kAsk is answered with the open popups, the first
// one's frame and the point below the caret on the screen.
class TextWindow : public BWindow {
 public:
  TextWindow() : BWindow({0, 0, 300, 200}, "text") {
    auto text = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 210, 70}, "text", gfx::Rect{0, 0, 200, 60},
        kFollowLeftTop, BViewFlag::WillDraw | BViewFlag::Navigable);
    fText = text.get();
    AddChild(std::move(text));
    fText->set_text("Hello");
    fText->select(5, 5);
    fText->MakeFocus(true);
  }

  void message_received(Message* message) override {
    if (message->what != kAsk) {
      BWindow::message_received(message);
      return;
    }
    Message reply(kAsk);
    (void)reply.add_int32("popups", CountPopups());
    if (CountPopups() > 0) {
      (void)reply.add_rect("popup", PopupAt(0)->Frame());
    }
    float height = 0;
    const gfx::Point caret = fText->point_at(5, &height);
    (void)reply.add_point("below",
                          fText->ConvertToScreen({caret.x, caret.y + height}));
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextView* fText = nullptr;
};

TEST(ContextMenuKeyTest, TextViewsOpenTheirMenuAtTheCaret) {
  // What is tested: A focused text view with "Hello", the caret at its end,
  // in a running window: the Menu key.
  // Success criteria: Haiku's context menu of text views opens in a popup
  // whose top left is the point below the caret (within its border).
  // Why it matters: Undo, Cut, Copy, Paste and Select all must be
  // reachable from the keyboard where the user types.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Messenger window = *Looper::run(std::make_unique<TextWindow>());

  // When
  SendKey(window, keys::kMenuKeyCode, "");
  Message reply;
  EXPECT_TRUE(window.send_message(Message(kAsk), &reply).has_value());
  EXPECT_TRUE(window.send_message(Message(kAsk), &reply).has_value());
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(reply.get_int32("popups", -1), 1);
  const gfx::Rect popup = reply.get_rect("popup", {});
  const gfx::Point below = reply.get_point("below", {});
  EXPECT_NEAR(popup.x0, below.x, 2);
  EXPECT_NEAR(popup.y0, below.y, 2);
}

}  // namespace
