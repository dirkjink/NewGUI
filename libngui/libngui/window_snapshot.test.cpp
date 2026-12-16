/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Window::snapshot(), capture_frame() and record() (specification 19.1)
// with backends of the process's registry: this program registers a pixel
// backend and one without offscreen surfaces, which a test program of its
// own keeps from the other tests.

#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A pixel backend that makes no offscreen surfaces.
class NoOffscreenBackend : public PixelBackend {
 public:
  gfx::extension::SurfaceRef create_offscreen_surface(
      gfx::Size /*device*/, float /*scale*/) override {
    return nullptr;
  }
};

// Registers the backends "snapshot-pixels", preferred to the registry's
// "dump", and "no-offscreen" once.
bool register_backends() {
  static const bool registered =
      gfx::BackendRegistry::get_default().add(
          "snapshot-pixels", 10,
          [] { return std::make_unique<PixelBackend>(); }) &&
      gfx::BackendRegistry::get_default().add("no-offscreen", -1, [] {
        return std::make_unique<NoOffscreenBackend>();
      });
  return registered;
}

// The size of \a bitmap, 0 × 0 for an error.
gfx::Size size_of(const std::expected<gfx::Bitmap, Error>& bitmap) {
  if (!bitmap.has_value()) {
    return {0, 0};
  }
  return bitmap->bounds().size();
}

// What a window found about its snapshots on its own thread.
struct Shots {
  gfx::Size snapshot{0, 0};
  gfx::Size captured{0, 0};
  bool recorded = false;
  gfx::Size own_backend{0, 0};
  bool recorded_own_backend = false;
  std::optional<ErrorCode> no_offscreen;
  std::optional<ErrorCode> no_pixels;
};

// A window of 120 × 80, shown or not, with a view "probe" and with or
// without its own backend.
Messenger open_window(const char* title, bool shown, bool with_backend) {
  auto window = std::make_unique<Window>(gfx::Rect{50, 50, 170, 130}, title,
                                         WindowLook::titled);
  if (with_backend) {
    (void)window->use_backend(std::make_unique<PixelBackend>());
  }
  window->add_child(std::make_unique<View>(gfx::Rect{10, 20, 60, 50}, "probe",
                                           follow_left_top,
                                           ViewFlag::will_draw));
  if (shown) {
    window->show();
  }
  return *Looper::run(std::move(window));
}

TEST(WindowSnapshotUnitTest, TheMemberFormsWorkOnTheWindowsOwnThread) {
  // What is tested: On the thread of a shown window of 120 × 80 with a
  //   pixel backend: snapshot(), capture_frame() and record() of the
  //   window itself; snapshot() and record() with the registered backend
  //   "snapshot-pixels"; snapshot() with "no-offscreen", a backend without
  //   offscreen surfaces, and with "dump", whose surfaces have no pixels.
  // Success criteria: The snapshot and the captured frame are 120 × 80,
  //   the recording is there; with "snapshot-pixels" the snapshot is
  //   120 × 80 and the recording there too; "no-offscreen" and "dump" give
  //   not_supported.
  // Why it matters: A window's own code takes its screenshots (a bug
  //   report, a print preview) with the member forms; on its own thread
  //   they must answer at once instead of waiting for the thread they
  //   block, and a backend chosen by name may lack what a snapshot needs.
  //
  // Given
  ASSERT_TRUE(register_backends());
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-window-snapshot-unit-test");
  Driver driver(app);
  const Messenger window = open_window("Shown", true, true);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  Shots shots;

  // When
  (void)driver.window("Shown").find("probe").run([&shots](View& view) {
    Window& own = *view.window();
    shots.snapshot = size_of(own.snapshot().get());
    shots.captured = size_of(own.capture_frame().get());
    shots.recorded = own.record().get().has_value();
    SnapshotOptions named;
    named.backend = "snapshot-pixels";
    shots.own_backend = size_of(own.snapshot(named).get());
    shots.recorded_own_backend = own.record(named).get().has_value();
    SnapshotOptions without;
    without.backend = "no-offscreen";
    const auto failed = own.snapshot(without).get();
    if (!failed.has_value()) {
      shots.no_offscreen = failed.error().code;
    }
    SnapshotOptions dump;
    dump.backend = "dump";
    const auto listed = own.snapshot(dump).get();
    if (!listed.has_value()) {
      shots.no_pixels = listed.error().code;
    }
  });
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(shots.snapshot, (gfx::Size{120, 80}));
  EXPECT_EQ(shots.captured, (gfx::Size{120, 80}));
  EXPECT_TRUE(shots.recorded);
  EXPECT_EQ(shots.own_backend, (gfx::Size{120, 80}));
  EXPECT_TRUE(shots.recorded_own_backend);
  EXPECT_EQ(shots.no_offscreen, ErrorCode::not_supported);
  EXPECT_EQ(shots.no_pixels, ErrorCode::not_supported);
}

TEST(WindowSnapshotUnitTest, AWindowWithoutBackendOrFrameUsesTheRegistry) {
  // What is tested: A window of 120 × 80 without a backend of its own that
  //   was never shown: snapshot(), record() and capture_frame() through
  //   its messenger.
  // Success criteria: The snapshot (from the registry's preferred backend,
  //   "snapshot-pixels") is 120 × 80, the recording is there; the capture is
  //   not_found, as no frame was shown yet.
  // Why it matters: Windows that are never shown (made for export or
  //   printing) still have their contents; asking for the frame on screen
  //   must say that there is none instead of giving an empty image.
  //
  // Given
  ASSERT_TRUE(register_backends());
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-window-snapshot-unit-test");
  Driver driver(app);
  const Messenger window = open_window("Hidden", false, false);
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  const auto shot = Window::snapshot(window).get();
  const auto recording = Window::record(window).get();
  const auto frame = Window::capture_frame(window).get();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(size_of(shot), (gfx::Size{120, 80}));
  EXPECT_TRUE(recording.has_value());
  ASSERT_FALSE(frame.has_value());
  EXPECT_EQ(frame.error().code, ErrorCode::not_found);
}

}  // namespace
