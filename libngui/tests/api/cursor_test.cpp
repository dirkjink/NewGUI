// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_set_cursor = four_char_code("SCUR");

// The system cursor \a id as the platform gets it.
platform::extension::CursorSpec system_cursor(StandardCursor id) {
  return Cursor(id).shape();
}

TEST(CursorTest, CursorsAreValues) {
  // What is tested: System cursors; a cursor of a 2 × 2 B_RGB32 bitmap
  // with its hot spot outside; one of an invalid bitmap; R5 cursor data
  // (hot spot y 2, x 3; the first row black, white and hidden); data of
  // the wrong size or depth.
  // Success criteria: System cursors are equal by their id, a copy equals
  // its original. The bitmap gives an RGBA image of its pixels (B_RGB32
  // opaque), the hot spot clamped into it. An invalid bitmap or wrong data
  // fail init_check() with invalid_argument. The R5 data give a 16 × 16 image
  // with the hot spot at (3, 2): a set color bit black, a clear one white,
  // a clear mask bit transparent.
  // Why it matters: Haiku programs make their own cursors from bitmaps or
  // R5 data, and compare cursors.
  //
  // Given
  gfx::Bitmap bitmap({0, 0, 2, 2}, gfx::ColorSpace::rgb32);
  // B, G, R, (unused) of the first pixel
  bitmap.bits()[0] = 0x10;
  bitmap.bits()[1] = 0x20;
  bitmap.bits()[2] = 0x30;
  const gfx::Bitmap invalid({0, 0, 0, 0}, gfx::ColorSpace::rgb32);
  std::array<std::uint8_t, 68> r5{};
  r5[0] = 16;
  r5[1] = 1;
  r5[2] = 2;
  r5[3] = 3;
  // first row: pixel 0 black and shown, pixel 1 white and shown, pixel 2
  // hidden
  r5[4] = 0x80;
  r5[36] = 0xc0;
  std::array<std::uint8_t, 68> deep = r5;
  deep[1] = 8;

  // When
  const Cursor i_beam(StandardCursor::i_beam);
  // The copy is under test.
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const Cursor copy = i_beam;
  const Cursor from_bitmap(bitmap, {5, -3});
  const Cursor from_invalid(invalid, {0, 0});
  const Cursor from_r5{std::as_bytes(std::span(r5))};
  const Cursor from_deep{std::as_bytes(std::span(deep))};
  const Cursor from_short{std::as_bytes(std::span(r5)).first(60)};

  // Then
  EXPECT_EQ(copy, i_beam);
  EXPECT_FALSE(i_beam == Cursor(StandardCursor::system_default));
  EXPECT_EQ(i_beam.shape().system, StandardCursor::i_beam);
  EXPECT_EQ(i_beam.shape().image, nullptr);
  ASSERT_TRUE(from_bitmap.init_check().has_value());
  const platform::extension::CursorImage& image = *from_bitmap.shape().image;
  EXPECT_EQ(image.width, 2);
  EXPECT_EQ(image.height, 2);
  EXPECT_EQ(image.hotspot, (gfx::Point{1, 0}));
  EXPECT_EQ(
      std::vector<std::uint8_t>(image.rgba.begin(), image.rgba.begin() + 4),
      (std::vector<std::uint8_t>{0x30, 0x20, 0x10, 0xff}));
  EXPECT_EQ(from_invalid.init_check().error().code,
            ErrorCode::invalid_argument);
  ASSERT_TRUE(from_r5.init_check().has_value());
  const platform::extension::CursorImage& r5_image = *from_r5.shape().image;
  EXPECT_EQ(r5_image.width, 16);
  EXPECT_EQ(r5_image.hotspot, (gfx::Point{3, 2}));
  EXPECT_EQ(std::vector<std::uint8_t>(r5_image.rgba.begin(),
                                      r5_image.rgba.begin() + 12),
            (std::vector<std::uint8_t>{0, 0, 0, 255, 255, 255, 255, 255, 0, 0,
                                       0, 0}));
  EXPECT_FALSE(from_deep.init_check().has_value());
  EXPECT_FALSE(from_short.init_check().has_value());
}

// A window at (0, 0) of 300 × 200 with "beam" at (10, 10, 110, 60) (the
// I-beam cursor), its child "inner" at (0, 0, 20, 20) (none) and "plain" at
// (10, 100, 110, 150) (none). msg_set_cursor gives "plain" the cross hair;
// msg_ask answers when the messages before it are handled.
class CursorWindow : public Window {
 public:
  CursorWindow() : Window({0, 0, 300, 200}, "cursors") {
    View* beam = add_child(std::make_unique<View>(
        gfx::Rect{10, 10, 110, 60}, "beam", ResizingMode{}, ViewFlags{}));
    beam->set_view_cursor(Cursor(StandardCursor::i_beam));
    beam->add_child(std::make_unique<View>(gfx::Rect{0, 0, 20, 20}, "inner",
                                           ResizingMode{}, ViewFlags{}));
    add_child(std::make_unique<View>(gfx::Rect{10, 100, 110, 150}, "plain",
                                     ResizingMode{}, ViewFlags{}));
  }

  void message_received(Message* message) override {
    if (message->what == msg_set_cursor) {
      find_view("plain")->set_view_cursor(Cursor(StandardCursor::cross_hair));
      return;
    }
    if (message->what == msg_ask) {
      (void)message->send_reply(Message(msg_ask));
      return;
    }
    Window::message_received(message);
  }
};

// A running application on the fake platform with a window of \a Window.
template <typename Window>
class RunningCursors {
 public:
  RunningCursors() : app_("application/x-vnd.ngui-cursor-test") {
    text::TextSystem::set_default(&text_);
    app_.set_pulse_rate(Clock::Time::zero());
    auto fake = std::make_unique<FakePlatform>();
    platform_ = fake.get();
    EXPECT_TRUE(app_.use_platform(std::move(fake)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    auto window = std::make_unique<Window>();
    EXPECT_TRUE(window->use_backend(std::make_unique<test::PixelBackend>())
                    .has_value());
    window->show();
    window_ = *Looper::run(std::move(window));
  }

  ~RunningCursors() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
    text::TextSystem::set_default(nullptr);
  }
  RunningCursors(const RunningCursors&) = delete;
  RunningCursors& operator=(const RunningCursors&) = delete;
  RunningCursors(RunningCursors&&) = delete;
  RunningCursors& operator=(RunningCursors&&) = delete;

  // The mouse moved to \a where in the window; handled when this returns.
  void move(gfx::Point where, bool exited = false) {
    Message message(msg_mouse_moved);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", 0);
    if (exited) {
      (void)message.add_bool("be:exited", true);
    }
    EXPECT_TRUE(window_.send_message(message).has_value());
    sync();
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(what).has_value());
    sync();
  }

  void sync() {
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
  }

  // The cursor the platform shows now.
  platform::extension::CursorSpec shown() {
    const std::vector<platform::extension::CursorSpec> cursors =
        platform_->cursors();
    return cursors.empty() ? platform::extension::CursorSpec{} : cursors.back();
  }

  // Whether the platform shows the cursor now.
  bool visible() {
    const std::vector<bool> visible = platform_->cursor_visibility();
    return visible.empty() || visible.back();
  }

 private:
  test::FixedTextSystem text_;
  Application app_;
  FakePlatform* platform_ = nullptr;
  std::thread runner_;
  Messenger window_;
};

TEST(CursorTest, BitmapsAwayFromTheOriginKeepEveryPixel) {
  // What is tested: A cursor of an rgba32 bitmap with bounds
  // {4048.1877, 0, 4219.6436, 2}, 172 × 2 pixels, whose last pixel of the
  // first row is opaque red.
  // Success criteria: The cursor's image is 172 × 2 and has the red pixel
  // at (171, 0).
  // Why it matters: bounds().width() is 171.99976 in float; the width
  // truncated from it gave an image one column short, its rows taken
  // from a bitmap one column wider.
  //
  // Given
  gfx::Bitmap bitmap({4048.1877F, 0, 4219.6436F, 2}, gfx::ColorSpace::rgba32);
  const std::span<std::uint8_t> last =
      bitmap.bits().subspan(std::size_t{171} * 4, 4);
  last[2] = 255;
  last[3] = 255;

  // When
  const Cursor cursor(bitmap, {0, 0});

  // Then
  ASSERT_TRUE(cursor.init_check().has_value());
  const platform::extension::CursorImage& image = *cursor.shape().image;
  EXPECT_EQ(image.width, 172);
  EXPECT_EQ(image.height, 2);
  ASSERT_EQ(image.rgba.size(), static_cast<std::size_t>(172 * 2 * 4));
  EXPECT_EQ(std::vector<std::uint8_t>(
                image.rgba.begin() + static_cast<std::ptrdiff_t>(171 * 4),
                image.rgba.begin() + static_cast<std::ptrdiff_t>(172 * 4)),
            (std::vector<std::uint8_t>{255, 0, 0, 255}));
}

TEST(CursorTest, TheViewUnderTheMouseChoosesTheCursor) {
  // What is tested: On the fake platform, the mouse over a view with the
  // I-beam cursor, over its child without one, over a view without one;
  // the application's cursor set to the cross hair while the mouse is
  // there, then to a cursor of empty data; the mouse leaving the window;
  // the view under the mouse given a
  // cursor; hide_cursor() twice and show_cursor() twice; obscure_cursor() and
  // a move.
  // Success criteria: As Haiku's app_server: the view under the mouse
  // shows its cursor; a child without one shows the application's (Haiku
  // does not inherit view cursors); a new application cursor shows at once
  // where no view has one, and outside the window; an invalid one is
  // invalid_argument and changes nothing (ADR-138). A view cursor given under
  // the mouse shows at once. The cursor is hidden until as many show_cursor()
  // as hide_cursor() calls; is_cursor_hidden() says so. An obscured cursor
  // shows again when the mouse moves, without changing is_cursor_hidden().
  // Why it matters: Text views show the I-beam, split views the resize
  // arrows; applications hide the cursor while typing (obscure_cursor()).
  //
  // Given
  RunningCursors<CursorWindow> app;

  // When / Then
  app.move({50, 30});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::i_beam));
  app.move({15, 15});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::system_default));
  app.move({50, 120});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::system_default));
  (void)Application::set_cursor(Cursor(StandardCursor::progress));
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::progress));
  // ADR-138: an invalid cursor is refused, not ignored
  const auto refused =
      Application::set_cursor(Cursor(std::span<const std::byte>{}));
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::progress));
  app.move({50, 30});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::i_beam));
  app.move({400, 30}, true);
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::progress));
  app.move({50, 120});
  app.send(msg_set_cursor);
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::cross_hair));
  (void)Application::set_cursor(Cursor(StandardCursor::system_default));

  Application::hide_cursor();
  Application::hide_cursor();
  EXPECT_FALSE(app.visible());
  EXPECT_TRUE(Application::is_cursor_hidden());
  Application::show_cursor();
  EXPECT_FALSE(app.visible());
  Application::show_cursor();
  EXPECT_TRUE(app.visible());
  EXPECT_FALSE(Application::is_cursor_hidden());
  Application::obscure_cursor();
  EXPECT_FALSE(app.visible());
  EXPECT_FALSE(Application::is_cursor_hidden());
  app.move({51, 120});
  EXPECT_TRUE(app.visible());
}

// A window with an editable text view at (0, 0, 100, 50), a read-only and
// not selectable one at (0, 60, 100, 110), and a horizontal split view at
// (120, 0, 300, 100) with two panes.
class WidgetWindow : public Window {
 public:
  WidgetWindow() : Window({0, 0, 300, 200}, "widgets") {
    add_child(std::make_unique<widgets::TextView>(
        gfx::Rect{0, 0, 100, 50}, "editable", gfx::Rect{0, 0, 100, 50},
        ResizingMode{}, ViewFlags{ViewFlag::will_draw}));
    auto label = std::make_unique<widgets::TextView>(
        gfx::Rect{0, 60, 100, 110}, "label", gfx::Rect{0, 0, 100, 50},
        ResizingMode{}, ViewFlags{ViewFlag::will_draw});
    label->make_editable(false);
    label->make_selectable(false);
    add_child(std::move(label));
    auto* split = dynamic_cast<layout::SplitView*>(add_child(
        std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
    split->add_view(std::make_unique<View>("left", ViewFlags{}), 1.0F);
    split->add_view(std::make_unique<View>("right", ViewFlags{}), 1.0F);
    split->move_to({120, 0});
    split->resize_to(180, 100);
    split->layout(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_ask) {
      (void)message->send_reply(Message(msg_ask));
      return;
    }
    Window::message_received(message);
  }
};

TEST(CursorTest, TextAndSplitViewsShowTheirCursors) {
  // What is tested: The mouse over an editable text view, over one that is
  // neither editable nor selectable, over a pane of a horizontal split
  // view and over its splitter (in the middle: the panes share the 180
  // pixels).
  // Success criteria: As Haiku: the I-beam over text that can be
  // selected, the arrow over text that cannot; the arrow over a pane, the
  // east-west resize cursor over the splitter of a horizontal split view.
  // Why it matters: These cursors tell the user what the mouse can do.
  //
  // Given
  RunningCursors<WidgetWindow> app;

  // When / Then
  app.move({50, 25});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::i_beam));
  app.move({50, 85});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::system_default));
  app.move({130, 50});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::system_default));
  app.move({210, 50});
  EXPECT_EQ(app.shown(), system_cursor(StandardCursor::resize_east_west));
}

}  // namespace
