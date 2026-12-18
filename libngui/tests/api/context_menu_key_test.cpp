/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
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

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_decline = four_char_code("DECL");

// A view that records the context menu requests and keys it gets; it
// answers requests with \a answer.
class AskedView : public View {
 public:
  AskedView(gfx::Rect frame, std::string_view name, bool answer,
            std::vector<std::string>& log)
      : View(frame, name, follow_left_top,
             ViewFlag::will_draw | ViewFlag::navigable),
        answer_(answer),
        log_(log) {}

  bool context_menu_requested(gfx::Point where) override {
    log_.push_back(std::string(name()) + " asked at " +
                   std::to_string(std::lround(where.x)) + "," +
                   std::to_string(std::lround(where.y)));
    return answer_;
  }

  void key_down(std::string_view bytes) override {
    log_.push_back(std::string(name()) + " key " +
                   std::to_string(bytes.size()));
  }

  void set_answer(bool answer) { answer_ = answer; }

 private:
  bool answer_;
  std::vector<std::string>& log_;
};

// A window with a view "parent" (200 × 100 at 10, 10) that shows context
// menus, and in it a focused view "child" (40 × 20 at 20, 20) that does
// not; msg_decline makes the parent decline too; msg_ask is answered with the
// log.
class AskWindow : public Window {
 public:
  AskWindow() : Window({0, 0, 300, 200}, "asks") {
    auto parent = std::make_unique<AskedView>(gfx::Rect{10, 10, 210, 110},
                                              "parent", true, log_);
    parent_ = parent.get();
    View* child = parent->add_child(std::make_unique<AskedView>(
        gfx::Rect{20, 20, 60, 40}, "child", false, log_));
    add_child(std::move(parent));
    child->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_decline) {
      parent_->set_answer(false);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& entry : log_) {
      (void)reply.add_string("log", entry);
    }
    (void)message->send_reply(reply);
  }

 private:
  AskedView* parent_ = nullptr;
  std::vector<std::string> log_;
};

// A key with its code, bytes and modifiers sent to \a window.
void send_key(const Messenger& window, std::int32_t code,
              std::string_view bytes, ModifierFlags modifiers = {}) {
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
  const std::string function(1, keys::function_key);

  // When
  send_key(window, keys::menu_key_code, "");
  send_key(window, keys::f10_key_code, function, Modifier::shift);
  send_key(window, keys::f10_key_code, function);
  send_key(window, keys::f10_key_code, function,
           Modifier::shift | Modifier::control);
  EXPECT_TRUE(window.send_message(Message(msg_decline)).has_value());
  send_key(window, keys::menu_key_code, "");
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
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
// the caret at its end; msg_ask is answered with the open popups, the first
// one's frame and the point below the caret on the screen.
class TextWindow : public Window {
 public:
  TextWindow() : Window({0, 0, 300, 200}, "text") {
    auto text = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 210, 70}, "text", gfx::Rect{0, 0, 200, 60},
        follow_left_top, ViewFlag::will_draw | ViewFlag::navigable);
    text_ = text.get();
    add_child(std::move(text));
    text_->set_text("Hello");
    text_->select(5, 5);
    text_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("popups", count_popups());
    if (count_popups() > 0) {
      (void)reply.add_rect("popup", popup_at(0)->frame());
    }
    const gfx::Point caret = text_->point_at(5);
    const float height = text_->caret_height(5);
    (void)reply.add_point(
        "below", text_->convert_to_screen({caret.x, caret.y + height}));
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextView* text_ = nullptr;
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
  send_key(window, keys::menu_key_code, "");
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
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
