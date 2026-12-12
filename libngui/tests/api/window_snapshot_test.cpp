/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/window.hpp>

#include <chrono>
#include <memory>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/looper.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A window of 120 × 80 with a view, on the pixel backend.
Messenger OpenWindow() {
  auto window = std::make_unique<BWindow>(gfx::Rect{50, 50, 170, 130}, "Shot",
                                          BWindowLook::Titled);
  (void)window->UseBackend(std::make_unique<PixelBackend>());
  window->AddChild(std::make_unique<BView>(
      gfx::Rect{10, 20, 60, 50}, "inner", kFollowLeftTop, BViewFlag::WillDraw));
  window->Show();
  return *Looper::run(std::move(window));
}

gfx::Size SizeOf(const std::expected<gfx::Bitmap, Error>& bitmap) {
  if (!bitmap.has_value()) {
    return {0, 0};
  }
  return {bitmap->bounds().width(), bitmap->bounds().height()};
}

TEST(WindowSnapshotTest, SnapshotsHaveTheirSizesAndErrors) {
  // What is tested: Snapshots of a window of 120 × 80 from the test
  // thread (through the window's messenger and the driver): the whole
  // window at its scale, at scale 2, of an area of 30 × 20; the shown
  // frame; a view's snapshot on the window's thread; an empty area, an
  // unknown backend, a view without a window, a window that is gone.
  // Success criteria: 120 × 80, 240 × 160 and 30 × 20 pixels in
  // B_RGBA32; the frame shown 120 × 80; the view's snapshot 50 × 30, its
  // bounds. An empty area is invalid_argument, an unknown backend
  // not_found, a view without a window invalid_argument; once the window is
  // gone, a snapshot and a capture are not_found.
  // Why it matters: Screenshots for tests, reports and documentation come
  // from any thread and must not hang on a window that went away
  // (specification 19.1).
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-snapshot-test");
  Driver driver(app);
  const Messenger window = OpenWindow();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Shot");

  // When
  const auto whole = BWindow::Snapshot(window).get();
  BSnapshotOptions twice;
  twice.scale = 2;
  const auto doubled = BWindow::Snapshot(window, twice).get();
  BSnapshotOptions part;
  part.area = gfx::Rect{10, 10, 40, 30};
  const auto area = ref.snapshot(part);
  const auto shown = ref.capture_frame();
  gfx::Size viewSize{0, 0};
  (void)ref.find("inner").run(
      [&](BView& view) { viewSize = SizeOf(view.Snapshot()); });
  BSnapshotOptions empty;
  empty.area = gfx::Rect{10, 10, 10, 30};
  const auto emptyArea = ref.snapshot(empty);
  BSnapshotOptions unknown;
  unknown.backend = "nonexistent";
  const auto unknownBackend = ref.snapshot(unknown);
  BView loose({0, 0, 10, 10}, "loose", kFollowLeftTop, BViewFlag::WillDraw);
  const auto withoutWindow = loose.Snapshot();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  const auto gone = BWindow::Snapshot(window).get();
  const auto goneFrame = BWindow::CaptureFrame(window).get();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(whole.has_value()) << whole.error().message;
  EXPECT_EQ(whole->color_space(), gfx::ColorSpace::rgba32);
  EXPECT_EQ(SizeOf(whole), (gfx::Size{120, 80}));
  EXPECT_EQ(SizeOf(doubled), (gfx::Size{240, 160}));
  EXPECT_EQ(SizeOf(area), (gfx::Size{30, 20}));
  EXPECT_EQ(SizeOf(shown), (gfx::Size{120, 80}));
  EXPECT_EQ(viewSize, (gfx::Size{50, 30}));
  ASSERT_FALSE(emptyArea.has_value());
  EXPECT_EQ(emptyArea.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unknownBackend.has_value());
  EXPECT_EQ(unknownBackend.error().code, ErrorCode::not_found);
  ASSERT_FALSE(withoutWindow.has_value());
  EXPECT_EQ(withoutWindow.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(gone.has_value());
  EXPECT_EQ(gone.error().code, ErrorCode::not_found);
  ASSERT_FALSE(goneFrame.has_value());
  EXPECT_EQ(goneFrame.error().code, ErrorCode::not_found);
}

constexpr std::uint32_t kShootSelf = four_char_code("SELF");

// A window of 120 × 80 on the pixel backend that takes its own snapshot,
// capture and recording through its messenger on kShootSelf and answers
// with the snapshot's size and whether the others returned a value or an
// error.
class SelfShotWindow : public BWindow {
 public:
  SelfShotWindow()
      : BWindow(gfx::Rect{50, 50, 170, 130}, "Self", BWindowLook::Titled) {
    (void)UseBackend(std::make_unique<PixelBackend>());
  }

  void message_received(Message* message) override {
    if (message->what != kShootSelf) {
      BWindow::message_received(message);
      return;
    }
    const Messenger self(this);
    const auto shot = BWindow::Snapshot(self).get();
    const auto frame = BWindow::CaptureFrame(self).get();
    const auto recording = BWindow::Record(self).get();
    Message reply(msg_reply);
    (void)reply.add_size(
        "snapshot", shot.has_value() ? shot->bounds().size() : gfx::Size{0, 0});
    (void)reply.add_bool(
        "captured",
        frame.has_value() || frame.error().code == ErrorCode::not_found);
    (void)reply.add_bool("recorded", recording.has_value());
    (void)message->send_reply(reply);
  }
};

TEST(WindowSnapshotTest, TheStaticFormsWorkOnTheWindowsOwnThread) {
  // What is tested: A window of 120 × 80 calls the static Snapshot(),
  // CaptureFrame() and Record() with its own messenger while it handles
  // a message, and waits for their results.
  // Success criteria: The window answers within 5 s: a snapshot of
  // 120 × 80, a recording, and a capture or not_found (no frame shown).
  // Why it matters: The static forms waited for the window's thread from
  // that very thread and hung the window for ever; a helper that takes a
  // messenger cannot know whose thread it runs on.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Messenger window = *Looper::run(std::make_unique<SelfShotWindow>());

  // When
  Message reply;
  const auto answered = window.send_message(Message(kShootSelf), &reply, 5s);
  ASSERT_TRUE(answered.has_value()) << "the window hangs waiting for itself";
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(reply.get_size("snapshot", {0, 0}), (gfx::Size{120, 80}));
  EXPECT_TRUE(reply.get_bool("captured", false));
  EXPECT_TRUE(reply.get_bool("recorded", false));
}

TEST(WindowSnapshotTest, TheStaticFormsWorkInTheWindowsFilters) {
  // What is tested: A window of 120 × 80 with a common message filter
  // that calls the static Snapshot(), CaptureFrame() and Record() with
  // the window's messenger for kShootSelf, waits for their results,
  // answers and skips the message.
  // Success criteria: The window answers within 5 s: a snapshot of
  // 120 × 80, a recording, and a capture or not_found (no frame shown).
  // Why it matters: Finding 9 of the defect analysis of 2026-12-06: the
  // static forms knew the window's own thread only inside its
  // dispatch_message(); a filter (a screenshot hotkey) runs before that,
  // on the same thread, and waited for itself for ever.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto owned = std::make_unique<BWindow>(gfx::Rect{50, 50, 170, 130}, "Filter",
                                         BWindowLook::Titled);
  (void)owned->UseBackend(std::make_unique<PixelBackend>());
  const Messenger self(owned.get());
  (void)owned->add_common_filter(std::make_unique<MessageFilter>(
      kShootSelf, [self](Message* message, Handler**, MessageFilter*) {
        const auto shot = BWindow::Snapshot(self).get();
        const auto frame = BWindow::CaptureFrame(self).get();
        const auto recording = BWindow::Record(self).get();
        Message reply(msg_reply);
        (void)reply.add_size("snapshot", shot.has_value()
                                             ? shot->bounds().size()
                                             : gfx::Size{0, 0});
        (void)reply.add_bool(
            "captured",
            frame.has_value() || frame.error().code == ErrorCode::not_found);
        (void)reply.add_bool("recorded", recording.has_value());
        (void)message->send_reply(reply);
        return FilterResult::skip;
      }));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  Message reply;
  const auto answered = window.send_message(Message(kShootSelf), &reply, 5s);
  ASSERT_TRUE(answered.has_value()) << "the window hangs waiting for itself";
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(reply.get_size("snapshot", {0, 0}), (gfx::Size{120, 80}));
  EXPECT_TRUE(reply.get_bool("captured", false));
  EXPECT_TRUE(reply.get_bool("recorded", false));
}

TEST(WindowSnapshotTest, RecordingsDrawAsSnapshots) {
  // What is tested: Recordings of the window of 120 × 80 for an export
  // (Record()): the whole window from the test thread, an area of 30 × 20,
  // the view of 50 × 30 on the window's thread; each rendered by the pixel
  // backend at scale 1 and set against the window's snapshot; the errors
  // of an empty area, an unknown backend, a view without a window and a
  // window that is gone.
  // Success criteria: The lists' bounds are the window's bounds, the area
  // and the view's bounds; the window's list renders to its snapshot,
  // pixel for pixel, the area's to the area's snapshot. An empty area is
  // invalid_argument, an unknown backend not_found, a view without a window
  // invalid_argument, a window that is gone not_found.
  // Why it matters: An export (SVG, PDF) and a printout show the window as
  // its snapshot does: the same views on the same background
  // (specification 19).
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-record-test");
  Driver driver(app);
  const Messenger window = OpenWindow();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  PixelBackend pixels;

  // When
  const auto whole = BWindow::Record(window).get();
  const auto wholeShot = BWindow::Snapshot(window).get();
  BSnapshotOptions part;
  part.area = gfx::Rect{10, 10, 40, 30};
  const auto area = BWindow::Record(window, part).get();
  const auto areaShot = BWindow::Snapshot(window, part).get();
  gfx::Rect viewBounds;
  (void)driver.window("Shot").find("inner").run([&](BView& view) {
    const auto recorded = view.Record();
    if (recorded.has_value()) {
      viewBounds = (*recorded)->bounds();
    }
  });
  BSnapshotOptions empty;
  empty.area = gfx::Rect{10, 10, 10, 30};
  const auto emptyArea = BWindow::Record(window, empty).get();
  BSnapshotOptions unknown;
  unknown.backend = "nonexistent";
  const auto unknownBackend = BWindow::Record(window, unknown).get();
  BView loose({0, 0, 10, 10}, "loose", kFollowLeftTop, BViewFlag::WillDraw);
  const auto withoutWindow = loose.Record();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  const auto gone = BWindow::Record(window).get();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(whole.has_value()) << whole.error().message;
  ASSERT_TRUE(area.has_value()) << area.error().message;
  ASSERT_TRUE(wholeShot.has_value() && areaShot.has_value());
  EXPECT_EQ((*whole)->bounds(), (gfx::Rect{0, 0, 120, 80}));
  EXPECT_EQ((*area)->bounds(), (gfx::Rect{10, 10, 40, 30}));
  EXPECT_EQ(viewBounds, (gfx::Rect{0, 0, 50, 30}));
  const auto wholeImage = render_to_image(pixels, **whole);
  ASSERT_TRUE(wholeImage.has_value());
  EXPECT_TRUE(compare_images(Image::from_bitmap(*wholeShot), *wholeImage,
                             Tolerance::exact())
                  .passed);
  const auto areaImage = render_to_image(pixels, **area);
  ASSERT_TRUE(areaImage.has_value());
  EXPECT_TRUE(compare_images(Image::from_bitmap(*areaShot), *areaImage,
                             Tolerance::exact())
                  .passed);
  ASSERT_FALSE(emptyArea.has_value());
  EXPECT_EQ(emptyArea.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unknownBackend.has_value());
  EXPECT_EQ(unknownBackend.error().code, ErrorCode::not_found);
  ASSERT_FALSE(withoutWindow.has_value());
  EXPECT_EQ(withoutWindow.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(gone.has_value());
  EXPECT_EQ(gone.error().code, ErrorCode::not_found);
}

}  // namespace
