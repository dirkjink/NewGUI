/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The SDL platform's windows with SDL's offscreen video driver (set by
// CTest): what they do when asked, what they refuse there, and the
// platform's services beside them (file dialogs, the clipboard, the
// registry).

#include "running_app.hpp"
#include "support/fake_platform.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// SDL's window titled \a title, on the main thread; nullptr if none.
SDL_Window* sdl_window_titled(std::string_view title) {
  int count = 0;
  SDL_Window** list = SDL_GetWindows(&count);
  SDL_Window* found = nullptr;
  if (list != nullptr) {
    for (SDL_Window* window :
         std::span<SDL_Window* const>(list, static_cast<std::size_t>(count))) {
      const char* name = SDL_GetWindowTitle(window);
      if (name != nullptr && title == name) {
        found = window;
      }
    }
  }
  SDL_free(static_cast<void*>(list));
  return found;
}

// How many windows SDL has, on the main thread.
int sdl_window_count() {
  int count = 0;
  SDL_Window** list = SDL_GetWindows(&count);
  SDL_free(static_cast<void*>(list));
  return count;
}

// A window spec titled \a title at \a frame.
extension::WindowSpec spec_of(const char* title, gfx::Rect frame) {
  extension::WindowSpec spec;
  spec.title = title;
  spec.frame = frame;
  return spec;
}

// A looper of the test that records what reaches its handler, so that
// msg_quit_requested does not quit it.
class Recorder {
 public:
  Recorder()
      : record_(std::make_shared<LooperRecord>()), handler_("window", record_) {
    auto owned = std::make_unique<RecordingLooper>(record_);
    owned->add_handler(&handler_);
    // before the looper runs: afterwards only its thread may make a
    // messenger from one of its handlers
    target_ = Messenger(&handler_);
    looper_ = *Looper::run(std::move(owned));
  }

  ~Recorder() {
    (void)looper_.send_message(msg_quit_requested);
    EXPECT_TRUE(looper_.wait_for_looper_quit(5s).has_value());
  }

  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;
  Recorder(Recorder&&) = delete;
  Recorder& operator=(Recorder&&) = delete;

  Messenger target() { return target_; }
  LooperRecord& record() { return *record_; }

 private:
  std::shared_ptr<LooperRecord> record_;
  RecordingHandler handler_;
  Messenger target_;
  Messenger looper_;
};

TEST(SdlWindowTest, AWindowTakesItsTitlePlaceSizeAndTextArea) {
  // What is tested: SdlWindow::set_title(), move_to(), resize_to() and
  // set_text_input_area() of a window, asked from another thread; then
  // set_title() asked on the main thread.
  // Success criteria: SDL's window has the new title and size, and the
  // text input area and cursor asked for; frame() reports SDL's position
  // (the offscreen driver places windows itself) and the new size;
  // set_title() on the main thread takes effect before it returns.
  // Why it matters: Window::set_title(), move_to(), resize_to() and the
  // input method's candidate window reach the window system this way.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(
          spec_of("first", {10, 20, 110, 120}));
  window->show();

  // When
  window->set_title("renamed");
  window->move_to({30, 40});
  window->resize_to({200, 150});
  window->set_text_input_area({5.4F, 6, 25.6F, 16}, 3);
  struct Seen {
    std::array<int, 4> geometry{};
    std::array<int, 5> text_area{};
  };
  const Seen seen = app.on_main([] {
    Seen result;
    SDL_Window* found = sdl_window_titled("renamed");
    if (found != nullptr) {
      SDL_GetWindowPosition(found, result.geometry.data(), &result.geometry[1]);
      SDL_GetWindowSize(found, &result.geometry[2], &result.geometry[3]);
      SDL_Rect area{};
      int cursor = 0;
      (void)SDL_GetTextInputArea(found, &area, &cursor);
      result.text_area = {area.x, area.y, area.w, area.h, cursor};
    }
    return result;
  });
  const gfx::Rect frame = window->frame();
  const bool renamed_at_once = app.on_main([&] {
    window->set_title("on main");
    return sdl_window_titled("on main") != nullptr;
  });
  window.reset();

  // Then
  EXPECT_EQ(seen.geometry[2], 200);
  EXPECT_EQ(seen.geometry[3], 150);
  EXPECT_EQ(seen.text_area, (std::array<int, 5>{5, 6, 20, 10, 3}));
  EXPECT_EQ(frame, (gfx::Rect{static_cast<float>(seen.geometry[0]),
                              static_cast<float>(seen.geometry[1]),
                              static_cast<float>(seen.geometry[0] + 200),
                              static_cast<float>(seen.geometry[1] + 150)}));
  EXPECT_TRUE(renamed_at_once);
}

TEST(SdlWindowTest, ALimitOnOneSideLeavesTheOtherTheLargestSide) {
  // What is tested: SdlWindow::set_size_limits() of two windows: one with
  // a minimum of 50 × 0 and a maximum of 300 wide and unlimited high, one
  // with a maximum unlimited wide and 200 high.
  // Success criteria: SDL's window has a minimum of 50 × 0 (0 is no
  // limit); the side without a maximum gets 32767, the side with one keeps
  // it.
  // Why it matters: SDL tells X11's window manager 0 for the side without
  // a limit when the other has one, which window managers take as 0 (a
  // window that cannot grow); the largest side is no limit there.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  std::unique_ptr<extension::PlatformWindow> wide =
      *app.platform()->create_platform_window(
          spec_of("wide", {10, 20, 110, 120}));
  std::unique_ptr<extension::PlatformWindow> high =
      *app.platform()->create_platform_window(
          spec_of("high", {10, 20, 110, 120}));

  // When
  wide->set_size_limits({50, 0}, {300, layout::size_unlimited});
  high->set_size_limits({0, 0}, {layout::size_unlimited, 200});
  const auto limits = [&](const char* title) {
    return app.on_main([title] {
      std::array<int, 4> sizes{-1, -1, -1, -1};
      if (SDL_Window* found = sdl_window_titled(title)) {
        (void)SDL_GetWindowMinimumSize(found, sizes.data(), &sizes[1]);
        (void)SDL_GetWindowMaximumSize(found, &sizes[2], &sizes[3]);
      }
      return sizes;
    });
  };
  const std::array<int, 4> wide_limits = limits("wide");
  const std::array<int, 4> high_limits = limits("high");
  wide.reset();
  high.reset();

  // Then
  EXPECT_EQ(wide_limits, (std::array<int, 4>{50, 0, 300, 32767}));
  EXPECT_EQ(high_limits, (std::array<int, 4>{0, 0, 32767, 200}));
}

TEST(SdlWindowTest, AWindowHearsTheSizeTheWindowSystemGaveIt) {
  // What is tested: SdlWindow::resize_to() of a window whose maximum size
  // is 300 × 200 to 500 × 400, which SDL clamps; its events go to a
  // looper of the test.
  // Success criteria: The target gets msg_window_resized with the
  // size the window got, 300 × 200, and "be:scale" 1; frame() reports
  // that size.
  // Why it matters: A window system may refuse a size (GNOME's Mutter
  // refuses one larger than the screen); the window must lay out for the
  // size it has, not the one it asked for.
  //
  // Given
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  Recorder recorder;
  extension::WindowSpec spec = spec_of("clamped", {10, 20, 110, 120});
  spec.target = recorder.target();
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->set_size_limits({0, 0}, {300, 200});
  window->show();

  // When
  window->resize_to({500, 400});
  const bool heard = recorder.record().wait_for_entry(
      "window:" + std::to_string(msg_window_resized), 1);
  const gfx::Rect frame = window->frame();
  window.reset();

  // Then
  EXPECT_TRUE(heard);
  EXPECT_EQ(frame.width(), 300);
  EXPECT_EQ(frame.height(), 200);
}

TEST(SdlWindowTest, WhatTheDriverCannotDoIsRefusedOrLeftAlone) {
  // What is tested: With the offscreen driver: send_behind() of all and of
  // another window, of the window itself and of a window of another
  // platform; can_drag_to_system() and start_system_drag();
  // has_system_menu_bar(), set_system_menu_bar(), set_materials(),
  // set_decorated(), set_always_on_top(), minimize() and activate();
  // has_materials() and has_transparent_windows() of the platform; a popup
  // whose parent is no SDL window, and one of an SDL window.
  // Success criteria: send_behind() is not_supported for all and for
  // another window, invalid_argument for itself and for a foreign window;
  // drags to the system are not_supported; there is no system menu bar,
  // no materials and no transparent windows; the window keeps its frame
  // through the rest; the popup without an SDL parent is invalid_argument,
  // the other one fails as the driver has no popups (or works where it
  // has).
  // Why it matters: Without a window system that can, the toolkit falls
  // back (its own menu bar, a drag inside the application, an opaque
  // frame) only when the platform says so instead of pretending.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(
          spec_of("plain", {10, 20, 110, 120}));
  const std::unique_ptr<extension::PlatformWindow> other =
      *app.platform()->create_platform_window(
          spec_of("other", {30, 40, 130, 140}));
  window->show();
  FakeWindow foreign(spec_of("foreign", {0, 0, 10, 10}), 1.0F);
  extension::WindowSpec foreign_popup = spec_of("menu", {0, 0, 10, 10});
  foreign_popup.popup = true;
  foreign_popup.parent = &foreign;
  extension::WindowSpec popup = foreign_popup;
  popup.parent = window.get();

  // When
  const auto behind_all = window->send_behind(nullptr);
  const auto behind_other = window->send_behind(other.get());
  const auto behind_itself = window->send_behind(window.get());
  const auto behind_foreign = window->send_behind(&foreign);
  const bool drags = window->can_drag_to_system();
  const auto drag = window->start_system_drag(
      {{.type = "text/plain", .data = {std::byte{'x'}}}});
  window->set_system_menu_bar({{.id = 1, .label = "File"}});
  window->set_materials({{.rect = {0, 0, 10, 10}, .radius = 4}});
  window->set_decorated(false);
  window->set_always_on_top(true);
  window->minimize(true);
  window->minimize(false);
  window->activate();
  window->set_decorated(true);
  window->set_always_on_top(false);
  const auto foreign_made =
      app.platform()->create_platform_window(foreign_popup);
  const auto popup_made = app.platform()->create_platform_window(popup);
  const gfx::Rect frame = window->frame();
  const bool flags_back = app.on_main([] {
    SDL_Window* found = sdl_window_titled("plain");
    return found != nullptr &&
           (SDL_GetWindowFlags(found) &
            (SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALWAYS_ON_TOP)) == 0;
  });

  // Then
  ASSERT_FALSE(behind_all.has_value());
  EXPECT_EQ(behind_all.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(behind_other.has_value());
  EXPECT_EQ(behind_other.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(behind_itself.has_value());
  EXPECT_EQ(behind_itself.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(behind_foreign.has_value());
  EXPECT_EQ(behind_foreign.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(drags);
  ASSERT_FALSE(drag.has_value());
  EXPECT_EQ(drag.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(window->has_system_menu_bar());
  EXPECT_FALSE(app.platform()->has_materials());
  EXPECT_FALSE(app.platform()->has_transparent_windows());
  EXPECT_EQ(frame, (gfx::Rect{10, 20, 110, 120}));
  EXPECT_TRUE(flags_back);
  ASSERT_FALSE(foreign_made.has_value());
  EXPECT_EQ(foreign_made.error().code, ErrorCode::invalid_argument);
  if (!popup_made.has_value()) {
    EXPECT_EQ(popup_made.error().code, ErrorCode::not_supported);
  }
}

TEST(SdlWindowTest, ATransparentWindowTakesTheMouseOnlyInItsInput) {
  // What is tested: SdlWindow::set_frame_layout() of a transparent window
  // of 100 × 80 with the input area {10, 10, 90, 70} (a frame within its
  // shadow), then with an input area covering the window, then with none;
  // and of an opaque window with an input area.
  // Success criteria: With the offscreen driver SDL's window shape takes
  // the mouse (skipped on macOS): after the first layout the shape is opaque
  // inside the input area and clear in the shadow; with the whole window or no
  // input area the window has no shape again; the opaque window gets no shape.
  // Why it matters: A click on a frame's shadow must reach the window
  // below it (specification 18.16), and a window without a shadow must
  // take every click.
  //
  // Given
#if LIBNGUI_IS(OS_MACOS)
  GTEST_SKIP() << "macOS takes the input area natively, not as SDL's shape";
#endif
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec = spec_of("shadowed", {10, 20, 110, 100});
  spec.transparent = true;
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  std::unique_ptr<extension::PlatformWindow> opaque =
      *app.platform()->create_platform_window(
          spec_of("opaque", {10, 20, 110, 100}));
  extension::WindowFrameLayout layout;
  layout.input = {{10, 10, 90, 70}};
  // alpha of the shape at two points, -1 without a shape
  const auto shape_of = [&](const char* title) {
    return app.on_main([title] {
      std::array<int, 2> alpha{-1, -1};
      SDL_Window* found = sdl_window_titled(title);
      auto* shape = found != nullptr
                        ? static_cast<SDL_Surface*>(SDL_GetPointerProperty(
                              SDL_GetWindowProperties(found),
                              SDL_PROP_WINDOW_SHAPE_POINTER, nullptr))
                        : nullptr;
      if (shape != nullptr) {
        std::array<Uint8, 4> rgba{};
        (void)SDL_ReadSurfacePixel(shape, 50, 40, rgba.data(), &rgba[1],
                                   &rgba[2], &rgba[3]);
        alpha[0] = rgba[3];
        (void)SDL_ReadSurfacePixel(shape, 2, 2, rgba.data(), &rgba[1], &rgba[2],
                                   &rgba[3]);
        alpha[1] = rgba[3];
      }
      return alpha;
    });
  };

  // When
  window->set_frame_layout(layout);
  const std::array<int, 2> shaped = shape_of("shadowed");
  layout.input = {{0, 0, 100, 80}};
  window->set_frame_layout(layout);
  const std::array<int, 2> whole = shape_of("shadowed");
  layout.input.clear();
  window->set_frame_layout(layout);
  const std::array<int, 2> none = shape_of("shadowed");
  layout.input = {{10, 10, 90, 70}};
  opaque->set_frame_layout(layout);
  const std::array<int, 2> opaque_shape = shape_of("opaque");
  window.reset();
  opaque.reset();

  // Then
  EXPECT_EQ(shaped, (std::array<int, 2>{255, 0}));
  EXPECT_EQ(whole, (std::array<int, 2>{-1, -1}));
  EXPECT_EQ(none, (std::array<int, 2>{-1, -1}));
  EXPECT_EQ(opaque_shape, (std::array<int, 2>{-1, -1}));
}

TEST(SdlWindowTest, WorkQueuedForAWindowClosedMeanwhileDoesNothing) {
  // What is tested: A window closed on the main thread while work for it,
  // asked from another thread before, still waits there: set_title(),
  // show(), hide(), move_to(), resize_to(), set_size_limits(),
  // set_text_input_area(), activate(), clear_composition(),
  // set_decorated(), set_always_on_top(), minimize() and
  // set_frame_layout().
  // Success criteria: The work runs after the window is gone without
  // touching it: SDL has no window afterwards and the platform still
  // serves the next request.
  // Why it matters: A window closes on its own thread while others still
  // move or resize it; the late work must not use the freed SDL window.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(
          spec_of("closing", {10, 20, 110, 120}));
  std::promise<void> queued;
  const std::shared_future<void> all_queued = queued.get_future().share();
  std::promise<void> closed;

  // When
  // the main thread waits until the work is queued behind it, then closes
  // the window before it gets to that work
  app.platform()->run_on_main_thread([&window, all_queued, &closed] {
    all_queued.wait();
    window.reset();
    closed.set_value();
  });
  extension::PlatformWindow* raw = window.get();
  raw->set_title("late");
  raw->show();
  raw->hide();
  raw->move_to({50, 60});
  raw->resize_to({70, 80});
  raw->set_size_limits({10, 10}, {500, 500});
  raw->set_text_input_area({1, 2, 3, 4}, 0);
  raw->activate();
  raw->clear_composition();
  raw->set_decorated(false);
  raw->set_always_on_top(true);
  raw->minimize(true);
  extension::WindowFrameLayout layout;
  layout.input = {{1, 1, 5, 5}};
  raw->set_frame_layout(layout);
  queued.set_value();
  closed.get_future().wait();
  const int windows = app.on_main([] { return sdl_window_count(); });
  auto next =
      app.platform()->create_platform_window(spec_of("next", {0, 0, 10, 10}));

  // Then
  EXPECT_EQ(window, nullptr);
  EXPECT_EQ(windows, 0);
  EXPECT_TRUE(next.has_value());
}

TEST(SdlWindowTest, FileDialogsWithoutADriverAnswerWithAnError) {
  // What is tested: SdlPlatform::show_file_dialog() without a callback;
  // and an open, a save and a folder dialog, each with filters, a parent
  // window, a location, a title and button labels, while SDL has no file
  // dialog driver (SDL_HINT_FILE_DIALOG_DRIVER names none).
  // Success criteria: Without a callback it fails with invalid_argument;
  // each dialog's callback gets io_error, once.
  // Why it matters: A program whose system has no file dialog (no portal,
  // no zenity) must hear so, not wait for an answer that never comes.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  app.on_main([] { (void)SDL_SetHint(SDL_HINT_FILE_DIALOG_DRIVER, "none"); });
  std::unique_ptr<extension::PlatformWindow> parent =
      *app.platform()->create_platform_window(
          spec_of("parent", {10, 20, 110, 120}));
  extension::FileDialogSpec spec;
  spec.title = "Choose";
  spec.accept_label = "Take";
  spec.cancel_label = "Leave";
  spec.location = "/tmp";
  spec.filters = {{"Text", "txt"}, {"Images", "png;jpg"}};
  spec.many = true;
  spec.parent = parent.get();
  using Kind = extension::FileDialogSpec::Kind;

  // When
  const auto without_callback = app.platform()->show_file_dialog(spec, {});
  std::vector<std::optional<ErrorCode>> answers;
  for (const Kind kind : {Kind::open, Kind::save, Kind::folder}) {
    spec.kind = kind;
    std::promise<std::optional<ErrorCode>> answered;
    auto answer = answered.get_future();
    const auto shown = app.platform()->show_file_dialog(
        spec, [&answered](const extension::FileDialogResult& result) {
          answered.set_value(result.has_value()
                                 ? std::nullopt
                                 : std::optional(result.error().code));
        });
    ASSERT_TRUE(shown.has_value());
    ASSERT_EQ(answer.wait_for(5s), std::future_status::ready);
    answers.push_back(answer.get());
  }
  parent.reset();

  // Then
  ASSERT_FALSE(without_callback.has_value());
  EXPECT_EQ(without_callback.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(answers,
            (std::vector<std::optional<ErrorCode>>(3, ErrorCode::io_error)));
}

TEST(SdlWindowTest, TheClipboardCanBeEmptiedAndOffersOnlyWhatItHolds) {
  // What is tested: SdlPlatform::set_clipboard() with "text/plain" and
  // "application/x-ngui-test", then SDL asked for "image/png", which it
  // does not hold; then set_clipboard() with nothing, and clipboard().
  // Success criteria: SDL gets no data for "image/png" while the other
  // two types are there; after the empty set_clipboard() SDL holds no
  // text and clipboard() returns nothing.
  // Why it matters: Another program asking for a type the application did
  // not copy must get none, and Clipboard::clear() and commit() must empty
  // the system's clipboard.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  const auto bytes = [](std::string_view text) {
    const auto view = std::as_bytes(std::span(text.data(), text.size()));
    return std::vector<std::byte>(view.begin(), view.end());
  };
  ASSERT_TRUE(app.platform()
                  ->set_clipboard({{"text/plain", bytes("text")},
                                   {"application/x-ngui-test", bytes("data")}})
                  .has_value());

  // When
  const auto [png, test] = app.on_main([] {
    std::size_t size = 0;
    void* data = SDL_GetClipboardData("image/png", &size);
    const bool has_png = data != nullptr;
    SDL_free(data);
    data = SDL_GetClipboardData("application/x-ngui-test", &size);
    const std::size_t test_size = data != nullptr ? size : 0;
    SDL_free(data);
    return std::pair{has_png, test_size};
  });
  const auto cleared = app.platform()->set_clipboard({});
  const bool has_text = app.on_main([] { return SDL_HasClipboardText(); });
  const auto read = app.platform()->clipboard();

  // Then
  EXPECT_FALSE(png);
  EXPECT_EQ(test, 4U);
  EXPECT_TRUE(cleared.has_value());
  EXPECT_FALSE(has_text);
  ASSERT_TRUE(read.has_value());
  EXPECT_TRUE(read->empty());
}

TEST(SdlWindowTest, TheRegistryMakesTheSdlPlatformOrTellsWhyNot) {
  // What is tested: SdlPlatform::add_to_registry() into a registry of the
  // test, twice; create("sdl3") from it with SDL's video driver hint
  // naming a driver that does not exist, then with the offscreen driver.
  // Success criteria: The first add puts "sdl3" in, the second is refused;
  // with the unknown driver create() fails with not_supported and SDL's
  // reason; with the offscreen driver it makes a platform named "sdl3".
  // Why it matters: Programs choose the SDL platform by name or priority;
  // without a usable display they must learn why it did not start.
  //
  // Given
  PlatformRegistry registry;
  const bool added = SdlPlatform::add_to_registry(registry, 5).has_value();
  const bool added_again =
      SdlPlatform::add_to_registry(registry, 5).has_value();

  // When
  // a hint of the program outranks CTest's SDL_VIDEODRIVER
  (void)SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "no-such-driver",
                                SDL_HINT_OVERRIDE);
  const auto broken = registry.create("sdl3");
  (void)SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
  std::string name;
  if (auto made = registry.create("sdl3"); made.has_value()) {
    name = (*made)->name();
  }

  // Then
  EXPECT_TRUE(added);
  EXPECT_FALSE(added_again);
  EXPECT_EQ(registry.names(), (std::vector<std::string>{"sdl3"}));
  ASSERT_FALSE(broken.has_value());
  EXPECT_EQ(broken.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(broken.error().message.starts_with("SDL: "));
  EXPECT_EQ(name, "sdl3");
}

#if LIBNGUI_IS(OS_LINUX)
TEST(SdlWindowTest, NotificationsWithoutASessionBusFail) {
  // What is tested: SdlPlatform::show_notification() with
  // DBUS_SESSION_BUS_ADDRESS naming a bus that does not exist (Linux).
  // Success criteria: It fails, and again when asked a second time (no
  // connection was kept).
  // Why it matters: Without a desktop's notification server the
  // application hears that its notification was not shown and can tell
  // the user otherwise.
  //
  // Given
  const ScopedEnvironment bus("DBUS_SESSION_BUS_ADDRESS",
                              "unix:path=/nonexistent/ngui-test-bus");
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::NotificationSpec spec;
  spec.title = "Done";
  spec.content = "The build finished.";

  // When
  const auto first = app.platform()->show_notification(spec);
  const auto second = app.platform()->show_notification(spec);

  // Then
  EXPECT_FALSE(first.has_value());
  EXPECT_FALSE(second.has_value());
}
#endif

TEST(SdlWindowTest, TypedTextOutlivesTheWorkThatRunsBeforeItIsDelivered) {
  // What is tested: A window of the platform; a text input event put into
  // SDL's queue whose text is memory of the test, and work queued for the
  // main thread that overwrites that memory. The work is queued so that
  // the main thread runs it after it took the event from SDL and before
  // it translates it.
  // Success criteria: The window's target gets one msg_key_down whose
  // bytes are the text as it was when the event was taken ("first"), not
  // what the work wrote ("LATER").
  // Why it matters: The text of SDL's events is SDL's temporary memory,
  // freed the next time SDL pumps events. Queued work runs between taking
  // and translating a batch, and work that pumps (a native dialog, a wait
  // for a window) would leave the batch pointing at freed memory; the
  // test's own memory stands in for it, since freed memory cannot be read
  // back.
  //
  // Given
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  struct Typed {
    std::mutex lock;
    std::vector<std::string> bytes;
  };
  const auto typed = std::make_shared<Typed>();
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  owned->action = [typed](Message& message) {
    if (message.what == msg_key_down) {
      const std::scoped_lock guard(typed->lock);
      typed->bytes.emplace_back(message.get_string("bytes", ""));
    }
  };
  const Messenger target = *Looper::run(std::move(owned));
  extension::WindowSpec spec = spec_of("typing", {10, 20, 110, 120});
  spec.target = target;
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const auto text = std::make_shared<std::array<char, 6>>();
  std::ranges::copy(std::string_view("first"), text->begin());

  // When
  // The first work puts the event into SDL's queue; each work after it
  // overwrites the text once the main thread has taken the event. A work
  // that has not done so waits until the next one is queued behind it:
  // the main thread then runs that one in its next look at the queue,
  // which comes after it took the events and before it translates them.
  bool written = false;
  std::shared_ptr<std::promise<void>> release_previous;
  for (int attempt = 0; attempt < 8 && !written; attempt++) {
    const auto reported = std::make_shared<std::promise<bool>>();
    const auto next_queued = std::make_shared<std::promise<void>>();
    app.platform()->run_on_main_thread([attempt, text, reported, next_queued] {
      bool done = false;
      if (attempt == 0) {
        SDL_Event event{};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.windowID = SDL_GetWindowID(sdl_window_titled("typing"));
        event.text.text = text->data();
        (void)SDL_PushEvent(&event);
      } else if (!SDL_HasEvent(SDL_EVENT_TEXT_INPUT)) {
        std::ranges::copy(std::string_view("LATER"), text->begin());
        done = true;
      }
      reported->set_value(done);
      if (!done) {
        next_queued->get_future().wait();
      }
    });
    if (release_previous != nullptr) {
      release_previous->set_value();
    }
    release_previous = next_queued;
    written = reported->get_future().get();
  }
  if (!written) {
    release_previous->set_value();
  }
  const bool arrived =
      record->wait_for_entry("looper:" + std::to_string(msg_key_down), 1);
  window.reset();
  (void)target.send_message(msg_quit_requested);
  EXPECT_TRUE(target.wait_for_looper_quit(5s).has_value());
  // The looper notes a message before its action runs: the bytes are read
  // once the looper has quit, when the action for the key is done.
  std::vector<std::string> bytes;
  {
    const std::scoped_lock guard(typed->lock);
    bytes = typed->bytes;
  }

  // Then
  EXPECT_TRUE(written);
  EXPECT_TRUE(arrived);
  EXPECT_EQ(bytes, (std::vector<std::string>{"first"}));
}

TEST(SdlWindowTest, AScreenChangeLeavesWindowsOnTheSameScreenAlone) {
  // What is tested: SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED put into SDL's
  // queue while a window of the platform is open on the offscreen
  // driver's only screen, whose scale did not change.
  // Success criteria: The window's target gets no msg_screen_changed; a
  // close request pushed after it still arrives.
  // Why it matters: Windows relayout for a new screen only when theirs
  // changed; an event of the system about displays alone must not make
  // every window draw anew.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  Recorder recorder;
  extension::WindowSpec spec = spec_of("steady", {10, 20, 110, 120});
  spec.target = recorder.target();
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();

  // When
  app.on_main([] {
    SDL_Event changed{};
    changed.type = SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED;
    changed.display.displayID = SDL_GetPrimaryDisplay();
    (void)SDL_PushEvent(&changed);
    SDL_Event close{};
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = SDL_GetWindowID(sdl_window_titled("steady"));
    (void)SDL_PushEvent(&close);
  });
  const bool closed = recorder.record().wait_for_entry(
      "window:" + std::to_string(msg_quit_requested), 1);
  const std::vector<std::string> received = recorder.record().all_received();
  window.reset();

  // Then
  EXPECT_TRUE(closed);
  EXPECT_EQ(std::count(received.begin(), received.end(),
                       "window:" + std::to_string(msg_screen_changed)),
            0);
}

TEST(SdlWindowTest, FramesPresentedWhileTheMainThreadIsBusyShowTogether) {
  // What is tested: A window of 20 × 10 on the offscreen driver; while the
  // main thread is busy, a red frame presented whole, then a frame whose
  // left half is blue presented with only that half dirty; then
  // clear_composition() and outer_frame().
  // Success criteria: Both presents succeed; once the main thread shows
  // them, the window's surface is blue on the left and red on the right;
  // clear_composition() leaves the window shown; outer_frame() is empty,
  // as the offscreen driver has no frame of the window system.
  // Why it matters: A window draws faster than the main thread shows;
  // its frames must not queue up, and no dirty area of an earlier frame
  // may be lost.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(
          spec_of("busy", {10, 20, 30, 30}));
  window->show();
  const auto frame_of = [](std::array<std::uint8_t, 4> left,
                           std::array<std::uint8_t, 4> right) {
    std::vector<std::byte> bytes(std::size_t{20} * 10 * 4);
    for (std::size_t i = 0; i < 200; i++) {
      const std::array<std::uint8_t, 4>& color = i % 20 < 10 ? left : right;
      for (std::size_t c = 0; c < 4; c++) {
        bytes.at((i * 4) + c) = static_cast<std::byte>(color.at(c));
      }
    }
    return bytes;
  };
  // BGRA
  const std::array<std::uint8_t, 4> red = {0, 0, 255, 255};
  const std::array<std::uint8_t, 4> blue = {255, 0, 0, 255};
  const std::vector<std::byte> all_red = frame_of(red, red);
  const std::vector<std::byte> blue_left = frame_of(blue, red);
  const std::array<gfx::IntRect, 1> whole = {
      {{.x0 = 0, .y0 = 0, .x1 = 20, .y1 = 10}}};
  const std::array<gfx::IntRect, 1> left = {
      {{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}}};
  const auto pixels_of = [](const std::vector<std::byte>& bytes) {
    return gfx::extension::CpuPixels{
        .width = 20,
        .height = 10,
        .stride = 80,
        .format = gfx::extension::PixelFormat::bgra8_premul,
        .bytes = bytes};
  };

  // When
  std::promise<void> release;
  const std::shared_future<void> released = release.get_future().share();
  app.platform()->run_on_main_thread([released] { released.wait(); });
  const auto first = window->present(pixels_of(all_red), whole);
  const auto second = window->present(pixels_of(blue_left), left);
  release.set_value();
  window->clear_composition();
  const std::array<int, 2> shown = app.on_main([] {
    std::array<int, 2> blues{-1, -1};  // blue on the left, red on the right
    SDL_Window* found = sdl_window_titled("busy");
    SDL_Surface* surface =
        found != nullptr ? SDL_GetWindowSurface(found) : nullptr;
    if (surface != nullptr) {
      std::array<Uint8, 4> rgba{};
      (void)SDL_ReadSurfacePixel(surface, 5, 5, rgba.data(), &rgba[1], &rgba[2],
                                 &rgba[3]);
      blues[0] = rgba[2];
      (void)SDL_ReadSurfacePixel(surface, 15, 5, rgba.data(), &rgba[1],
                                 &rgba[2], &rgba[3]);
      // the right half's red
      blues[1] = rgba[0];
    }
    return blues;
  });
  const bool still_shown = app.on_main([] {
    SDL_Window* found = sdl_window_titled("busy");
    return found != nullptr &&
           (SDL_GetWindowFlags(found) & SDL_WINDOW_HIDDEN) == 0;
  });
  const std::optional<gfx::Rect> outer = window->outer_frame();
  window.reset();

  // Then
  EXPECT_TRUE(first.has_value());
  EXPECT_TRUE(second.has_value());
  EXPECT_EQ(shown, (std::array<int, 2>{255, 255}));
  EXPECT_TRUE(still_shown);
  EXPECT_FALSE(outer.has_value());
}

}  // namespace
