/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag & drop inside the application (module P4): BView::DragMessage() as in
// Haiku, between views of a window and between windows.

#include <libngui/view.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/looper.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kDragged = 0x64726167;  // 'drag'
constexpr std::uint32_t kAck = 0x61636b21;      // 'ack!'

// What the views of the test saw, from their windows' threads.
struct Seen {
  std::mutex lock;
  std::vector<std::string> moves;  // "<view> <transit> <what>"
  std::string droppedOn;
  std::string text;
  bool wasDropped = false;
  bool droppedFilterApplies = false;
  bool programmedFilterApplies = true;
  gfx::Point dropPoint;
  gfx::Point dropOffset;
  int popupsWhileDragging = 0;
  std::atomic<int> acks = 0;
};

const char* TransitName(BMouseTransit transit) {
  switch (transit) {
    case BMouseTransit::Entered:
      return "entered";
    case BMouseTransit::Inside:
      return "inside";
    case BMouseTransit::Exited:
      return "exited";
    default:
      return "outside";
  }
}

// A view of 100 × 60 that starts a drag of kDragged ("text": its name) of
// its top left 20 × 20 when pressed, and hears the replies.
class SourceView : public BView {
 public:
  SourceView(gfx::Rect frame, const std::string& name, Seen& seen)
      : BView(frame, name, kFollowLeftTop, BViewFlag::WillDraw), fSeen(seen) {
    SetViewColor(gfx::Color{0.2f, 0.4f, 0.8f, 1});
  }

  void MouseDown(gfx::Point /* where*/) override {
    BMessage message(kDragged);
    (void)message.AddString("text", Name());
    DragMessage(message, gfx::Rect{0, 0, 20, 20});
    std::scoped_lock lock(fSeen.lock);
    fSeen.popupsWhileDragging = Window()->CountPopups();
  }

  void MessageReceived(BMessage* message) override {
    if (message->what == kAck) {
      fSeen.acks++;
      return;
    }
    BView::MessageReceived(message);
  }

 private:
  Seen& fSeen;
};

// A view that notes the drag passing and takes the drop, answering it.
class TargetView : public BView {
 public:
  TargetView(gfx::Rect frame, const std::string& name, Seen& seen)
      : BView(frame, name, kFollowLeftTop, BViewFlag::WillDraw), fSeen(seen) {}

  void MouseMoved(gfx::Point /* where*/, BMouseTransit transit,
                  const BMessage* dragMessage) override {
    if (dragMessage == nullptr) {
      return;
    }
    std::scoped_lock lock(fSeen.lock);
    fSeen.moves.push_back(std::string(Name()) + " " + TransitName(transit) +
                          " " +
                          (dragMessage->what == kDragged ? "drag" : "other"));
  }

  void MessageReceived(BMessage* message) override {
    if (message->what != kDragged) {
      BView::MessageReceived(message);
      return;
    }
    {
      std::scoped_lock lock(fSeen.lock);
      fSeen.droppedOn = Name();
      fSeen.text = message->GetString("text", "");
      fSeen.wasDropped = message->WasDropped();
      fSeen.droppedFilterApplies =
          BMessageFilter(BMessageDelivery::Dropped, BMessageSource::Any)
              .Applies(*message);
      fSeen.programmedFilterApplies =
          BMessageFilter(BMessageDelivery::Programmed, BMessageSource::Any)
              .Applies(*message);
      fSeen.dropPoint = message->DropPoint(&fSeen.dropOffset);
    }
    (void)message->SendReply(kAck);
  }

 private:
  Seen& fSeen;
};

// A window titled \a title at \a frame on the pixel backend.
std::unique_ptr<BWindow> MakeWindow(gfx::Rect frame, const char* title) {
  auto window = std::make_unique<BWindow>(frame, title, BWindowLook::Titled);
  (void)window->UseBackend(std::make_unique<PixelBackend>());
  return window;
}

TEST(DragTest, AViewDragsAMessageToAnotherView) {
  // What is tested: A window at (100, 100) with a source view at (10, 10)
  // and a target view at (150, 10); the mouse pressed at (15, 18) in the
  // source (which starts a drag of its top left 20 × 20 with DragMessage())
  // and dragged to (170, 30), released there.
  // Success criteria: While it is dragged the window has a popup (the
  // image). The target gets MouseMoved() with the message, entering and
  // inside, then exited; the drop goes to the target with its "text",
  // WasDropped(), DropPoint() on the screen (270, 130) and the offset
  // (15, 18) of the mouse in the image; a message filter for dropped
  // delivery applies to it, one for programmed delivery does not; its
  // reply reaches the source view; the image is gone afterwards.
  // Why it matters: Haiku's programs move data between views by dragging
  // a message (BView::DragMessage()): lists, file panels, color wells.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-test");
  Driver driver(app);
  Seen seen;
  auto owned = MakeWindow({100, 100, 400, 250}, "Drag");
  owned->AddChild(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  owned->AddChild(std::make_unique<TargetView>(gfx::Rect{150, 10, 250, 70},
                                               "target", seen));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("Drag"), {25, 28}, {170, 30}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t popupsAfter = -1;
  (void)driver.window("Drag").find("source").run(
      [&](BView& view) { popupsAfter = view.Window()->CountPopups(); });
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(seen.popupsWhileDragging, 1);
  EXPECT_EQ(popupsAfter, 0);
  ASSERT_FALSE(seen.moves.empty());
  EXPECT_EQ(seen.moves.front(), "target entered drag");
  EXPECT_EQ(seen.moves.back(), "target exited drag");
  EXPECT_EQ(seen.droppedOn, "target");
  EXPECT_EQ(seen.text, "source");
  EXPECT_TRUE(seen.wasDropped);
  EXPECT_TRUE(seen.droppedFilterApplies);
  EXPECT_FALSE(seen.programmedFilterApplies);
  EXPECT_EQ(seen.dropPoint, (gfx::Point{270, 130}));
  EXPECT_EQ(seen.dropOffset, (gfx::Point{15, 18}));
  EXPECT_EQ(seen.acks, 1);
}

TEST(DragTest, AFilterOfTheTargetSeesAndSkipsTheDrop) {
  // What is tested: The drag of AViewDragsAMessageToAnotherView, with a
  // filter for dropped messages on the target view that skips them.
  // Success criteria: The filter sees the drop once, as kDragged; the
  // target's MessageReceived() does not get it, and the source gets no
  // acknowledgment.
  // Why it matters: The window gave drops straight to the view under the
  // mouse, past its filters, so a view could not refuse or redirect a
  // drop with a BMessageFilter, as Haiku's programs do.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-filter-test");
  Driver driver(app);
  Seen seen;
  std::atomic<int> filtered = 0;
  std::atomic<std::uint32_t> filteredWhat = 0;
  auto owned = MakeWindow({100, 100, 400, 250}, "Drag");
  owned->AddChild(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  BView* target = owned->AddChild(std::make_unique<TargetView>(
      gfx::Rect{150, 10, 250, 70}, "target", seen));
  target->AddFilter(std::make_unique<BMessageFilter>(
      BMessageDelivery::Dropped, BMessageSource::Any, std::nullopt,
      [&](BMessage* message, BHandler**, BMessageFilter*) {
        filtered++;
        filteredWhat = message->what;
        return BFilterResult::Skip;
      }));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("Drag"), {25, 28}, {170, 30}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(filtered, 1);
  EXPECT_EQ(filteredWhat, kDragged);
  EXPECT_EQ(seen.droppedOn, "");
  EXPECT_EQ(seen.acks, 0);
}

TEST(DragTest, AReleaseOverTheDragImageDrops) {
  // What is tested: The drag of AViewDragsAMessageToAnotherView, pressed
  // in the source and moved over the target; the release then reaches
  // the popup of the drag image instead of the window.
  // Success criteria: The drop goes to the target and the image closes;
  // nothing uses the closed popup.
  // Why it matters: Open question Q18 of the defect analysis: the image
  // lies under the mouse, and a platform may give it the release ("the
  // mouse may reach it anyway"). The release ended the drag, which
  // closed the image's popup, and the window then looked for the view
  // under the mouse in that popup's freed views.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-image-release-test");
  Driver driver(app);
  Seen seen;
  auto owned = MakeWindow({100, 100, 400, 250}, "Drag");
  owned->AddChild(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  owned->AddChild(std::make_unique<TargetView>(gfx::Rect{150, 10, 250, 70},
                                               "target", seen));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* main = driver.window("Drag").platform_window();
  const auto mouse = [](std::uint32_t what, gfx::Point where,
                        std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    (void)message.AddInt32("modifiers", 0);
    if (what == kMouseDown) {
      (void)message.AddInt32("clicks", 1);
    }
    return message;
  };
  ASSERT_TRUE(main->send(mouse(kMouseDown, {25, 28}, 1)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(main->send(mouse(kMouseMoved, {170, 30}, 1)).has_value());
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
  ASSERT_TRUE(image->send(mouse(kMouseUp, {15, 18}, 0)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::int32_t popupsAfter = -1;
  (void)driver.window("Drag").find("source").run(
      [&](BView& view) { popupsAfter = view.Window()->CountPopups(); });
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(seen.droppedOn, "target");
  EXPECT_EQ(popupsAfter, 0);
}

// A view that closes its window with Quit() when a drag is dropped on it or,
// if \a onExit, when a drag leaves it.
class QuittingTargetView : public BView {
 public:
  QuittingTargetView(gfx::Rect frame, bool onExit, std::atomic<int>& quits)
      : BView(frame, "quitter", kFollowLeftTop, BViewFlag::WillDraw),
        fOnExit(onExit),
        fQuits(quits) {}

  void MouseMoved(gfx::Point /* where*/, BMouseTransit transit,
                  const BMessage* dragMessage) override {
    if (fOnExit && dragMessage != nullptr && transit == BMouseTransit::Exited) {
      fQuits++;
      Window()->Quit();
    }
  }

  void MessageReceived(BMessage* message) override {
    if (message->what != kDragged) {
      BView::MessageReceived(message);
      return;
    }
    if (!fOnExit) {
      fQuits++;
      Window()->Quit();
    }
  }

 private:
  bool fOnExit;
  std::atomic<int>& fQuits;
};

TEST(DragTest, AWindowMayQuitWhileItsDragEnds) {
  // What is tested: A window at (100, 100) with a source view and a view at
  // (150, 10) that calls Quit() on its window: once when a drag is dropped
  // on it, once (a second window) when a drag leaves it out of the window.
  // The source is pressed, the mouse moved over the target, then released
  // there, or moved out of the window.
  // Success criteria: The target quits its window once; the window ends
  // within 5 s, without a crash.
  // Why it matters: Finding 1 of the defect analysis of 2026-12-06: Quit()
  // ends the drag (#249), and the window went on to use the ended drag
  // after delivering the drop or the exit to its own views (a null
  // dereference); a "drop the file here, then close" dialog crashed.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-quit-test");
  Driver driver(app);
  const auto mouse = [](std::uint32_t what, gfx::Point where,
                        std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    (void)message.AddInt32("modifiers", 0);
    if (what == kMouseDown) {
      (void)message.AddInt32("clicks", 1);
    }
    return message;
  };
  std::vector<int> quits;
  std::vector<bool> ended;
  for (const bool onExit : {false, true}) {
    Seen seen;
    std::atomic<int> quitCount = 0;
    auto owned = MakeWindow({100, 100, 400, 250}, "Quit");
    owned->AddChild(std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70},
                                                 "source", seen));
    owned->AddChild(std::make_unique<QuittingTargetView>(
        gfx::Rect{150, 10, 250, 70}, onExit, quitCount));
    owned->Show();
    const BMessenger window = *BLooper::Run(std::move(owned));
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    HeadlessWindow* platformWindow = driver.window("Quit").platform_window();
    ASSERT_NE(platformWindow, nullptr);

    // When: the last event quits the window; nothing is sent after it
    ASSERT_TRUE(
        platformWindow->send(mouse(kMouseDown, {25, 28}, 1)).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    ASSERT_TRUE(
        platformWindow->send(mouse(kMouseMoved, {170, 30}, 1)).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
    if (onExit) {
      ASSERT_TRUE(
          platformWindow->send(mouse(kMouseMoved, {350, 30}, 1)).has_value());
    } else {
      ASSERT_TRUE(
          platformWindow->send(mouse(kMouseUp, {170, 30}, 0)).has_value());
    }
    ended.push_back(window.WaitForLooperQuit(5s).has_value());
    quits.push_back(quitCount);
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
  // MouseMoved() of the drag and the drop with "text" and the drop point
  // (490, 150); the reply reaches the source; the drag released outside
  // is dropped nowhere and gets no reply.
  // Why it matters: Each window runs on its own thread; a drag must still
  // go from one of the application's windows to another, as in Haiku.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-windows-test");
  Driver driver(app);
  Seen seen;
  auto first = MakeWindow({100, 100, 400, 250}, "From");
  first->AddChild(
      std::make_unique<SourceView>(gfx::Rect{10, 10, 110, 70}, "source", seen));
  first->Show();
  auto second = MakeWindow({450, 100, 650, 250}, "To");
  second->AddChild(
      std::make_unique<TargetView>(gfx::Rect{20, 20, 120, 100}, "far", seen));
  second->Show();
  const BMessenger from = *BLooper::Run(std::move(first));
  const BMessenger to = *BLooper::Run(std::move(second));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(
      driver.drag(driver.window("From"), {20, 20}, {390, 50}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::string droppedOn;
  gfx::Point dropPoint;
  std::vector<std::string> moves;
  {
    std::scoped_lock lock(seen.lock);
    droppedOn = seen.droppedOn;
    dropPoint = seen.dropPoint;
    moves = seen.moves;
    seen.droppedOn.clear();
  }
  const int acksAfterFirst = seen.acks;
  ASSERT_TRUE(
      driver.drag(driver.window("From"), {20, 20}, {320, 400}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  for (const BMessenger& window : {from, to}) {
    ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
    ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(droppedOn, "far");
  EXPECT_EQ(dropPoint, (gfx::Point{490, 150}));
  ASSERT_FALSE(moves.empty());
  EXPECT_EQ(moves.front(), "far entered drag");
  EXPECT_EQ(acksAfterFirst, 1);
  EXPECT_TRUE(seen.droppedOn.empty());
  EXPECT_EQ(seen.acks, 1);
}

// A view that starts a drag of kDragged with "text/plain" ("hello", MIME)
// and, if \a withFile, "paths" ("/tmp/a b.txt") when pressed.
class MimeSourceView : public BView {
 public:
  MimeSourceView(gfx::Rect frame, bool& withData)
      : BView(frame, "mime source", kFollowLeftTop, BViewFlag::WillDraw),
        fWithData(withData) {}

  void MouseDown(gfx::Point /* where*/) override {
    BMessage message(kDragged);
    if (fWithData) {
      const std::string_view hello = "hello";
      (void)message.AddData("text/plain", BTypeCode::Mime,
                            std::as_bytes(std::span(hello)));
      (void)message.AddString("paths", "/tmp/a b.txt");
    }
    DragMessage(message, gfx::Rect{0, 0, 10, 10});
  }

 private:
  bool& fWithData;
};

std::string Text(const std::vector<std::byte>& bytes) {
  return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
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
  // programs (module P4); what other programs cannot read stays home.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drag-out-test");
  ASSERT_TRUE(
      app.UsePlatform(std::make_unique<HeadlessPlatform>(
                          HeadlessPlatform::Options{.system_drag = true}))
          .has_value());
  Driver driver(app);
  bool withData = true;
  auto owned = MakeWindow({100, 100, 300, 200}, "Out");
  owned->AddChild(
      std::make_unique<MimeSourceView>(gfx::Rect{10, 10, 60, 60}, withData));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Out");

  // When
  ASSERT_TRUE(driver.drag(ref, {20, 20}, {500, 500}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<std::vector<extension::DragItem>> first =
      ref.platform_window()->system_drags();
  std::int32_t popups = -1;
  (void)ref.find("mime source").run([&](BView& view) {
    popups = view.Window()->CountPopups();
  });
  withData = false;
  ASSERT_TRUE(driver.drag(ref, {20, 20}, {500, 500}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::size_t drags = ref.platform_window()->system_drags().size();
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(first.size(), 1u);
  ASSERT_EQ(first[0].size(), 2u);
  EXPECT_EQ(first[0][0].type, "text/plain");
  EXPECT_EQ(Text(first[0][0].data), "hello");
  EXPECT_EQ(first[0][1].type, "text/uri-list");
  EXPECT_EQ(Text(first[0][1].data), "file:///tmp/a%20b.txt\r\n");
  EXPECT_EQ(popups, 0);
  EXPECT_EQ(drags, 1u);
}

// A view that keeps the last kSimpleData or kMimeData dropped on it.
class DropView : public BView {
 public:
  DropView(gfx::Rect frame, BMessage& dropped)
      : BView(frame, "drop", kFollowLeftTop, BViewFlag::WillDraw),
        fDropped(dropped) {}

  void MessageReceived(BMessage* message) override {
    if (message->what == kSimpleData || message->what == kMimeData) {
      fDropped = *message;
      return;
    }
    BView::MessageReceived(message);
  }

 private:
  BMessage& fDropped;
};

TEST(DragTest, DataFromOtherApplicationsIsDropped) {
  // What is tested: Drops from another application with all their data
  // at once (drop_data): a PNG and two files as a text/uri-list (a Windows
  // path with a space, a Unix path), then a PNG alone; over a view, as
  // the platform reports them.
  // Success criteria: The first drop reaches the view as kSimpleData with
  // the decoded paths "C:/x y.txt" and "/home/u/z" and the image/png
  // field; the second as kMimeData with the image/png bytes; both
  // WasDropped().
  // Why it matters: Other programs drag images, links and files; a view
  // must get them by their MIME types (module P4), files as paths as
  // before.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-drop-data-test");
  Driver driver(app);
  BMessage withFiles;
  BMessage imageOnly;
  BMessage dropped;
  auto owned = MakeWindow({100, 100, 300, 200}, "In");
  owned->AddChild(
      std::make_unique<DropView>(gfx::Rect{0, 0, 200, 100}, dropped));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* platform = driver.window("In").platform_window();
  const std::array<std::byte, 4> png = {std::byte{0x89}, std::byte{'P'},
                                        std::byte{'N'}, std::byte{'G'}};
  const std::string_view uris = "file:///C:/x%20y.txt\r\nfile:///home/u/z\r\n";
  const auto drop = [&](bool files) {
    BMessage position(kDropPosition);
    (void)position.AddPoint("where", {50, 50});
    BMessage data(extension::drop_data);
    (void)data.AddPoint("where", {50, 50});
    (void)data.AddData("image/png", BTypeCode::Mime, png);
    if (files) {
      (void)data.AddData("text/uri-list", BTypeCode::Mime,
                         std::as_bytes(std::span(uris)));
    }
    BMessage complete(kDropComplete);
    (void)complete.AddPoint("where", {50, 50});
    for (const BMessage* event : {&position, &data, &complete}) {
      ASSERT_TRUE(platform->send(*event).has_value());
    }
    ASSERT_TRUE(platform->send(BMessage(kDropBegin)).has_value());
  };

  // When
  ASSERT_TRUE(platform->send(BMessage(kDropBegin)).has_value());
  drop(true);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)driver.window("In").find("drop").run(
      [&](BView&) { withFiles = dropped; });
  drop(false);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)driver.window("In").find("drop").run(
      [&](BView&) { imageOnly = dropped; });
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(withFiles.what, kSimpleData);
  EXPECT_TRUE(withFiles.WasDropped());
  EXPECT_EQ(withFiles.GetString("paths", ""), "C:/x y.txt");
  EXPECT_EQ(withFiles.FindString("paths", 1).value_or(""), "/home/u/z");
  EXPECT_TRUE(withFiles.HasData("image/png", BTypeCode::Mime));
  EXPECT_EQ(imageOnly.what, kMimeData);
  EXPECT_TRUE(imageOnly.WasDropped());
  const auto image = imageOnly.FindData("image/png", BTypeCode::Mime);
  ASSERT_TRUE(image.has_value());
  EXPECT_EQ(image->size(), 4u);
  EXPECT_FALSE(imageOnly.HasData("paths"));
}

// A window "Texts" with the text views "a" ("one two three") at (10, 10)
// and "b" ("xyz") at (10, 60), each 200 × 30; their text begins 3 pixels
// right and 1 down (the fixed text system: 7 pixels a byte).
std::unique_ptr<BWindow> MakeTextWindow() {
  auto window = MakeWindow({100, 100, 400, 250}, "Texts");
  for (const auto& [name, top, content] :
       {std::tuple{"a", 10.0f, "one two three"},
        std::tuple{"b", 60.0f, "xyz"}}) {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{10, top, 210, top + 30}, name, gfx::Rect{0, 0, 200, 30});
    view->set_text(content);
    (void)window->AddChild(std::move(view));
  }
  return window;
}

// The window point of byte \a offset of a text view at \a top.
gfx::Point InText(std::int32_t offset, float top) {
  return {13 + 7.0f * static_cast<float>(offset) + 2, top + 1 + 6};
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
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-text-drag-test");
  Driver driver(app);
  auto owned = MakeTextWindow();
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Texts");
  const auto state = [&ref](const char* name) {
    std::string content;
    std::int32_t start = -1;
    std::int32_t end = -1;
    (void)ref.find(name).run([&](BView& view) {
      auto& textView = static_cast<widgets::TextView&>(view);
      content = textView.text();
      textView.get_selection(&start, &end);
    });
    return std::tuple{content, start, end};
  };
  // each press after the click time, so that none is a double click
  const auto select = [&ref, &driver](std::int32_t start, std::int32_t end) {
    ASSERT_TRUE(driver.advance(1s).has_value());
    (void)ref.find("a").run([&](BView& view) {
      view.MakeFocus();
      static_cast<widgets::TextView&>(view).select(start, end);
    });
  };

  // When
  select(4, 7);
  ASSERT_TRUE(driver.drag(ref, InText(5, 10), InText(14, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto moved = state("a");
  (void)ref.find("a").run([](BView& view) {
    static_cast<widgets::TextView&>(view).undo(&BClipboard::System());
  });
  const auto undone = state("a");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, InText(5, 10), InText(6, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto ontoItself = state("a");
  select(4, 7);
  ASSERT_TRUE(driver.drag(ref, InText(5, 10), InText(4, 60)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto source = state("a");
  const auto target = state("b");
  select(4, 7);
  ASSERT_TRUE(driver.click_at(ref, InText(5, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto clicked = state("a");
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(moved, (std::tuple{std::string("one  threetwo"), 10, 13}));
  EXPECT_EQ(undone, (std::tuple{std::string("one two three"), 4, 7}));
  EXPECT_EQ(std::get<0>(ontoItself), "one two three");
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
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-text-drag-filter-test");
  Driver driver(app);
  auto owned = MakeTextWindow();
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Texts");
  const auto content = [&ref] {
    std::string result;
    (void)ref.find("a").run([&](BView& view) {
      result = static_cast<widgets::TextView&>(view).text();
    });
    return result;
  };
  ASSERT_TRUE(driver.advance(1s).has_value());
  (void)ref.find("a").run([](BView& view) {
    auto& textView = static_cast<widgets::TextView&>(view);
    textView.set_text("one two three four");
    textView.disallow_char('w');
    view.MakeFocus();
    textView.select(4, 7);
  });

  // When
  ASSERT_TRUE(driver.drag(ref, InText(5, 10), InText(13, 10)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string moved = content();
  (void)ref.find("a").run([](BView& view) {
    static_cast<widgets::TextView&>(view).undo(&BClipboard::System());
  });
  const std::string undone = content();
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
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
  // programs (module P4), as text in their editors.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-text-drag-out-test");
  ASSERT_TRUE(
      app.UsePlatform(std::make_unique<HeadlessPlatform>(
                          HeadlessPlatform::Options{.system_drag = true}))
          .has_value());
  Driver driver(app);
  auto owned = MakeTextWindow();
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Texts");
  (void)ref.find("a").run([](BView& view) {
    view.MakeFocus();
    static_cast<widgets::TextView&>(view).select(4, 7);
  });

  // When
  ASSERT_TRUE(driver.drag(ref, InText(5, 10), {600, 600}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<std::vector<extension::DragItem>> drags =
      ref.platform_window()->system_drags();
  std::string content;
  (void)ref.find("a").run([&](BView& view) {
    content = static_cast<widgets::TextView&>(view).text();
  });
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_EQ(drags.size(), 1u);
  std::vector<std::string> types;
  std::string plain;
  for (const extension::DragItem& item : drags[0]) {
    types.push_back(item.type);
    if (item.type == "text/plain") {
      plain = Text(item.data);
    }
  }
  EXPECT_EQ(plain, "two");
  EXPECT_NE(std::ranges::find(types, "application/x-vnd.Be-text_run_array"),
            types.end());
  EXPECT_EQ(content, "one two three");
}

// A list that drags its items ("index" in a kDragged message) and, when
// one of its own drags is dropped on it, moves that item there; it counts
// how often initiate_drag() was asked.
class ReorderList : public widgets::ListView {
 public:
  ReorderList(gfx::Rect frame, std::string_view name, bool drags)
      : widgets::ListView(frame, name), fDrags(drags) {
    for (const char* label : {"A", "B", "C", "D"}) {
      (void)add_item(std::make_unique<widgets::StringItem>(label));
    }
  }

  bool initiate_drag(gfx::Point /* where*/, std::int32_t index,
                     bool /* wasSelected*/) override {
    fAsked++;
    if (!fDrags) {
      return false;
    }
    BMessage message(kDragged);
    (void)message.AddInt32("index", index);
    DragMessage(message, item_frame(index));
    return true;
  }

  void MessageReceived(BMessage* message) override {
    if (message->WasDropped() && message->what == kDragged) {
      const std::int32_t from = message->GetInt32("index", -1);
      const std::int32_t to = index_of(ConvertFromScreen(message->DropPoint()));
      if (from >= 0 && to >= 0) {
        (void)move_item(from, to);
      }
      return;
    }
    widgets::ListView::MessageReceived(message);
  }

  std::int32_t Asked() const { return fAsked; }

 private:
  bool fDrags;
  std::int32_t fAsked = 0;
};

// The labels of \a list in order, its selection and how often it was
// asked to drag, read on its window's thread.
struct ListState {
  std::string labels;
  std::int32_t selected = -2;
  std::int32_t asked = -1;
};

ListState StateOf(WindowRef& window, const char* name) {
  ListState state;
  (void)window.find(name).run([&state](BView& view) {
    auto& list = static_cast<ReorderList&>(view);
    for (std::int32_t i = 0; i < list.count_items(); i++) {
      state.labels +=
          static_cast<widgets::StringItem*>(list.item_at(i))->text();
    }
    state.selected = list.current_selection();
    state.asked = list.Asked();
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
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  BApplication app("application/x-vnd.ngui-list-drag-test");
  Driver driver(app);
  auto owned = MakeWindow({100, 100, 400, 250}, "Lists");
  (void)owned->AddChild(std::make_unique<ReorderList>(
      gfx::Rect{10, 10, 110, 110}, "drags", true));
  (void)owned->AddChild(std::make_unique<ReorderList>(
      gfx::Rect{150, 10, 250, 110}, "default", false));
  owned->Show();
  const BMessenger window = *BLooper::Run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Lists");
  // the middle of item i of a list whose left top is at \a x, 10 (its
  // frame read from the list)
  const auto item = [&ref](float x, int i) {
    gfx::Rect frame;
    (void)ref.find("drags").run([&frame, i](BView& view) {
      frame = static_cast<widgets::ListView&>(view).item_frame(i);
    });
    return gfx::Point{x + 20, 10 + (frame.y0 + frame.y1) / 2};
  };

  // When
  ASSERT_TRUE(driver.drag(ref, item(10, 1), item(10, 3)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState dragged = StateOf(ref, "drags");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, item(150, 1), item(150, 3)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState followed = StateOf(ref, "default");
  ASSERT_TRUE(driver.advance(1s).has_value());
  ASSERT_TRUE(driver.drag(ref, item(10, 0), {item(10, 0).x + 3, item(10, 0).y})
                  .has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ListState near = StateOf(ref, "drags");
  ASSERT_TRUE(window.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(window.WaitForLooperQuit(5s).has_value());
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
