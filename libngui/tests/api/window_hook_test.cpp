/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Hooks of the views of a Window that take messages or views: a mouse
// hook that removes the view under the mouse, hooks that take the
// current message, and a draw hook that resizes its window.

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

// What views heard while they were out of the window, for the test thread.
struct OutOfWindow {
  std::mutex lock;
  std::vector<std::string> heard;
  // kept alive, so that a call to a removed view is seen, not a crash
  std::vector<std::unique_ptr<View>> removed;

  void add(std::string entry) {
    const std::scoped_lock guard(lock);
    heard.push_back(std::move(entry));
  }
};

// A view that notes the mouse transits it hears while out of the window.
class OutsideView : public View {
 public:
  OutsideView(gfx::Rect frame, std::string_view name,
              std::shared_ptr<OutOfWindow> record)
      : View(frame, name, follow_left_top, ViewFlags()),
        record_(std::move(record)) {}

  void mouse_moved(gfx::Point /*where*/, MouseTransit transit,
                   const Message* /*dragged*/) override {
    if (window() == nullptr) {
      record_->add(name() + " " + ::name(transit));
    }
  }

 protected:
  std::shared_ptr<OutOfWindow> record_;
};

// An OutsideView that removes the view \a victim from the window when it
// hears \a trigger, a transit, with the mouse at \a from_y or below in the
// window; a listener (set_event_mask(EventMask::pointer)) if \a listens.
class RemovingView : public OutsideView {
 public:
  RemovingView(gfx::Rect frame, std::string_view name,
               std::shared_ptr<OutOfWindow> record, MouseTransit trigger,
               float from_y, std::string_view victim, bool listens)
      : OutsideView(frame, name, std::move(record)),
        trigger_(trigger),
        from_y_(from_y),
        victim_(victim),
        listens_(listens) {}

  void attached_to_window() override {
    if (listens_) {
      set_event_mask(EventMask::pointer);
    }
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag) override {
    OutsideView::mouse_moved(where, transit, drag);
    if (transit != trigger_ || window() == nullptr ||
        convert_to_window(where).y < from_y_) {
      return;
    }
    if (View* victim = window()->find_view(victim_)) {
      std::unique_ptr<View> removed = victim->remove_self();
      const std::scoped_lock guard(record_->lock);
      record_->removed.push_back(std::move(removed));
    }
  }

 private:
  MouseTransit trigger_;
  float from_y_;
  std::string victim_;
  bool listens_;
};

TEST(WindowHookTest, AMouseHookMayRemoveTheViewUnderTheMouse) {
  // What is tested: A window with A {0, 0, 50, 50}, which removes X when
  // the mouse exits it, X {50, 0, 100, 50}, a pointer listener L
  // {0, 90, 10, 100}, which removes Y when it hears the mouse outside it
  // below y 60, and Y {50, 60, 100, 90}. The mouse moves to (25, 25) in A, to
  // (75, 25), where X was, to (80, 25), then to (75, 75) and (76, 76) in
  // Y.
  // Success criteria: Both views are removed, and no removed view hears
  // a transit after it left the window (they are kept alive to see
  // that): not X entered when A's exit removed it, nor exited on the
  // next move, nor Y entered after L removed it.
  // Why it matters: A hook that removed the view the mouse just entered
  // left the window calling a destroyed view and keeping a dangling mouse
  // view.
  //
  // Given
  auto record = std::make_shared<OutOfWindow>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  owned->add_child(std::make_unique<RemovingView>(gfx::Rect{0, 0, 50, 50}, "A",
                                                  record, MouseTransit::exited,
                                                  0.0F, "X", false));
  owned->add_child(
      std::make_unique<OutsideView>(gfx::Rect{50, 0, 100, 50}, "X", record));
  owned->add_child(
      std::make_unique<RemovingView>(gfx::Rect{0, 90, 10, 100}, "L", record,
                                     MouseTransit::outside, 60.0F, "Y", true));
  owned->add_child(
      std::make_unique<OutsideView>(gfx::Rect{50, 60, 100, 90}, "Y", record));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  for (const gfx::Point where :
       {gfx::Point{25, 25}, gfx::Point{75, 25}, gfx::Point{80, 25},
        gfx::Point{75, 75}, gfx::Point{76, 76}}) {
    ASSERT_TRUE(
        window.send_message(mouse(msg_mouse_moved, where, 0)).has_value());
  }
  Message reply;
  ASSERT_TRUE(window.send_message(Message(msg_ask), &reply, 5s).has_value());
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  const std::scoped_lock guard(record->lock);
  EXPECT_EQ(record->removed.size(), 2U);
  EXPECT_EQ(record->heard, std::vector<std::string>());
  // The removed views hold the record that holds them: released here,
  // or neither is ever freed (LeakSanitizer, preset asan).
  record->removed.clear();
}

// A view whose first draw() resizes its window to 300 × 200.
class ResizesWindowWhenDrawn : public View {
 public:
  ResizesWindowWhenDrawn() : View(gfx::Rect{0, 0, 50, 50}, "resizer") {}

  void draw(look::DrawContext& /*context*/) override {
    draws++;
    if (draws == 1) {
      window()->resize_to(300, 200);
    }
  }

  int draws = 0;
};

TEST(WindowHookTest, ADrawHookMayResizeItsWindow) {
  // What is tested: A window of 200 × 100 that does not run, with a view
  // whose first draw() resizes the window to 300 × 200; the frame that is
  // due, then the one the resize asked for.
  // Success criteria: The first update ends without a frame and asks for
  // another one; that one draws the window at 300 × 200, and nothing more
  // is due.
  // Why it matters: A resize drops the window's surface. The frame checked
  // the surface only before the views' draw() and used it afterwards (a
  // null dereference).
  //
  // Given
  Window window({100, 100, 300, 200}, "Resized");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  auto* resizer = dynamic_cast<ResizesWindowWhenDrawn*>(
      window.add_child(std::make_unique<ResizesWindowWhenDrawn>()));

  // When
  window.update_if_needed();
  const std::uint64_t frames_while_resized = window.frame_count();
  const bool another_frame = window.needs_update();
  window.update_if_needed();

  // Then
  EXPECT_EQ(resizer->draws, 1);
  EXPECT_EQ(window.bounds(), (gfx::Rect{0, 0, 300, 200}));
  EXPECT_EQ(frames_while_resized, 0U);
  EXPECT_TRUE(another_frame);
  EXPECT_EQ(window.frame_count(), 1U);
  EXPECT_FALSE(window.needs_update());
  ASSERT_NE(window.display_list(), nullptr);
  EXPECT_EQ(gfx::dump_text(*window.display_list())
                .rfind("DisplayList bounds=[0 0 300 200]", 0),
            0U);
}

// A view that takes the window's current message in key_down() and when it
// hears msg_colors_updated, and destroys it at once.
class TakesTheMessage : public View {
 public:
  TakesTheMessage(std::string_view name, std::shared_ptr<LooperRecord> record)
      : View(gfx::Rect{0, 0, 10, 10}, name), record_(std::move(record)) {}

  void key_down(std::string_view bytes) override {
    record_->add(name() + " key " + std::string(bytes));
    (void)window()->detach_current_message();
  }

  void message_received(Message* message) override {
    if (message->what != msg_colors_updated) {
      View::message_received(message);
      return;
    }
    record_->add(name() + " colors");
    (void)window()->detach_current_message();
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A view that notes when it hears msg_colors_updated.
class NotesColors : public View {
 public:
  NotesColors(std::string_view name, std::shared_ptr<LooperRecord> record)
      : View(gfx::Rect{20, 0, 30, 10}, name), record_(std::move(record)) {}

  void message_received(Message* message) override {
    if (message->what == msg_colors_updated) {
      record_->add(name() + " colors");
    }
    View::message_received(message);
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A window whose frame_resized() takes the current message and destroys it
// at once.
class TakesWhenResized : public TestWindow {
 public:
  using TestWindow::TestWindow;

  void frame_resized(float /*width*/, float /*height*/) override {
    (void)detach_current_message();
  }
};

TEST(WindowHookTest, AKeyHookMayTakeTheCurrentMessage) {
  // What is tested: A running window with the focus view "taker", whose
  // key_down() takes the window's current message
  // (detach_current_message()) and destroys it, and the view "listener",
  // which hears the keys besides the focus (set_event_mask()); a key "x" is
  // sent.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); the listener hears the key "x" after the
  // focus view.
  // Why it matters: Any hook may take the current message, which is the
  // caller's then. The window went on reading the message, and the typed
  // text inside it, for the views that hear the key after the focus view.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  View* taker =
      owned->add_child(std::make_unique<TakesTheMessage>("taker", record));
  View* listener = owned->add_child(std::make_unique<EventView>(
      gfx::Rect{20, 0, 30, 10}, "listener", record));
  listener->set_event_mask(EventMask::keyboard);
  taker->make_focus();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  Message key(msg_key_down);
  (void)key.add_string("bytes", "x");
  ASSERT_TRUE(window.send_message(key).has_value());
  (void)ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"listener attached", "taker key x",
                                      "listener key x"}));
}

TEST(WindowHookTest, AViewMayTakeAMessageThatEveryViewHears) {
  // What is tested: A running window with the views "taker" and "after";
  // msg_colors_updated is sent, which every view hears, and "taker" takes
  // the window's current message as it hears it and destroys it.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); "after" hears the message too.
  // Why it matters: The window handed the same message to one view after
  // the other and then to its own message_received(); a view that took it
  // left the rest with a destroyed message.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  owned->add_child(std::make_unique<TakesTheMessage>("taker", record));
  owned->add_child(std::make_unique<NotesColors>("after", record));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(window.send_message(msg_colors_updated).has_value());
  (void)ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"taker colors", "after colors"}));
}

TEST(WindowHookTest, AHookMayTakeTheMessageOfAScriptingRequest) {
  // What is tested: A running window of 200 × 100 whose frame_resized()
  // takes the current message and destroys it; the scripting request to
  // set its "Frame" to 300 × 150 is sent.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); the window has the new size.
  // Why it matters: The window answered a scripting request through the
  // request's message after the setter ran, whose hooks may take that
  // message; the answer is then the business of whoever took it.
  //
  // Given
  auto owned = std::make_unique<TakesWhenResized>(gfx::Rect{0, 0, 200, 100});
  const Messenger window = *Looper::run(std::move(owned));
  Message set_frame(msg_set_property);
  (void)set_frame.add_specifier("Frame");
  (void)set_frame.add_rect("data", {0, 0, 300, 150});

  // When
  ASSERT_TRUE(window.send_message(set_frame).has_value());
  const Message state = ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(state.get_rect("bounds", {}), (gfx::Rect{0, 0, 300, 150}));
}

}  // namespace
