/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <future>
#include <memory>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A window of 120 × 80 with a view, on the pixel backend.
Messenger open_window() {
  auto window = std::make_unique<Window>(gfx::Rect{50, 50, 170, 130}, "Shot",
                                         WindowLook::titled);
  (void)window->use_backend(std::make_unique<PixelBackend>());
  window->add_child(std::make_unique<View>(gfx::Rect{10, 20, 60, 50}, "inner",
                                           follow_left_top,
                                           ViewFlag::will_draw));
  window->show();
  return *Looper::run(std::move(window));
}

gfx::Size size_of(const std::expected<gfx::Bitmap, Error>& bitmap) {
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
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-snapshot-test");
  Driver driver(app);
  const Messenger window = open_window();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef ref = driver.window("Shot");

  // When
  const auto whole = Window::snapshot(window).get();
  ngui::SnapshotOptions twice;
  twice.scale = 2;
  const auto doubled = Window::snapshot(window, twice).get();
  ngui::SnapshotOptions part;
  part.area = gfx::Rect{10, 10, 40, 30};
  const auto area = ref.snapshot(part);
  const auto shown = ref.capture_frame();
  gfx::Size view_size{0, 0};
  (void)ref.find("inner").run(
      [&](View& view) { view_size = size_of(view.snapshot()); });
  ngui::SnapshotOptions empty;
  empty.area = gfx::Rect{10, 10, 10, 30};
  const auto empty_area = ref.snapshot(empty);
  ngui::SnapshotOptions unknown;
  unknown.backend = "nonexistent";
  const auto unknown_backend = ref.snapshot(unknown);
  View loose({0, 0, 10, 10}, "loose", follow_left_top, ViewFlag::will_draw);
  const auto without_window = loose.snapshot();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  const auto gone = Window::snapshot(window).get();
  const auto gone_frame = Window::capture_frame(window).get();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(whole.has_value()) << whole.error().message;
  EXPECT_EQ(whole->color_space(), gfx::ColorSpace::rgba32);
  EXPECT_EQ(size_of(whole), (gfx::Size{120, 80}));
  EXPECT_EQ(size_of(doubled), (gfx::Size{240, 160}));
  EXPECT_EQ(size_of(area), (gfx::Size{30, 20}));
  EXPECT_EQ(size_of(shown), (gfx::Size{120, 80}));
  EXPECT_EQ(view_size, (gfx::Size{50, 30}));
  ASSERT_FALSE(empty_area.has_value());
  EXPECT_EQ(empty_area.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unknown_backend.has_value());
  EXPECT_EQ(unknown_backend.error().code, ErrorCode::not_found);
  ASSERT_FALSE(without_window.has_value());
  EXPECT_EQ(without_window.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(gone.has_value());
  EXPECT_EQ(gone.error().code, ErrorCode::not_found);
  ASSERT_FALSE(gone_frame.has_value());
  EXPECT_EQ(gone_frame.error().code, ErrorCode::not_found);
}

constexpr std::uint32_t msg_shoot_self = four_char_code("SELF");

// A window of 120 × 80 on the pixel backend that takes its own snapshot,
// capture and recording through its messenger on msg_shoot_self and answers
// with the snapshot's size and whether the others returned a value or an
// error.
class SelfShotWindow : public Window {
 public:
  SelfShotWindow()
      : Window(gfx::Rect{50, 50, 170, 130}, "Self", WindowLook::titled) {
    (void)use_backend(std::make_unique<PixelBackend>());
  }

  void message_received(Message* message) override {
    if (message->what != msg_shoot_self) {
      Window::message_received(message);
      return;
    }
    const Messenger self(this);
    const auto shot = Window::snapshot(self).get();
    const auto frame = Window::capture_frame(self).get();
    const auto recording = Window::record(self).get();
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
  // What is tested: A window of 120 × 80 calls the static snapshot(),
  // capture_frame() and record() with its own messenger while it handles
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
  const auto answered =
      window.send_message(Message(msg_shoot_self), &reply, 5s);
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
  // that calls the static snapshot(), capture_frame() and record() with
  // the window's messenger for msg_shoot_self, waits for their results,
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
  auto owned = std::make_unique<Window>(gfx::Rect{50, 50, 170, 130}, "Filter",
                                        WindowLook::titled);
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  const Messenger self(owned.get());
  (void)owned->add_common_filter(std::make_unique<MessageFilter>(
      msg_shoot_self, [self](Message* message, Handler**, MessageFilter*) {
        const auto shot = Window::snapshot(self).get();
        const auto frame = Window::capture_frame(self).get();
        const auto recording = Window::record(self).get();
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
  const auto answered =
      window.send_message(Message(msg_shoot_self), &reply, 5s);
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
  // (record()): the whole window from the test thread, an area of 30 × 20,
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
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-record-test");
  Driver driver(app);
  const Messenger window = open_window();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  PixelBackend pixels;

  // When
  const auto whole = Window::record(window).get();
  const auto whole_shot = Window::snapshot(window).get();
  ngui::SnapshotOptions part;
  part.area = gfx::Rect{10, 10, 40, 30};
  const auto area = Window::record(window, part).get();
  const auto area_shot = Window::snapshot(window, part).get();
  gfx::Rect view_bounds{};
  (void)driver.window("Shot").find("inner").run([&](View& view) {
    const auto recorded = view.record();
    if (recorded.has_value()) {
      view_bounds = (*recorded)->bounds();
    }
  });
  ngui::SnapshotOptions empty;
  empty.area = gfx::Rect{10, 10, 10, 30};
  const auto empty_area = Window::record(window, empty).get();
  ngui::SnapshotOptions unknown;
  unknown.backend = "nonexistent";
  const auto unknown_backend = Window::record(window, unknown).get();
  View loose({0, 0, 10, 10}, "loose", follow_left_top, ViewFlag::will_draw);
  const auto without_window = loose.record();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  const auto gone = Window::record(window).get();
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(whole.has_value()) << whole.error().message;
  ASSERT_TRUE(area.has_value()) << area.error().message;
  ASSERT_TRUE(whole_shot.has_value() && area_shot.has_value());
  EXPECT_EQ((*whole)->bounds(), (gfx::Rect{0, 0, 120, 80}));
  EXPECT_EQ((*area)->bounds(), (gfx::Rect{10, 10, 40, 30}));
  EXPECT_EQ(view_bounds, (gfx::Rect{0, 0, 50, 30}));
  const auto whole_image = render_to_image(pixels, **whole);
  ASSERT_TRUE(whole_image.has_value());
  EXPECT_TRUE(compare_images(Image::from_bitmap(*whole_shot), *whole_image,
                             Tolerance::exact())
                  .passed);
  const auto area_image = render_to_image(pixels, **area);
  ASSERT_TRUE(area_image.has_value());
  EXPECT_TRUE(compare_images(Image::from_bitmap(*area_shot), *area_image,
                             Tolerance::exact())
                  .passed);
  ASSERT_FALSE(empty_area.has_value());
  EXPECT_EQ(empty_area.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(unknown_backend.has_value());
  EXPECT_EQ(unknown_backend.error().code, ErrorCode::not_found);
  ASSERT_FALSE(without_window.has_value());
  EXPECT_EQ(without_window.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(gone.has_value());
  EXPECT_EQ(gone.error().code, ErrorCode::not_found);
}

TEST(WindowSnapshotTest, TheMemberFormsWorkBeforeTheWindowRuns) {
  // What is tested: A window of 120 × 80 on the pixel backend that was not
  // handed to Looper::run(), on the thread that made it: the member forms
  // capture_frame(), before anything was drawn, snapshot() and record(),
  // and the static snapshot() through its messenger.
  // Success criteria: The member forms are ready at once: not_found for the
  // frame, as none was drawn yet, a snapshot of 120 × 80 and a recording.
  // The static form is not_found: a window that does not run answers no
  // message.
  // Why it matters: Until a window runs it belongs to the thread that made
  // it, which may call everything; tests and exports render windows that
  // never run. The member forms compared the calling thread with the
  // window's, which it has none of before it runs, and failed with
  // not_found, while View::snapshot() of the same window worked.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({50, 50, 170, 130}, "Unrun", WindowLook::titled);
  (void)window.use_backend(std::make_unique<PixelBackend>());
  window.add_child(std::make_unique<View>(gfx::Rect{10, 20, 60, 50}, "inner",
                                          follow_left_top,
                                          ViewFlag::will_draw));

  // When
  auto frame = window.capture_frame();
  auto shot = window.snapshot();
  auto recording = window.record();
  const bool ready_at_once =
      shot.wait_for(0s) == std::future_status::ready &&
      recording.wait_for(0s) == std::future_status::ready &&
      frame.wait_for(0s) == std::future_status::ready;
  const auto bitmap = shot.get();
  const auto list = recording.get();
  const auto shown = frame.get();
  const auto through_messenger = Window::snapshot(Messenger(&window)).get();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(ready_at_once);
  ASSERT_TRUE(bitmap.has_value()) << bitmap.error().message;
  EXPECT_EQ(size_of(bitmap), (gfx::Size{120, 80}));
  EXPECT_TRUE(list.has_value());
  ASSERT_FALSE(shown.has_value());
  EXPECT_EQ(shown.error().code, ErrorCode::not_found);
  ASSERT_FALSE(through_messenger.has_value());
  EXPECT_EQ(through_messenger.error().code, ErrorCode::not_found);
}

// A view that notes each thread it is drawn on in \a drawn_on.
class NotesItsDrawThread : public View {
 public:
  explicit NotesItsDrawThread(std::vector<std::thread::id>& drawn_on)
      : View(gfx::Rect{10, 20, 60, 50}, "notes", follow_left_top,
             ViewFlag::will_draw),
        drawn_on_(&drawn_on) {}

  void draw(look::DrawContext& /*context*/) override {
    drawn_on_->push_back(std::this_thread::get_id());
  }

 private:
  std::vector<std::thread::id>* drawn_on_;
};

// What a call answered: whether it failed, and with which code.
struct Outcome {
  bool failed = false;
  ErrorCode code{};
};

template <typename Result>
Outcome outcome_of(const Result& result) {
  return result.has_value()
             ? Outcome{}
             : Outcome{.failed = true, .code = result.error().code};
}

TEST(WindowSnapshotTest, TheMemberFormsFromAnotherThreadBeforeTheWindowRuns) {
  // What is tested: A window of 120 × 80 on the pixel backend that was not
  // handed to Looper::run(), with a view that notes the threads it is drawn
  // on; a second thread calls the member forms snapshot(), capture_frame()
  // and record(); then the thread that made the window calls snapshot().
  // Success criteria: On the second thread each of the three takes the
  // Messenger form and answers not_found, as a window that does not run
  // answers no message, and no view is drawn there. The maker's snapshot()
  // is ready and draws the view on the maker's thread.
  // Why it matters: Until a window runs it belongs to the thread that made
  // it. The member forms took every thread for the window's own before it
  // ran, so a second thread laid out and drew the views unsynchronized with
  // the maker.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({50, 50, 170, 130}, "Unrun", WindowLook::titled);
  (void)window.use_backend(std::make_unique<PixelBackend>());
  std::vector<std::thread::id> drawn_on;
  window.add_child(std::make_unique<NotesItsDrawThread>(drawn_on));

  // When
  Outcome other_shot;
  Outcome other_frame;
  Outcome other_recording;
  std::thread other([&] {
    other_shot = outcome_of(window.snapshot().get());
    other_frame = outcome_of(window.capture_frame().get());
    other_recording = outcome_of(window.record().get());
  });
  other.join();
  const std::vector<std::thread::id> drawn_on_other = drawn_on;
  const auto own_shot = window.snapshot().get();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(other_shot.failed);
  EXPECT_EQ(other_shot.code, ErrorCode::not_found);
  EXPECT_TRUE(other_frame.failed);
  EXPECT_EQ(other_frame.code, ErrorCode::not_found);
  EXPECT_TRUE(other_recording.failed);
  EXPECT_EQ(other_recording.code, ErrorCode::not_found);
  EXPECT_TRUE(drawn_on_other.empty());
  ASSERT_TRUE(own_shot.has_value()) << own_shot.error().message;
  EXPECT_EQ(drawn_on,
            (std::vector<std::thread::id>{std::this_thread::get_id()}));
}

// A view that leaves in its draw() once it is armed: it removes itself from
// its parent and goes to \a keeps, or is destroyed without one.
class LeavesWhenDrawn : public View {
 public:
  LeavesWhenDrawn(std::string_view name, std::unique_ptr<View>* keeps,
                  bool* ended)
      : View(gfx::Rect{10, 20, 60, 50}, name, follow_left_top,
             ViewFlag::will_draw),
        keeps_(keeps),
        ended_(ended) {}

  ~LeavesWhenDrawn() override { *ended_ = true; }
  LeavesWhenDrawn(const LeavesWhenDrawn&) = delete;
  LeavesWhenDrawn& operator=(const LeavesWhenDrawn&) = delete;
  LeavesWhenDrawn(LeavesWhenDrawn&&) = delete;
  LeavesWhenDrawn& operator=(LeavesWhenDrawn&&) = delete;

  void draw(look::DrawContext& /*context*/) override {
    if (!armed || parent() == nullptr) {
      return;
    }
    std::unique_ptr<View>* const keeps = keeps_;
    // this view: no member is used afterwards
    std::unique_ptr<View> self = remove_self();
    if (keeps != nullptr) {
      *keeps = std::move(self);
    }
  }

  bool armed = false;

 private:
  std::unique_ptr<View>* keeps_;
  bool* ended_;
};

TEST(WindowSnapshotTest, TheFrameBeforeAnExportMayEndItsView) {
  // What is tested: A window that does not run, with a frame pending and
  // two views that leave in draw(): record() of the one that removes and
  // destroys itself there; then, with a frame pending again, snapshot() of
  // the one that removes itself and is kept.
  // Success criteria: No destroyed view is touched (the address sanitizer
  // tells). Both calls return invalid_argument; the first view is
  // destroyed, the second one is kept and has no window; the window has no
  // child left.
  // Why it matters: A snapshot or a recording of a view draws the pending
  // frame first, and draw() is a hook that may end its view. The export
  // went on with the pointer it was given: it read the layout state of a
  // destroyed view (a heap use after free), or recorded a view that was in
  // no window any more.
  //
  // Given
  Window window({50, 50, 170, 130}, "Shot", WindowLook::titled);
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  bool ended = false;
  bool kept_ended = false;
  std::unique_ptr<View> kept;
  auto* ends = dynamic_cast<LeavesWhenDrawn*>(window.add_child(
      std::make_unique<LeavesWhenDrawn>("ends", nullptr, &ended)));
  auto* leaves = dynamic_cast<LeavesWhenDrawn*>(window.add_child(
      std::make_unique<LeavesWhenDrawn>("leaves", &kept, &kept_ended)));
  ASSERT_TRUE(window.needs_update());

  // When
  ends->armed = true;
  const auto recorded = ends->record();
  leaves->armed = true;
  leaves->invalidate();
  const bool pending_again = window.needs_update();
  const auto shot = leaves->snapshot();

  // Then
  EXPECT_TRUE(ended);
  ASSERT_FALSE(recorded.has_value());
  EXPECT_EQ(recorded.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(pending_again);
  ASSERT_FALSE(shot.has_value());
  EXPECT_EQ(shot.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(kept_ended);
  ASSERT_EQ(kept.get(), leaves);
  EXPECT_EQ(kept->window(), nullptr);
  EXPECT_EQ(window.count_children(), 0);
}

}  // namespace
