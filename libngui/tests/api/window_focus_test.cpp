/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The focus of a Window: Tab and Shift+Tab through the views that take
// it, in the window and in the popup of the focus, and a focus hook that
// removes the view that gains the focus.

#include "api/window_events.hpp"
#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/recording_looper.hpp"
#include "support/stack_layout.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::window;

// A view that may get the focus, with or without its own use of keys.
class FocusView : public View {
 public:
  FocusView(std::string_view name, ViewFlags flags, bool uses_keys = false)
      : View(gfx::Rect{0, 0, 10, 10}, name, follow_left_top, flags),
        uses_keys_(uses_keys) {}

  void key_down(std::string_view bytes) override {
    if (!uses_keys_) {
      View::key_down(bytes);
    }
  }

 private:
  bool uses_keys_;
};

Message tab(ModifierFlags modifiers = {}) {
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\t");
  (void)add_modifiers(key, modifiers);
  return key;
}

TEST(WindowFocusTest, TabMovesTheFocus) {
  // What is tested: Tab, Shift+Tab and Option+Tab in a window with the
  // navigable views A, C (inside the plain view B) and a hidden D, a jump
  // group E, and a navigable view F that uses Tab itself.
  // Success criteria: Without a focus, Tab focuses A; Tab goes on to C,
  // skipping B and the hidden D, then to F; at F the Tab stays, since F
  // uses it; Option+Tab moves to the jump group E even from F, and stays
  // there, as it is the only one; Shift+Tab goes back from E to C (past
  // the hidden D) and A, then wraps around to F.
  // Why it matters: Haiku's keyboard navigation (_KeyboardNavigation(),
  // _FindNextNavigable()), on which every dialog relies.
  //
  // Given
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  owned->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  View* b = owned->add_child(std::make_unique<FocusView>("B", ViewFlags()));
  b->add_child(std::make_unique<FocusView>("C", ViewFlag::navigable));
  owned->add_child(std::make_unique<FocusView>("D", ViewFlag::navigable))
      ->hide();
  owned->add_child(std::make_unique<FocusView>("E", ViewFlag::navigable_jump));
  owned->add_child(std::make_unique<FocusView>("F", ViewFlag::navigable, true));
  const Messenger window = *Looper::run(std::move(owned));
  std::vector<std::string> focus;
  const auto press = [&](ModifierFlags modifiers) {
    ASSERT_TRUE(window.send_message(tab(modifiers)).has_value());
    focus.emplace_back(ask(window).get_string("focus", "?"));
  };

  // When
  press({});
  press({});
  press({});
  press({});
  press(Modifier::option);
  press(Modifier::option);
  press(Modifier::shift);
  press(Modifier::shift);
  press(Modifier::shift);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(focus, (std::vector<std::string>{"A", "C", "F", "F", "E", "E", "C",
                                             "A", "F"}));
}

TEST(WindowFocusTest, ShiftTabWithoutANavigableViewEnds) {
  // What is tested: Shift+Tab and Option+Shift+Tab without a focus in a
  // window whose views are all not navigable (a label and a plain view
  // with a child); Shift+Tab without a focus in a window with the
  // navigable views A and B.
  // Success criteria: The first window still answers within 5 s and has
  // no focus. In the second, Shift+Tab focuses the last navigable view,
  // B.
  // Why it matters: The backward walk wrapped around at the top view for
  // ever when nothing qualified: one key press hung the window (an about
  // box, a form whose controls are all disabled).
  //
  // Given
  auto plain = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  plain->add_child(std::make_unique<FocusView>("label", ViewFlags()));
  plain->add_child(std::make_unique<FocusView>("box", ViewFlags()))
      ->add_child(std::make_unique<FocusView>("inner", ViewFlags()));
  const Messenger window = *Looper::run(std::move(plain));
  auto navigable = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  navigable->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  navigable->add_child(std::make_unique<FocusView>("B", ViewFlag::navigable));
  const Messenger second = *Looper::run(std::move(navigable));

  // When
  ASSERT_TRUE(window.send_message(tab(Modifier::shift)).has_value());
  ASSERT_TRUE(
      window.send_message(tab(Modifier::shift | Modifier::option)).has_value());
  Message reply;
  const auto answered = window.send_message(Message(msg_ask), &reply, 5s);
  ASSERT_TRUE(second.send_message(tab(Modifier::shift)).has_value());
  const std::string last(ask(second).get_string("focus", "?"));
  ASSERT_TRUE(second.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(second.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(answered.has_value()) << "the window hangs after Shift+Tab";
  EXPECT_EQ(reply.get_string("focus", "?"), "");
  EXPECT_EQ(last, "B");
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

constexpr std::uint32_t msg_focus_in_popup = four_char_code("FPOP");

// A window that opens a popup with the navigable views P1 and P2 on
// msg_focus_in_popup and focuses the view named in its "focus".
class PopupFocusWindow : public TestWindow {
 public:
  PopupFocusWindow() : TestWindow(gfx::Rect{0, 0, 100, 100}) {}

  void message_received(Message* message) override {
    if (message->what != msg_focus_in_popup) {
      TestWindow::message_received(message);
      return;
    }
    auto root = std::make_unique<FocusView>("popup", ViewFlags());
    root->add_child(std::make_unique<FocusView>("P1", ViewFlag::navigable));
    root->add_child(std::make_unique<FocusView>("P2", ViewFlag::navigable));
    View* popup = open_popup(std::move(root));
    if (popup == nullptr) {
      return;
    }
    if (View* focus = popup->find_view(message->get_string("focus", ""))) {
      focus->make_focus(true);
    }
  }
};

TEST(WindowFocusTest, TabStaysInThePopupOfTheFocus) {
  // What is tested: A window with the focus in a popup of navigable views
  // P1 and P2: once without a navigable view of its own, pressed
  // Shift+Tab and Option+Shift+Tab from P1, Tab from P2; once with the
  // navigable views A and B, pressed Shift+Tab from P1 and Tab from P2.
  // Success criteria: The window still answers within 5 s each time. The
  // focus goes round in the popup: Shift+Tab from P1 and Tab from P2 go
  // to the other one, also when the window has navigable views;
  // Option+Shift+Tab (to a jump group, of which there is none) leaves the
  // focus where it is.
  // Why it matters: Finding 2 of the defect analysis of 2026-12-06: the
  // backward walk left the popup at its root and went round the window's
  // own views for ever, looking for the focus (a hang of the window with
  // the focus in a color well's picker); in Haiku a popup is a window
  // of its own.
  //
  // Given
  const Messenger plain = *Looper::run(std::make_unique<PopupFocusWindow>());
  auto with_views = std::make_unique<PopupFocusWindow>();
  with_views->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  with_views->add_child(std::make_unique<FocusView>("B", ViewFlag::navigable));
  const Messenger navigable = *Looper::run(std::move(with_views));
  const auto focus_and_press = [](const Messenger& window, const char* focus,
                                  ModifierFlags modifiers) -> std::string {
    Message open(msg_focus_in_popup);
    (void)open.add_string("focus", focus);
    EXPECT_TRUE(window.send_message(open).has_value());
    EXPECT_TRUE(window.send_message(tab(modifiers)).has_value());
    Message reply;
    if (!window.send_message(Message(msg_ask), &reply, 5s).has_value()) {
      return "hangs";
    }
    return std::string(reply.get_string("focus", "?"));
  };

  // When
  std::vector<std::string> focus;
  focus.push_back(focus_and_press(plain, "P1", Modifier::shift));
  if (focus.back() != "hangs") {
    focus.push_back(
        focus_and_press(plain, "P1", Modifier::shift | Modifier::option));
  }
  if (focus.back() != "hangs") {
    focus.push_back(focus_and_press(plain, "P2", {}));
  }
  focus.push_back(focus_and_press(navigable, "P1", Modifier::shift));
  if (focus.back() != "hangs") {
    focus.push_back(focus_and_press(navigable, "P2", {}));
  }

  // Then
  ASSERT_EQ(focus, (std::vector<std::string>{"P2", "P1", "P1", "P2", "P1"}))
      << "\"hangs\": the window did not answer within 5 s";
  for (const Messenger& window : {plain, navigable}) {
    ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
    ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  }
}

// A view that, when it loses the focus, takes the view named "next" out of
// the window and keeps it.
class RemovesNextFocus : public View {
 public:
  RemovesNextFocus() : View(gfx::Rect{0, 0, 10, 10}, "old") {}

  void make_focus(bool focus) override {
    View::make_focus(focus);
    if (!focus && window() != nullptr) {
      if (View* next = window()->find_view("next")) {
        removed = next->remove_self();
      }
    }
  }

  std::unique_ptr<View> removed;
};

TEST(WindowFocusTest, AFocusHookMayRemoveTheViewThatGainsTheFocus) {
  // What is tested: A window with the focus view "old", whose
  // make_focus(false) takes the view "next" out of the window, and "next";
  // "next" is given the focus.
  // Success criteria: "old" lost the focus, "next" is out of the window and
  // the window has no focus view.
  // Why it matters: make_focus(true) first takes the focus from the old
  // focus view through its make_focus(false), a hook. It then set the focus
  // through the window of the new view without looking whether the view
  // still had one (a null dereference), or made a view outside the window
  // its focus.
  //
  // Given
  Window window({0, 0, 200, 100}, "Focus");
  auto* old = dynamic_cast<RemovesNextFocus*>(
      window.add_child(std::make_unique<RemovesNextFocus>()));
  View* next = window.add_child(
      std::make_unique<View>(gfx::Rect{20, 0, 30, 10}, "next"));
  old->make_focus(true);
  ASSERT_EQ(window.current_focus(), old);

  // When
  next->make_focus();

  // Then
  ASSERT_EQ(old->removed.get(), next);
  EXPECT_EQ(next->window(), nullptr);
  EXPECT_EQ(window.current_focus(), nullptr);
}

}  // namespace
