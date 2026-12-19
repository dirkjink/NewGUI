/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag & drop inside the application: View::drag_message() as in
// Haiku, between views of a window and between windows.

#include "support/bytes.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_dragged = 0x64726167;  // 'drag'
constexpr std::uint32_t msg_ack = 0x61636b21;      // 'ack!'

// What the views of the test saw, from their windows' threads.
struct Seen {
  std::mutex lock;
  std::vector<std::string> moves;  // "<view> <transit> <what>"
  std::string dropped_on;
  std::string text;
  bool was_dropped = false;
  bool dropped_filter_applies = false;
  bool programmed_filter_applies = true;
  gfx::Point drop_point{};
  gfx::Point drop_offset{};
  int popups_while_dragging = 0;
  std::atomic<int> acks = 0;
};

const char* transit_name(MouseTransit transit) {
  switch (transit) {
    case MouseTransit::entered:
      return "entered";
    case MouseTransit::inside:
      return "inside";
    case MouseTransit::exited:
      return "exited";
    default:
      return "outside";
  }
}

// A view of 100 × 60 that starts a drag of msg_dragged ("text": its name) of
// its top left 20 × 20 when pressed, and hears the replies.
class SourceView : public View {
 public:
  SourceView(gfx::Rect frame, const std::string& name, Seen& seen)
      : View(frame, name, follow_left_top, ViewFlag::will_draw), seen_(seen) {
    set_view_color(gfx::Color{0.2F, 0.4F, 0.8F, 1});
  }

  void mouse_down(gfx::Point /* where*/) override {
    Message message(msg_dragged);
    (void)message.add_string("text", name());
    drag_message(message, gfx::Rect{0, 0, 20, 20});
    const std::scoped_lock lock(seen_.lock);
    seen_.popups_while_dragging = window()->count_popups();
  }

  void message_received(Message* message) override {
    if (message->what == msg_ack) {
      seen_.acks++;
      return;
    }
    View::message_received(message);
  }

 private:
  Seen& seen_;
};

// A view that notes the drag passing and takes the drop, answering it.
class TargetView : public View {
 public:
  TargetView(gfx::Rect frame, const std::string& name, Seen& seen)
      : View(frame, name, follow_left_top, ViewFlag::will_draw), seen_(seen) {}

  void mouse_moved(gfx::Point /* where*/, MouseTransit transit,
                   const Message* dragged) override {
    if (dragged == nullptr) {
      return;
    }
    const std::scoped_lock lock(seen_.lock);
    seen_.moves.push_back(std::string(name()) + " " + transit_name(transit) +
                          " " +
                          (dragged->what == msg_dragged ? "drag" : "other"));
  }

  void message_received(Message* message) override {
    if (message->what != msg_dragged) {
      View::message_received(message);
      return;
    }
    {
      const std::scoped_lock lock(seen_.lock);
      seen_.dropped_on = name();
      seen_.text = message->get_string("text", "");
      seen_.was_dropped = message->was_dropped();
      seen_.dropped_filter_applies =
          MessageFilter(MessageDelivery::dropped, MessageSource::any)
              .applies(*message);
      seen_.programmed_filter_applies =
          MessageFilter(MessageDelivery::programmed, MessageSource::any)
              .applies(*message);
      seen_.drop_point = message->drop_point(&seen_.drop_offset);
    }
    (void)message->send_reply(msg_ack);
  }

 private:
  Seen& seen_;
};

// A window titled \a title at \a frame on the pixel backend.
std::unique_ptr<Window> make_window(gfx::Rect frame, const char* title) {
  auto window = std::make_unique<Window>(frame, title, WindowLook::titled);
  (void)window->use_backend(std::make_unique<PixelBackend>());
  return window;
}

TEST(DragTest, AViewDragsAMessageToAnotherView) {
  // What is tested: A window at (100, 100) with a source view at (10, 10)
  // and a target view at (150, 10); the mouse pressed at (15, 18) in the
  // source (which starts a drag of its top left 20 × 20 with drag_message())
  // and dragged to (170, 30), released there.
  // Success criteria: While it is dragged the window has a popup (the
  // image). The target gets mouse_moved() with the message, entering and
  // inside, then exited; the drop goes to the target with its "text",
  // was_dropped(), drop_point() on the screen (270, 130) and the offset
  // (15, 18) of the mouse in the image; a message filter for dropped
  // delivery applies to it, one for programmed delivery does not; its
  // reply reaches the source view; the image is gone afterwards.
  // Why it matters: Haiku's programs move data between views by dragging
  // a message (View::drag_message()): lists, file panels, color wells.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-test");
  Driver driver(app);
  Seen seen;
  auto owned = make_window({100, 100, 400, 250}, "Drag");
  owned->add_child(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  owned->add_child(std::make_unique<TargetView>(gfx::Rect{150, 10, 250, 70},
                                                "target", seen));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("Drag"), {25, 28}, {170, 30}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t popups_after = -1;
  (void)driver.window("Drag").find("source").run(
      [&](View& view) { popups_after = view.window()->count_popups(); });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(seen.popups_while_dragging, 1);
  EXPECT_EQ(popups_after, 0);
  ASSERT_FALSE(seen.moves.empty());
  EXPECT_EQ(seen.moves.front(), "target entered drag");
  EXPECT_EQ(seen.moves.back(), "target exited drag");
  EXPECT_EQ(seen.dropped_on, "target");
  EXPECT_EQ(seen.text, "source");
  EXPECT_TRUE(seen.was_dropped);
  EXPECT_TRUE(seen.dropped_filter_applies);
  EXPECT_FALSE(seen.programmed_filter_applies);
  EXPECT_EQ(seen.drop_point, (gfx::Point{270, 130}));
  EXPECT_EQ(seen.drop_offset, (gfx::Point{15, 18}));
  EXPECT_EQ(seen.acks, 1);
}

TEST(DragTest, AFilterOfTheTargetSeesAndSkipsTheDrop) {
  // What is tested: The drag of AViewDragsAMessageToAnotherView, with a
  // filter for dropped messages on the target view that skips them.
  // Success criteria: The filter sees the drop once, as msg_dragged; the
  // target's message_received() does not get it, and the source gets no
  // acknowledgment.
  // Why it matters: The window gave drops straight to the view under the
  // mouse, past its filters, so a view could not refuse or redirect a
  // drop with a MessageFilter, as Haiku's programs do.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-filter-test");
  Driver driver(app);
  Seen seen;
  std::atomic<int> filtered = 0;
  std::atomic<std::uint32_t> filtered_what = 0;
  auto owned = make_window({100, 100, 400, 250}, "Drag");
  owned->add_child(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  View* target = owned->add_child(std::make_unique<TargetView>(
      gfx::Rect{150, 10, 250, 70}, "target", seen));
  target->add_filter(std::make_unique<MessageFilter>(
      MessageDelivery::dropped, MessageSource::any, std::nullopt,
      [&](Message* message, Handler**, MessageFilter*) {
        filtered++;
        filtered_what = message->what;
        return FilterResult::skip;
      }));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("Drag"), {25, 28}, {170, 30}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(filtered, 1);
  EXPECT_EQ(filtered_what, msg_dragged);
  EXPECT_EQ(seen.dropped_on, "");
  EXPECT_EQ(seen.acks, 0);
}

TEST(DragTest, AReleaseOverTheDragImageDrops) {
  // What is tested: The drag of AViewDragsAMessageToAnotherView, pressed
  // in the source and moved over the target; the release then reaches
  // the popup of the drag image instead of the window.
  // Success criteria: The drop goes to the target and the image closes;
  // nothing uses the closed popup.
  // Why it matters: Open question Q18 of the defect analysis of 2026-11-30: the
  // image lies under the mouse, and a platform may give it the release ("the
  // mouse may reach it anyway"). The release ended the drag, which
  // closed the image's popup, and the window then looked for the view
  // under the mouse in that popup's freed views.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-image-release-test");
  Driver driver(app);
  Seen seen;
  auto owned = make_window({100, 100, 400, 250}, "Drag");
  owned->add_child(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  owned->add_child(std::make_unique<TargetView>(gfx::Rect{150, 10, 250, 70},
                                                "target", seen));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* main = driver.window("Drag").platform_window();
  const auto mouse = [](std::uint32_t what, gfx::Point where,
                        std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers", 0);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    return message;
  };
  ASSERT_TRUE(main->send(mouse(msg_mouse_down, {25, 28}, 1)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(main->send(mouse(msg_mouse_moved, {170, 30}, 1)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* image = nullptr;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() && candidate->parent() == main) {
      image = candidate;
    }
  }
  ASSERT_NE(image, nullptr);

  // When: released over the image, at the mouse's place in it (the
  // offset of the press in the dragged rectangle)
  ASSERT_TRUE(image->send(mouse(msg_mouse_up, {15, 18}, 0)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t popups_after = -1;
  (void)driver.window("Drag").find("source").run(
      [&](View& view) { popups_after = view.window()->count_popups(); });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(seen.dropped_on, "target");
  EXPECT_EQ(popups_after, 0);
}

// A view that closes its window with quit() when a drag is dropped on it or,
// if \a on_exit, when a drag leaves it.
class QuittingTargetView : public View {
 public:
  QuittingTargetView(gfx::Rect frame, bool on_exit, std::atomic<int>& quits)
      : View(frame, "quitter", follow_left_top, ViewFlag::will_draw),
        on_exit_(on_exit),
        quits_(quits) {}

  void mouse_moved(gfx::Point /* where*/, MouseTransit transit,
                   const Message* dragged) override {
    if (on_exit_ && dragged != nullptr && transit == MouseTransit::exited) {
      quits_++;
      window()->quit();
    }
  }

  void message_received(Message* message) override {
    if (message->what != msg_dragged) {
      View::message_received(message);
      return;
    }
    if (!on_exit_) {
      quits_++;
      window()->quit();
    }
  }

 private:
  bool on_exit_;
  std::atomic<int>& quits_;
};

TEST(DragTest, AWindowMayQuitWhileItsDragEnds) {
  // What is tested: A window at (100, 100) with a source view and a view at
  // (150, 10) that calls quit() on its window: once when a drag is dropped
  // on it, once (a second window) when a drag leaves it out of the window.
  // The source is pressed, the mouse moved over the target, then released
  // there, or moved out of the window.
  // Success criteria: The target quits its window once; the window ends
  // within 5 s, without a crash.
  // Why it matters: Finding 1 of the defect analysis of 2026-12-06: quit()
  // ends the drag (#249), and the window went on to use the ended drag
  // after delivering the drop or the exit to its own views (a null
  // dereference); a "drop the file here, then close" dialog crashed.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-quit-test");
  Driver driver(app);
  const auto mouse = [](std::uint32_t what, gfx::Point where,
                        std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers", 0);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    return message;
  };
  std::vector<int> quits;
  std::vector<bool> ended;
  for (const bool on_exit : {false, true}) {
    Seen seen;
    std::atomic<int> quit_count = 0;
    auto owned = make_window({100, 100, 400, 250}, "Quit");
    owned->add_child(std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70},
                                                  "source", seen));
    owned->add_child(std::make_unique<QuittingTargetView>(
        gfx::Rect{150, 10, 250, 70}, on_exit, quit_count));
    owned->show();
    const Messenger window = *Looper::run(std::move(owned));
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    HeadlessWindow* platform_window = driver.window("Quit").platform_window();
    ASSERT_NE(platform_window, nullptr);

    // When: the last event quits the window; nothing is sent after it
    ASSERT_TRUE(
        platform_window->send(mouse(msg_mouse_down, {25, 28}, 1)).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    ASSERT_TRUE(platform_window->send(mouse(msg_mouse_moved, {170, 30}, 1))
                    .has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    if (on_exit) {
      ASSERT_TRUE(platform_window->send(mouse(msg_mouse_moved, {350, 30}, 1))
                      .has_value());
    } else {
      ASSERT_TRUE(
          platform_window->send(mouse(msg_mouse_up, {170, 30}, 0)).has_value());
    }
    ended.push_back(window.wait_for_looper_quit(5s).has_value());
    quits.push_back(quit_count);
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(quits, (std::vector<int>{1, 1}));
  EXPECT_EQ(ended, (std::vector<bool>{true, true}));
}

TEST(DragTest, ADragCrossesIntoAnotherWindow) {
  // What is tested: Two windows of the application side by side, the
  // source window at (100, 100) and the target window at (450, 100) with a
  // target view at (20, 20); a drag from the source view to the screen
  // point (490, 150), which lies in the target window (the source window
  // gets all the mouse events, as with a button held down); then a second
  // drag released outside every window.
  // Success criteria: The target view in the other window gets the
  // mouse_moved() of the drag and the drop with "text" and the drop point
  // (490, 150); the reply reaches the source; the drag released outside
  // is dropped nowhere and gets no reply.
  // Why it matters: Each window runs on its own thread; a drag must still
  // go from one of the application's windows to another, as in Haiku.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-windows-test");
  Driver driver(app);
  Seen seen;
  auto first = make_window({100, 100, 400, 250}, "From");
  first->add_child(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  first->show();
  auto second = make_window({450, 100, 650, 250}, "To");
  second->add_child(
      std::make_unique<TargetView>(gfx::Rect{20, 20, 120, 100}, "far", seen));
  second->show();
  const Messenger from = *Looper::run(std::move(first));
  const Messenger to = *Looper::run(std::move(second));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("From"), {20, 20}, {390, 50}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::string dropped_on;
  gfx::Point drop_point{};
  std::vector<std::string> moves;
  {
    const std::scoped_lock lock(seen.lock);
    dropped_on = seen.dropped_on;
    drop_point = seen.drop_point;
    moves = seen.moves;
    seen.dropped_on.clear();
  }
  const int acks_after_first = seen.acks;
  ASSERT_TRUE(
      driver.drag(driver.window("From"), {20, 20}, {320, 400}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  for (const Messenger& window : {from, to}) {
    ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
    ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(dropped_on, "far");
  EXPECT_EQ(drop_point, (gfx::Point{490, 150}));
  ASSERT_FALSE(moves.empty());
  EXPECT_EQ(moves.front(), "far entered drag");
  EXPECT_EQ(acks_after_first, 1);
  EXPECT_TRUE(seen.dropped_on.empty());
  EXPECT_EQ(seen.acks, 1);
}

// A view that starts a drag of msg_dragged with "text/plain" ("hello", MIME)
// and, if \a withFile, "paths" ("/tmp/a b.txt") when pressed.
class MimeSourceView : public View {
 public:
  MimeSourceView(gfx::Rect frame, const std::atomic<bool>& with_data)
      : View(frame, "mime source", follow_left_top, ViewFlag::will_draw),
        with_data_(with_data) {}

  void mouse_down(gfx::Point /* where*/) override {
    Message message(msg_dragged);
    if (with_data_) {
      const std::string_view hello = "hello";
      (void)message.add_data("text/plain", TypeCode::mime,
                             std::as_bytes(std::span(hello)));
      (void)message.add_string("paths", "/tmp/a b.txt");
    }
    drag_message(message, gfx::Rect{0, 0, 10, 10});
  }

 private:
  const std::atomic<bool>& with_data_;
};

std::string text_event(const std::vector<std::byte>& bytes) {
  return {ngui::test::byte_pointer<char>(bytes.data()), bytes.size()};
}

TEST(DragTest, ADragLeavesForOtherApplications) {
  // What is tested: On a platform whose drags go on to other applications
  // (the headless one with Options::system_drag), a drag of a message with
  // a "text/plain" field (MIME) and "paths" dragged out of the window,
  // over no window of the application; then one without such data.
  // Success criteria: The first drag goes to the system once, with
  // text/plain "hello" and the path as a text/uri-list
  // ("file:///tmp/a%20b.txt"), and the drag in the application ends (its
  // image is gone). The second stays in the application: nothing more
  // goes to the system.
  // Why it matters: Data dragged out of a window must reach other
  // programs; what other programs cannot read stays home.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drag-out-test");
  ASSERT_TRUE(
      app.use_platform(std::make_unique<HeadlessPlatform>(
                           HeadlessPlatform::Options{.system_drag = true}))
          .has_value());
  Driver driver(app);
  // read by the window's thread
  std::atomic<bool> with_data = true;
  auto owned = make_window({100, 100, 300, 200}, "Out");
  owned->add_child(
      std::make_unique<MimeSourceView>(gfx::Rect{10, 10, 60, 60}, with_data));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef ref = driver.window("Out");

  // When
  ASSERT_TRUE(driver.drag(ref, {20, 20}, {500, 500}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<std::vector<extension::DragItem>> first =
      ref.platform_window()->system_drags();
  std::int32_t popups = -1;
  (void)ref.find("mime source").run([&](View& view) {
    popups = view.window()->count_popups();
  });
  with_data = false;
  ASSERT_TRUE(driver.drag(ref, {20, 20}, {500, 500}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::size_t drags = ref.platform_window()->system_drags().size();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(first.size(), 1U);
  ASSERT_EQ(first[0].size(), 2U);
  EXPECT_EQ(first[0][0].type, "text/plain");
  EXPECT_EQ(text_event(first[0][0].data), "hello");
  EXPECT_EQ(first[0][1].type, "text/uri-list");
  EXPECT_EQ(text_event(first[0][1].data), "file:///tmp/a%20b.txt\r\n");
  EXPECT_EQ(popups, 0);
  EXPECT_EQ(drags, 1U);
}

// A view that keeps the last msg_simple_data or msg_mime_data dropped on it.
class DropView : public View {
 public:
  DropView(gfx::Rect frame, Message& dropped)
      : View(frame, "drop", follow_left_top, ViewFlag::will_draw),
        dropped_(dropped) {}

  void message_received(Message* message) override {
    if (message->what == msg_simple_data || message->what == msg_mime_data) {
      dropped_ = *message;
      return;
    }
    View::message_received(message);
  }

 private:
  Message& dropped_;
};

TEST(DragTest, DataFromOtherApplicationsIsDropped) {
  // What is tested: Drops from another application with all their data
  // at once (drop_data): a PNG and two files as a text/uri-list (a Windows
  // path with a space, a Unix path), then a PNG alone; over a view, as
  // the platform reports them.
  // Success criteria: The first drop reaches the view as msg_simple_data with
  // the decoded paths "C:/x y.txt" (under Windows; elsewhere "/C:/x y.txt",
  // a directory "C:" in the root) and "/home/u/z" and the image/png
  // field; the second as msg_mime_data with the image/png bytes; both
  // was_dropped().
  // Why it matters: Other programs drag images, links and files; a view
  // must get them by their MIME types, files as paths as
  // before.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-drop-data-test");
  Driver driver(app);
  Message with_files;
  Message image_only;
  Message dropped;
  auto owned = make_window({100, 100, 300, 200}, "In");
  owned->add_child(
      std::make_unique<DropView>(gfx::Rect{0, 0, 200, 100}, dropped));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* platform = driver.window("In").platform_window();
  const std::array<std::byte, 4> png = {std::byte{0x89}, std::byte{'P'},
                                        std::byte{'N'}, std::byte{'G'}};
  const std::string_view uris = "file:///C:/x%20y.txt\r\nfile:///home/u/z\r\n";
  const auto drop = [&](bool files) {
    Message position(msg_drop_position);
    (void)position.add_point("where", {50, 50});
    Message data(extension::drop_data);
    (void)data.add_point("where", {50, 50});
    (void)data.add_data("image/png", TypeCode::mime, png);
    if (files) {
      (void)data.add_data("text/uri-list", TypeCode::mime,
                          std::as_bytes(std::span(uris)));
    }
    Message complete(msg_drop_complete);
    (void)complete.add_point("where", {50, 50});
    for (const Message* event : {&position, &data, &complete}) {
      ASSERT_TRUE(platform->send(*event).has_value());
    }
    ASSERT_TRUE(platform->send(Message(msg_drop_begin)).has_value());
  };

  // When
  ASSERT_TRUE(platform->send(Message(msg_drop_begin)).has_value());
  drop(true);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)driver.window("In").find("drop").run(
      [&](View&) { with_files = dropped; });
  drop(false);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)driver.window("In").find("drop").run(
      [&](View&) { image_only = dropped; });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(with_files.what, msg_simple_data);
  EXPECT_TRUE(with_files.was_dropped());
#ifdef _WIN32
  EXPECT_EQ(with_files.get_string("paths", ""), "C:/x y.txt");
#else
  EXPECT_EQ(with_files.get_string("paths", ""), "/C:/x y.txt");
#endif
  EXPECT_EQ(with_files.find_string("paths", 1).value_or(""), "/home/u/z");
  EXPECT_TRUE(with_files.has_data("image/png", TypeCode::mime));
  EXPECT_EQ(image_only.what, msg_mime_data);
  EXPECT_TRUE(image_only.was_dropped());
  const auto image = image_only.find_data("image/png", TypeCode::mime);
  ASSERT_TRUE(image.has_value());
  EXPECT_EQ(image->size(), 4U);
  EXPECT_FALSE(image_only.has_data("paths"));
}

// A window "Texts" with the text views "a" ("one two three") at (10, 10)
// and "b" ("xyz") at (10, 60), each 200 × 30; their text begins 3 pixels
// right and 1 down (the fixed text system: 7 pixels a byte).
std::unique_ptr<Window> make_text_window() {
  auto window = make_window({100, 100, 400, 250}, "Texts");
  for (const auto& [name, top, content] :
       {std::tuple{"a", 10.0F, "one two three"},
        std::tuple{"b", 60.0F, "xyz"}}) {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{10, top, 210, top + 30}, name, gfx::Rect{0, 0, 200, 30});
    view->set_text(content);
    (void)window->add_child(std::move(view));
  }
  return window;
}

// The window point of byte \a offset of a text view at \a top.
gfx::Point in_text(std::int32_t offset, float top) {
  return {13 + (7.0F * static_cast<float>(offset)) + 2, top + 1 + 6};
}

TEST(DragTest, SelectedTextIsDraggedAndDropped) {
  // What is tested: In "one two three" with "two" selected: the selection
  // dragged behind "three" in the same view; undone; dragged into its own
  // selection; dragged into the second text view ("xyz"), behind "xyz";
  // then a press in the selection released without moving.
  // Success criteria: Within the view the text moves: "one  threetwo",
  // "two" selected at its new place; undo restores "one two three" with
  // "two" selected. Dropped into its own selection nothing changes. Into
  // the other view it is copied: "xyztwo" there, "one two three" stays.
  // A press without a move places the caret where it was pressed.
  // Why it matters: Haiku's text views drag their selection; moving text
  // within a view and copying it to another is everyday editing.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-text-drag-test");
  Driver driver(app);
  auto owned = make_text_window();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Texts");
  const auto state = [&ref](const char* name) {
    std::string content;
    std::int32_t start = -1;
    std::int32_t end = -1;
    (void)ref.find(name).run([&](View& view) {
      auto& text_view = dynamic_cast<widgets::TextView&>(view);
      content = text_view.text();
      text_view.get_selection(&start, &end);
    });
    return std::tuple{content, start, end};
  };
  // each press after the click time, so that none is a double click
  const auto select = [&ref, &driver](std::int32_t start, std::int32_t end) {
    ASSERT_TRUE(driver.advance(1s).has_value());
    (void)ref.find("a").run([&](View& view) {
      view.make_focus();
      dynamic_cast<widgets::TextView&>(view).select(start, end);
    });
  };

  // When
  select(4, 7);
  ASSERT_TRUE(driver.drag(ref, in_text(5, 10), in_text(14, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto moved = state("a");
  (void)ref.find("a").run([](View& view) {
    dynamic_cast<widgets::TextView&>(view).undo(&Clipboard::system());
  });
  const auto undone = state("a");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, in_text(5, 10), in_text(6, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto onto_itself = state("a");
  select(4, 7);
  ASSERT_TRUE(driver.drag(ref, in_text(5, 10), in_text(4, 60)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto source = state("a");
  const auto target = state("b");
  select(4, 7);
  ASSERT_TRUE(driver.click_at(ref, in_text(5, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto clicked = state("a");
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(moved, (std::tuple{std::string("one  threetwo"), 10, 13}));
  EXPECT_EQ(undone, (std::tuple{std::string("one two three"), 4, 7}));
  EXPECT_EQ(std::get<0>(onto_itself), "one two three");
  EXPECT_EQ(std::get<0>(source), "one two three");
  EXPECT_EQ(std::get<0>(target), "xyztwo");
  EXPECT_EQ(clicked, (std::tuple{std::string("one two three"), 5, 5}));
}

TEST(DragTest, FilteredTextMovesWhereItWasDropped) {
  // What is tested: In "one two three four" where 'w' is disallowed,
  // "two" selected and dragged behind "three" (offset 13); undone.
  // Success criteria: The selection is moved without its 'w': "to" stands
  // right behind "three" ("one  threeto four"); undo brings back
  // "one two three four".
  // Why it matters: The drop place was moved back by the length of the
  // text dropped, not by that of the selection taken out, so filtered
  // text landed too far right, inside a word (as in Haiku).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-text-drag-filter-test");
  Driver driver(app);
  auto owned = make_text_window();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Texts");
  const auto content = [&ref] {
    std::string result;
    (void)ref.find("a").run([&](View& view) {
      result = dynamic_cast<widgets::TextView&>(view).text();
    });
    return result;
  };
  ASSERT_TRUE(driver.advance(1s).has_value());
  (void)ref.find("a").run([](View& view) {
    auto& text_view = dynamic_cast<widgets::TextView&>(view);
    text_view.set_text("one two three four");
    text_view.disallow_char('w');
    view.make_focus();
    text_view.select(4, 7);
  });

  // When
  ASSERT_TRUE(driver.drag(ref, in_text(5, 10), in_text(13, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string moved = content();
  (void)ref.find("a").run([](View& view) {
    dynamic_cast<widgets::TextView&>(view).undo(&Clipboard::system());
  });
  const std::string undone = content();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(moved, "one  threeto four");
  EXPECT_EQ(undone, "one two three four");
}

TEST(DragTest, SelectedTextLeavesForOtherApplications) {
  // What is tested: On a platform whose drags go on to other applications,
  // "two" of "one two three" selected and dragged out of the window.
  // Success criteria: The system gets one drag with the text as
  // "text/plain" ("two") and its runs as
  // "application/x-vnd.Be-text_run_array"; the text view keeps its text.
  // Why it matters: Text dragged out of a text view must reach other
  // programs, as text in their editors.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-text-drag-out-test");
  ASSERT_TRUE(
      app.use_platform(std::make_unique<HeadlessPlatform>(
                           HeadlessPlatform::Options{.system_drag = true}))
          .has_value());
  Driver driver(app);
  auto owned = make_text_window();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef ref = driver.window("Texts");
  (void)ref.find("a").run([](View& view) {
    view.make_focus();
    dynamic_cast<widgets::TextView&>(view).select(4, 7);
  });

  // When
  ASSERT_TRUE(driver.drag(ref, in_text(5, 10), {600, 600}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<std::vector<extension::DragItem>> drags =
      ref.platform_window()->system_drags();
  std::string content;
  (void)ref.find("a").run([&](View& view) {
    content = dynamic_cast<widgets::TextView&>(view).text();
  });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(drags.size(), 1U);
  std::vector<std::string> types;
  std::string plain;
  for (const extension::DragItem& item : drags[0]) {
    types.push_back(item.type);
    if (item.type == "text/plain") {
      plain = text_event(item.data);
    }
  }
  EXPECT_EQ(plain, "two");
  EXPECT_NE(std::ranges::find(types, "application/x-vnd.Be-text_run_array"),
            types.end());
  EXPECT_EQ(content, "one two three");
}

// A list that drags its items ("index" in a msg_dragged message) and, when
// one of its own drags is dropped on it, moves that item there; it counts
// how often initiate_drag() was asked.
class ReorderList : public widgets::ListView {
 public:
  ReorderList(gfx::Rect frame, std::string_view name, bool drags)
      : widgets::ListView(frame, name), drags_(drags) {
    for (const char* label : {"A", "B", "C", "D"}) {
      (void)add_item(std::make_unique<widgets::StringItem>(label));
    }
  }

  bool initiate_drag(gfx::Point /* where*/, std::int32_t index,
                     bool /* was_selected*/) override {
    asked_++;
    if (!drags_) {
      return false;
    }
    Message message(msg_dragged);
    (void)message.add_int32("index", index);
    drag_message(message, item_frame(index));
    return true;
  }

  void message_received(Message* message) override {
    if (message->was_dropped() && message->what == msg_dragged) {
      const std::int32_t from = message->get_int32("index", -1);
      const std::int32_t to =
          index_of(convert_from_screen(message->drop_point()));
      if (from >= 0 && to >= 0) {
        (void)move_item(from, to);
      }
      return;
    }
    widgets::ListView::message_received(message);
  }

  [[nodiscard]] std::int32_t asked() const { return asked_; }

 private:
  bool drags_;
  std::int32_t asked_ = 0;
};

// The labels of \a list in order, its selection and how often it was
// asked to drag, read on its window's thread.
struct ListState {
  std::string labels;
  std::int32_t selected = -2;
  std::int32_t asked = -1;
};

ListState state_of(WindowRef& window, const char* name) {
  ListState state;
  (void)window.find(name).run([&state](View& view) {
    auto& list = dynamic_cast<ReorderList&>(view);
    for (std::int32_t i = 0; i < list.count_items(); i++) {
      state.labels +=
          dynamic_cast<widgets::StringItem*>(list.item_at(i))->text();
    }
    state.selected = list.current_selection();
    state.asked = list.asked();
  });
  return state;
}

TEST(DragTest, ListsDragTheirItemsWhenTheyChooseTo) {
  // What is tested: Two lists "A", "B", "C", "D" in a running window: one
  // whose
  // initiate_drag() drags the item and moves it where it is dropped, one
  // that keeps Haiku's default. In each, B pressed and dragged down onto
  // D; in the first, then a press on A moved 3 pixels.
  // Success criteria: The dragging list is asked once with index 1, the
  // drop moves B behind D ("ACDB") and the selection stays at B's old
  // index (a drag leaves the selection as it was). The default list is
  // asked too, drags nothing, and the selection follows the mouse to D
  // (Haiku's tracking). 3 pixels are too few to ask again.
  // Why it matters: Haiku's BListView::InitiateDrag() is how applications
  // drag list items (reordering, dragging files out of a list).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-list-drag-test");
  Driver driver(app);
  auto owned = make_window({100, 100, 400, 250}, "Lists");
  (void)owned->add_child(std::make_unique<ReorderList>(
      gfx::Rect{10, 10, 110, 110}, "drags", true));
  (void)owned->add_child(std::make_unique<ReorderList>(
      gfx::Rect{150, 10, 250, 110}, "default", false));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Lists");
  // the middle of item i of a list whose left top is at \a x, 10 (its
  // frame read from the list)
  const auto item = [&ref](float x, int i) {
    gfx::Rect frame{};
    (void)ref.find("drags").run([&frame, i](View& view) {
      frame = dynamic_cast<widgets::ListView&>(view).item_frame(i);
    });
    return gfx::Point{x + 20, 10 + ((frame.y0 + frame.y1) / 2)};
  };

  // When
  ASSERT_TRUE(driver.drag(ref, item(10, 1), item(10, 3)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState dragged = state_of(ref, "drags");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, item(150, 1), item(150, 3)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState followed = state_of(ref, "default");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, item(10, 0), {item(10, 0).x + 3, item(10, 0).y})
                  .has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState near = state_of(ref, "drags");
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(dragged.labels, "ACDB");
  EXPECT_EQ(dragged.asked, 1);
  EXPECT_EQ(dragged.selected, 1);
  EXPECT_EQ(followed.labels, "ABCD");
  EXPECT_EQ(followed.asked, 1);
  EXPECT_EQ(followed.selected, 3);
  EXPECT_EQ(near.asked, 1);
}

}  // namespace
