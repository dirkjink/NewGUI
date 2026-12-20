/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "running_app.hpp"
#include "support/bytes.hpp"
#include "support/recording_looper.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/autolock.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/locker.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <future>
#include <initializer_list>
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
using namespace ngui::platform;
using namespace ngui::test;

// SDL's windows, on the main thread.
std::vector<SDL_Window*> sdl_windows() {
  int count = 0;
  SDL_Window** list = SDL_GetWindows(&count);
  std::vector<SDL_Window*> windows;
  if (list != nullptr) {
    const std::span<SDL_Window* const> all(list,
                                           static_cast<std::size_t>(count));
    windows.assign(all.begin(), all.end());
  }
  SDL_free(static_cast<void*>(list));
  return windows;
}
using namespace std::chrono_literals;

TEST(SdlPlatformTest, ItRunsWithoutADisplay) {
  // What is tested: SdlPlatform with SDL's offscreen video driver (set by
  // CTest), on the main thread of a running application; displays() from
  // another thread.
  // Success criteria: The platform starts with the driver "offscreen"; it
  // reports at least one screen, the primary one first.
  // Why it matters: The tests of the platform and later of windows run
  // in CI without a display (specification 20.1).
  //
  // Given
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);

  // When
  const std::vector<extension::DisplayInfo> displays =
      app.platform()->displays();

  // Then
  EXPECT_EQ(app.platform()->name(), "sdl3");
  EXPECT_EQ(app.platform()->video_driver(), "offscreen");
  ASSERT_FALSE(displays.empty());
  EXPECT_TRUE(displays.front().primary);
  EXPECT_GT(displays.front().frame.width(), 0);
}

TEST(SdlPlatformTest, WithoutAScreenReaderWindowsPassNoTree) {
  // What is tested: A window of the platform (with AccessKit's adapter
  // where the build has it) while no assistive technology listens: no
  // D-Bus session in the CI on Linux, the offscreen driver's window
  // without a native handle on Windows; update_accessibility() of a tree
  // anyway; the window closed.
  // Success criteria: is_accessibility_active() is false; neither the
  // update nor closing the window fails or blocks.
  // Why it matters: Without a screen reader the toolkit builds no trees,
  // and the adapter never stands in the way.
  //
  // Given
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "quiet";
  spec.frame = {10, 20, 110, 120};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  accessibility::AccessibleTree tree;
  accessibility::AccessibleNode root;
  root.id = 1;
  root.info.role = accessibility::AccessibleRole::window;
  root.info.name = "quiet";
  tree.nodes.push_back(root);
  tree.focus = 1;

  // When
  window->show();
  const bool active = window->is_accessibility_active();
  window->update_accessibility(tree);
  window.reset();

  // Then
  EXPECT_FALSE(active);
  EXPECT_EQ(window, nullptr);
}

TEST(SdlPlatformTest, WindowsShowWhatIsPresented) {
  // What is tested: A window created from another thread, its geometry,
  // present() of a red frame and then of a blue area in it, read back
  // from SDL's window surface; and the close button, pushed as an SDL
  // event.
  // Success criteria: The window has the frame of its spec at scale 1;
  // after the first present the surface is red, after the second the
  // dirty area is blue and the rest stays red; the close button reaches
  // the window's target as msg_quit_requested.
  // Why it matters: This is the path of every frame (specification 12:
  // CPU surface, presenter, window) and of the window's events.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  // The events go to a handler, not to the looper itself: msg_quit_requested
  // to a looper would quit it.
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("window", record);
  owned->add_handler(&handler);
  extension::WindowSpec spec;
  spec.title = "test";
  spec.frame = {10, 20, 40, 30};
  spec.target = Messenger(&handler);
  const Messenger looper = *Looper::run(std::move(owned));
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const std::int32_t width = 30;
  const std::int32_t height = 10;
  const auto frame = [&](std::uint8_t b, std::uint8_t g, std::uint8_t r) {
    std::vector<std::byte> pixels(static_cast<std::size_t>(width * height * 4));
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
      pixels[i] = std::byte{b};
      pixels[i + 1] = std::byte{g};
      pixels[i + 2] = std::byte{r};
      pixels[i + 3] = std::byte{255};
    }
    return pixels;
  };
  // The SDL window behind it: the only one there is.
  const auto sdl_window = [] {
    const std::vector<SDL_Window*> windows = sdl_windows();
    return windows.empty() ? nullptr : windows.front();
  };
  const auto pixel_at = [&](int x, int y) {
    return app.on_main([&] {
      SDL_Window* shown = sdl_window();
      SDL_Surface* surface =
          shown != nullptr ? SDL_GetWindowSurface(shown) : nullptr;
      std::array<std::uint8_t, 3> rgb{};
      if (surface != nullptr) {
        SDL_ReadSurfacePixel(surface, x, y, rgb.data(), &rgb[1], &rgb[2],
                             nullptr);
      }
      return rgb;
    });
  };

  // When
  const std::vector<std::byte> red = frame(0, 0, 255);
  const std::array<gfx::IntRect, 1> all = {
      {{.x0 = 0, .y0 = 0, .x1 = width, .y1 = height}}};
  ASSERT_TRUE(window
                  ->present({width, height, static_cast<std::size_t>(width) * 4,
                             gfx::extension::PixelFormat::bgra8_premul, red},
                            all)
                  .has_value());
  const auto first = pixel_at(5, 5);
  const std::vector<std::byte> blue = frame(255, 0, 0);
  const std::array<gfx::IntRect, 1> part = {
      {{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}}};
  ASSERT_TRUE(window
                  ->present({width, height, static_cast<std::size_t>(width) * 4,
                             gfx::extension::PixelFormat::bgra8_premul, blue},
                            part)
                  .has_value());
  const auto inside = pixel_at(5, 5);
  const auto outside = pixel_at(20, 5);
  app.on_main([&] {
    SDL_Event close{};
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = SDL_GetWindowID(sdl_window());
    SDL_PushEvent(&close);
    return 0;
  });
  const bool closed =
      record->wait_for_entry("window:" + std::to_string(msg_quit_requested), 1);

  // Then
  EXPECT_EQ(window->frame(), (gfx::Rect{10, 20, 40, 30}));
  EXPECT_EQ(window->scale(), 1);
  EXPECT_EQ(first, (std::array<std::uint8_t, 3>{255, 0, 0}));
  EXPECT_EQ(inside, (std::array<std::uint8_t, 3>{0, 0, 255}));
  EXPECT_EQ(outside, (std::array<std::uint8_t, 3>{255, 0, 0}));
  EXPECT_TRUE(closed);
  window.reset();
  (void)looper.send_message(msg_quit_requested);
  (void)looper.wait_for_looper_quit(5s);
}

TEST(SdlPlatformTest, WindowsHaveTheirSurfaceBeforeTheyShow) {
  // What is tested: A window of the platform right after
  // create_platform_window(), before show(): its SDL window and SDL's window
  // surface. Success criteria: The SDL window is still hidden and already has
  // its surface (SDL_WindowHasSurface()).
  // Why it matters: SDL may back the
  // surface with an OpenGL renderer and make the window anew for it
  // (SDL_RecreateWindow()), which hides and shows a shown window: it lost the
  // focus for a moment, and a window that closes when it loses the focus closed
  // right after it opened.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "hidden";
  spec.frame = {10, 20, 110, 120};

  // When
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  const auto [hidden, has_surface] = app.on_main([] {
    const std::vector<SDL_Window*> windows = sdl_windows();
    SDL_Window* found = windows.empty() ? nullptr : windows.front();
    return std::pair<bool, bool>{
        found != nullptr &&
            (SDL_GetWindowFlags(found) & SDL_WINDOW_HIDDEN) != 0,
        found != nullptr && SDL_WindowHasSurface(found)};
  });

  // Then
  EXPECT_TRUE(hidden);
  EXPECT_TRUE(has_surface);
  window.reset();
}

TEST(SdlPlatformTest, PopupsArePlacedRelativeToTheirParent) {
  // What is tested: A window at (10, 20, 40, 30) and a popup of it at
  // (25, 35, 45, 45) on the desktop, created from another thread; the
  // popup moved to (30, 40).
  // Success criteria: SDL makes the popup a popup menu window whose
  // parent is the window, 15 pixels right of and below the window's
  // content area (SDL places popups relative to their parent); its frame
  // is reported on the desktop. Moved, it is at (20, 20) relative to the
  // window and at (30, 40, 50, 50) on the desktop.
  // Why it matters: Menus are popups of their window, also under
  // Wayland, where only relative placement exists.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "test";
  spec.frame = {10, 20, 40, 30};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  extension::WindowSpec popup_spec;
  popup_spec.frame = {25, 35, 45, 45};
  popup_spec.parent = window.get();
  popup_spec.popup = true;
  popup_spec.decorated = false;
  popup_spec.resizable = false;

  // When
  auto created = app.platform()->create_platform_window(popup_spec);
  if (!created.has_value()) {
    GTEST_SKIP() << "the video driver has no popups: "
                 << created.error().message;
  }
  std::unique_ptr<extension::PlatformWindow> popup = std::move(*created);
  const gfx::Rect frame = popup->frame();
  const auto sdl_state = [&] {
    return app.on_main([] {
      SDL_Window* found = nullptr;
      for (SDL_Window* window : sdl_windows()) {
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_POPUP_MENU) != 0) {
          found = window;
        }
      }
      std::array<int, 3> state{-1, -1, 0};
      if (found != nullptr) {
        SDL_GetWindowPosition(found, state.data(), &state[1]);
        state[2] = SDL_GetWindowParent(found) != nullptr ? 1 : 0;
      }
      return state;
    });
  };
  const std::array<int, 3> before = sdl_state();
  popup->move_to({30, 40});
  const std::array<int, 3> after = sdl_state();
  const gfx::Rect moved_frame = popup->frame();
  popup.reset();
  window.reset();

  // Then
  EXPECT_EQ(frame, (gfx::Rect{25, 35, 45, 45}));
  EXPECT_EQ(before, (std::array<int, 3>{15, 15, 1}));
  EXPECT_EQ(after, (std::array<int, 3>{20, 20, 1}));
  EXPECT_EQ(moved_frame, (gfx::Rect{30, 40, 50, 50}));
}

TEST(SdlPlatformTest, TheSystemClipboardIsSdls) {
  // What is tested: The system clipboard of an application with the SDL
  // platform: "text/plain" "Grüße" committed; then plain text set through
  // SDL itself; then text and "application/x-ngui-test" committed
  // together.
  // Success criteria: SDL's clipboard text is what was committed, and
  // Clipboard reads back text SDL set; data of other MIME types travels
  // with the text and comes back as committed.
  // Why it matters: Copy and paste between NewGUI and other applications
  // go through the window system's clipboard.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  Clipboard& clipboard = Clipboard::system();
  const auto commit =
      [&](std::initializer_list<std::pair<const char*, std::string_view>>
              items) {
        ASSERT_TRUE(clipboard.lock());
        ASSERT_TRUE(clipboard.clear().has_value());
        for (const auto& [mime, data] : items) {
          ASSERT_TRUE(
              clipboard.data()
                  ->add_data(mime, TypeCode::mime,
                             std::as_bytes(std::span(data.data(), data.size())))
                  .has_value());
        }
        ASSERT_TRUE(clipboard.commit().has_value());
        clipboard.unlock();
      };
  const auto read = [&](const char* mime) {
    std::string text;
    if (clipboard.lock()) {
      if (auto data = clipboard.data()->find_data(mime, TypeCode::mime)) {
        text.assign(ngui::test::byte_pointer<char>(data->data()), data->size());
      }
      clipboard.unlock();
    }
    return text;
  };

  // When
  commit({{"text/plain",
           "Gr\xC3\xBC\xC3\x9F"
           "e"}});
  const std::string sdl_text = app.on_main([] {
    char* text = SDL_GetClipboardText();
    std::string copy = text != nullptr ? text : "";
    SDL_free(text);
    return copy;
  });
  app.on_main([] { (void)SDL_SetClipboardText("from SDL"); });
  const std::string from_sdl = read("text/plain");
  commit({{"text/plain", "both"}, {"application/x-ngui-test", "data"}});
  const std::string both_text = read("text/plain");
  const std::string both_data = read("application/x-ngui-test");

  // Then
  EXPECT_EQ(sdl_text,
            "Gr\xC3\xBC\xC3\x9F"
            "e");
  EXPECT_EQ(from_sdl, "from SDL");
  EXPECT_EQ(both_text, "both");
  EXPECT_EQ(both_data, "data");
}

// SDL's allocator with one size it cannot allocate (0: none), set while the
// object lives. Its functions hand everything else to the allocator SDL had,
// so memory of either frees with either.
class FailingSdlAllocator {
 public:
  FailingSdlAllocator() {
    SDL_GetMemoryFunctions(&original().malloc, &original().calloc,
                           &original().realloc, &original().free);
    (void)SDL_SetMemoryFunctions(
        [](std::size_t size) -> void* {
          return size == failing_size() ? nullptr : original().malloc(size);
        },
        original().calloc, original().realloc, original().free);
  }
  ~FailingSdlAllocator() {
    failing_size() = 0;
    (void)SDL_SetMemoryFunctions(original().malloc, original().calloc,
                                 original().realloc, original().free);
  }
  FailingSdlAllocator(const FailingSdlAllocator&) = delete;
  FailingSdlAllocator& operator=(const FailingSdlAllocator&) = delete;
  FailingSdlAllocator(FailingSdlAllocator&&) = delete;
  FailingSdlAllocator& operator=(FailingSdlAllocator&&) = delete;

  // The size SDL_malloc() refuses from now on.
  static void fail(std::size_t size) { failing_size() = size; }

 private:
  struct Functions {
    SDL_malloc_func malloc = nullptr;
    SDL_calloc_func calloc = nullptr;
    SDL_realloc_func realloc = nullptr;
    SDL_free_func free = nullptr;
  };
  static Functions& original() {
    static Functions value;
    return value;
  }
  static std::atomic<std::size_t>& failing_size() {
    static std::atomic<std::size_t> value = 0;
    return value;
  }
};

TEST(SdlPlatformTest, AClipboardOfferSdlCannotKeepIsFreedOnce) {
  // What is tested: SdlPlatform::set_clipboard() with data of one type
  // whose MIME type has 300 characters, while SDL cannot allocate the 301
  // bytes of its copy of that name (SDL's allocator replaced by one that
  // refuses this size); then the same data again with the allocator
  // working.
  // Success criteria: The first call returns io_error and the process goes
  // on (under AddressSanitizer: no double free); the second call succeeds
  // and the clipboard gives the data back.
  // Why it matters: SDL takes the data as an offer with a cleanup callback
  // and calls that callback itself when it fails after taking it. A
  // platform that frees the offer as well corrupts the heap whenever the
  // window system or the memory refuses a copy.
  //
  // Given
  const FailingSdlAllocator allocator;
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  const std::string long_type = "application/x-ngui-" + std::string(281, 'a');
  ASSERT_EQ(long_type.size(), 300U);
  const auto bytes_of = [](std::string_view text) {
    const std::span<const std::byte> bytes =
        std::as_bytes(std::span(text.data(), text.size()));
    return std::vector<std::byte>(bytes.begin(), bytes.end());
  };
  // one type only: SDL does not free the names it copied before the one
  // it cannot copy
  const extension::ClipboardData data = {{long_type, bytes_of("data")}};

  // When
  FailingSdlAllocator::fail(long_type.size() + 1);
  const auto refused = app.platform()->set_clipboard(data);
  FailingSdlAllocator::fail(0);
  const auto taken = app.platform()->set_clipboard(data);
  const auto read = app.platform()->clipboard();

  // Then
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::io_error);
  ASSERT_TRUE(taken.has_value()) << taken.error().message;
  ASSERT_TRUE(read.has_value());
  bool found = false;
  for (const auto& [mime, bytes] : *read) {
    found = found || (mime == long_type && bytes == bytes_of("data"));
  }
  EXPECT_TRUE(found);
}

// A window that refuses to quit the first time it is asked.
class ReluctantWindow : public Window {
 public:
  ReluctantWindow() : Window({20, 20, 120, 80}, "reluctant") {}

  bool quit_requested() override { return asked_++ > 0; }

 private:
  int asked_ = 0;
};

TEST(SdlPlatformTest, AQuitEventAsksTheApplicationToQuit) {
  // What is tested: A running application with the SDL platform and a
  // window that refuses to quit once; SDL_EVENT_QUIT put into SDL's queue
  // (as SIGTERM does), then again.
  // Success criteria: The first time the window refuses, so the
  // application keeps running; the second time the window agrees, and
  // the application's run() returns.
  // Why it matters: Ctrl+C, kill and the end of the session quit a
  // program through quit_requested(), so that windows can save or refuse,
  // as in Haiku.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  const Messenger window = *Looper::run(std::make_unique<ReluctantWindow>());

  // When
  app.push_quit();
  const bool ended_at_first = app.wait_for_end(300ms);
  const bool window_at_first = window.is_valid();
  app.push_quit();
  const bool ended = app.wait_for_end(5s);

  // Then
  EXPECT_FALSE(ended_at_first);
  EXPECT_TRUE(window_at_first);
  EXPECT_TRUE(ended);
  EXPECT_FALSE(window.is_valid());
}

// Ends the test program as failed: two threads wait for each other, and
// RunningApp's destructor would wait for the application's thread for
// ever. Each test runs in a process of its own (gtest_discover_tests), so
// only this test fails.
[[noreturn]] void fail_deadlocked(const char* what) {
  std::fputs(std::format("FAILED: deadlock: {}\n", what).c_str(), stderr);
  std::fflush(stderr);
  std::_Exit(1);
}

// Puts \a text on the system clipboard as "text/plain".
void commit_text(std::string_view text) {
  Clipboard& clipboard = Clipboard::system();
  ASSERT_TRUE(clipboard.lock());
  ASSERT_TRUE(clipboard.clear().has_value());
  ASSERT_TRUE(clipboard.data()
                  ->add_data("text/plain", TypeCode::mime,
                             std::as_bytes(std::span(text.data(), text.size())))
                  .has_value());
  ASSERT_TRUE(clipboard.commit().has_value());
  clipboard.unlock();
}

// The "text/plain" of the system clipboard.
std::string clipboard_text() {
  Clipboard& clipboard = Clipboard::system();
  std::string text;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data("text/plain", TypeCode::mime)) {
      text.assign(ngui::test::byte_pointer<char>(data->data()), data->size());
    }
    clipboard.unlock();
  }
  return text;
}

// What a window did while the application quit; shared with the test.
struct QuitObservations {
  std::atomic<bool> alert_made = false;
  std::mutex lock;
  std::string clipboard_text;
};

// A window that asks "Save changes?" when it is asked to quit, as editors
// do, and reads the clipboard; then it agrees.
class SavingWindow : public Window {
 public:
  explicit SavingWindow(std::shared_ptr<QuitObservations> seen)
      : Window({20, 20, 120, 80}, "saving"), seen_(std::move(seen)) {}

  bool quit_requested() override {
    auto alert = std::make_unique<widgets::Alert>("Quit", "Save changes?",
                                                  "Save", "Don't save");
    seen_->alert_made = alert != nullptr;
    std::string text = clipboard_text();
    const std::scoped_lock guard(seen_->lock);
    seen_->clipboard_text = std::move(text);
    return true;
  }

 private:
  std::shared_ptr<QuitObservations> seen_;
};

TEST(SdlPlatformTest, AWindowAskedToQuitMayMakeAnAlertAndReadTheClipboard) {
  // What is tested: A running application with the SDL platform and a
  // window whose quit_requested() makes a Alert and reads the system
  // clipboard; SDL_EVENT_QUIT put into SDL's queue (as SIGTERM does).
  // Success criteria: The alert is made, the clipboard text is read, the
  // window agrees and the application's run() returns within 10 s
  // (otherwise the test program ends as failed: a deadlock).
  // Why it matters: The application waits on the main thread for each
  // window's answer, while the window waits for the main thread to create
  // the alert's window and to fetch the clipboard. Without that work
  // going on during the wait, the usual "Save changes?" on quit hung the
  // program for ever on Ctrl+C, kill or logout.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  commit_text("draft");
  auto seen = std::make_shared<QuitObservations>();
  const Messenger window = *Looper::run(std::make_unique<SavingWindow>(seen));

  // When
  app.push_quit();
  if (!app.wait_for_end(10s)) {
    fail_deadlocked(
        "the application did not end after its window made an alert");
  }

  // Then
  EXPECT_TRUE(seen->alert_made);
  const std::scoped_lock guard(seen->lock);
  EXPECT_EQ(seen->clipboard_text, "draft");
  EXPECT_FALSE(window.is_valid());
}

constexpr std::uint32_t msg_make_alert_later = four_char_code("tMAL");

// A window that, given msg_make_alert_later, makes an alert after a while: by
// then the application has ended its loop and waits for the window to end.
class LateAlertWindow : public Window {
 public:
  explicit LateAlertWindow(std::shared_ptr<std::atomic<bool>> made)
      : Window({20, 20, 120, 80}, "late alert"), made_(std::move(made)) {}

  void message_received(Message* message) override {
    if (message->what != msg_make_alert_later) {
      Window::message_received(message);
      return;
    }
    std::this_thread::sleep_for(300ms);
    auto alert = std::make_unique<widgets::Alert>("Late", "Still here", "OK");
    *made_ = alert != nullptr;
  }

 private:
  std::shared_ptr<std::atomic<bool>> made_;
};

// A window that, asked to quit, agrees and leaves a LateAlertWindow behind
// that the application has not asked.
class LeavingWindow : public Window {
 public:
  explicit LeavingWindow(std::shared_ptr<std::atomic<bool>> made)
      : Window({20, 20, 120, 80}, "leaving"), made_(std::move(made)) {}

  bool quit_requested() override {
    auto late = std::make_unique<LateAlertWindow>(made_);
    (void)late->post_message(msg_make_alert_later);
    (void)Looper::run(std::move(late));
    return true;
  }

 private:
  std::shared_ptr<std::atomic<bool>> made_;
};

TEST(SdlPlatformTest, AWindowLeftAtTheEndMayStillMakeAnAlert) {
  // What is tested: A running application with the SDL platform that
  // quits (SDL_EVENT_QUIT) while a window it did not ask is still busy: a
  // window, asked to quit, starts another window that makes a Alert
  // 300 ms later, when the application has ended its loop and waits for
  // the windows left (quit_now, wait_for_looper_quit()).
  // Success criteria: The late alert is made and the application's run()
  // returns within 10 s (otherwise the test program ends as failed: a
  // deadlock).
  // Why it matters: At its end run() waits on the main thread for the
  // windows left; a window that waits for the main thread then (for its
  // alert's window) must not hang the program.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  auto made = std::make_shared<std::atomic<bool>>(false);
  (void)*Looper::run(std::make_unique<LeavingWindow>(made));

  // When
  app.push_quit();
  if (!app.wait_for_end(10s)) {
    fail_deadlocked("the application did not end while a window made an alert");
  }

  // Then
  EXPECT_TRUE(*made);
}

constexpr std::uint32_t msg_hold_clipboard = four_char_code("tHCB");

// A window that, given msg_hold_clipboard, locks the system clipboard, says
// so, and fetches its content again a while later, still holding the
// lock.
class ClipboardHolder : public Window {
 public:
  explicit ClipboardHolder(std::shared_ptr<std::promise<void>> locked)
      : Window({20, 20, 120, 80}, "clipboard holder"),
        locked_(std::move(locked)) {}

  void message_received(Message* message) override {
    if (message->what != msg_hold_clipboard) {
      Window::message_received(message);
      return;
    }
    Clipboard& clipboard = Clipboard::system();
    if (!clipboard.lock()) {
      return;
    }
    locked_->set_value();
    std::this_thread::sleep_for(300ms);
    (void)clipboard.revert();
    clipboard.unlock();
  }

 private:
  std::shared_ptr<std::promise<void>> locked_;
};

TEST(SdlPlatformTest, TheMainThreadWaitsForTheClipboardWithoutStoppingIt) {
  // What is tested: A running application with the SDL platform; a
  // window locks the system clipboard and, 300 ms later, still holding
  // the lock, fetches its content again (revert()); meanwhile the main
  // thread reads the clipboard (lock()).
  // Success criteria: The main thread gets the lock once the window
  // unlocks and reads the committed text, within 10 s (otherwise the test
  // program ends as failed: a deadlock).
  // Why it matters: The SDL platform fetches the clipboard on the main
  // thread. A window that holds the clipboard's lock waits for the main
  // thread then; if the main thread only waited for the lock, both waited
  // for ever.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  commit_text("shared");
  auto locked = std::make_shared<std::promise<void>>();
  const std::future<void> locked_future = locked->get_future();
  const Messenger holder =
      *Looper::run(std::make_unique<ClipboardHolder>(locked));
  ASSERT_TRUE(holder.send_message(Message(msg_hold_clipboard)).has_value());
  ASSERT_EQ(locked_future.wait_for(5s), std::future_status::ready);

  // When
  std::promise<std::string> text_read;
  std::future<std::string> read_future = text_read.get_future();
  std::thread reader([&app, &text_read] {
    text_read.set_value(app.on_main([] { return clipboard_text(); }));
  });
  if (read_future.wait_for(10s) != std::future_status::ready) {
    fail_deadlocked(
        "the main thread and a window both waited for the clipboard");
  }
  reader.join();

  // Then
  EXPECT_EQ(read_future.get(), "shared");
}

constexpr std::uint32_t msg_create_while_locked = four_char_code("tCWL");

// A window that, on msg_create_while_locked, locks \a shared, says so and,
// 300 ms later, still holding it, creates a platform window, which the SDL
// platform does on the main thread.
class LockedCreator : public Window {
 public:
  LockedCreator(extension::Platform* platform, Locker& shared,
                std::shared_ptr<std::promise<void>> locked)
      : Window({20, 20, 120, 80}, "locked creator"),
        platform_(platform),
        shared_(shared),
        locked_(std::move(locked)) {}

  void message_received(Message* message) override {
    if (message->what != msg_create_while_locked) {
      Window::message_received(message);
      return;
    }
    const Autolock lock(shared_);
    locked_->set_value();
    std::this_thread::sleep_for(300ms);
    extension::WindowSpec spec;
    spec.title = "created while locked";
    spec.frame = {10, 20, 40, 30};
    (void)platform_->create_platform_window(spec);
  }

 private:
  extension::Platform* platform_;
  Locker& shared_;
  std::shared_ptr<std::promise<void>> locked_;
};

TEST(SdlPlatformTest, TheMainThreadWaitsForASharedLockWithoutStoppingIt) {
  // What is tested: A running application with the SDL platform and a
  // Locker its main thread shares with a window; the window locks it
  // and, 300 ms later, still holding it, creates a platform window;
  // meanwhile the main thread locks it too.
  // Success criteria: The main thread gets the lock once the window
  // unlocks, within 10 s (otherwise the test program ends as failed: a
  // deadlock).
  // Why it matters: The SDL platform creates windows on the main thread.
  // A window that holds a lock the application shares (as Haiku programs
  // guard their data) waits for the main thread then; if the main thread
  // only waited for the lock, both waited for ever. Only the waits for
  // replies, a looper's end and the clipboard went on with the main
  // thread's work; now every Locker does.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  Locker shared("shared data");
  auto locked = std::make_shared<std::promise<void>>();
  const std::future<void> locked_future = locked->get_future();
  const Messenger window = *Looper::run(
      std::make_unique<LockedCreator>(app.platform(), shared, locked));
  ASSERT_TRUE(
      window.send_message(Message(msg_create_while_locked)).has_value());
  ASSERT_EQ(locked_future.wait_for(5s), std::future_status::ready);

  // When
  std::promise<bool> locked_on_main;
  std::future<bool> locked_on_main_future = locked_on_main.get_future();
  std::thread waiter([&app, &locked_on_main, &shared] {
    locked_on_main.set_value(app.on_main([&shared] {
      const bool got_it = shared.lock();
      if (got_it) {
        shared.unlock();
      }
      return got_it;
    }));
  });
  if (locked_on_main_future.wait_for(10s) != std::future_status::ready) {
    fail_deadlocked(
        "the main thread waited for a lock held by a window that waited for "
        "it");
  }
  waiter.join();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(locked_on_main_future.get());
}

TEST(SdlPlatformTest, PopupsLeaveTheKeyboardFocusToTheirWindow) {
  // What is tested: A shown window and a shown popup of it, created from
  // another thread.
  // Success criteria: SDL makes the popup a popup menu that cannot take
  // the focus (SDL_WINDOW_NOT_FOCUSABLE), and the keyboard focus is not
  // on it.
  // Why it matters: Under Wayland SDL gives a focusable popup menu the
  // keyboard focus when it is shown; its window then lost the focus,
  // which ended the menus' tracking: menus closed as soon as they
  // opened.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "test";
  spec.frame = {10, 20, 40, 30};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  extension::WindowSpec popup_spec;
  popup_spec.frame = {25, 35, 45, 45};
  popup_spec.parent = window.get();
  popup_spec.popup = true;
  popup_spec.decorated = false;
  popup_spec.resizable = false;

  // When
  auto created = app.platform()->create_platform_window(popup_spec);
  if (!created.has_value()) {
    GTEST_SKIP() << "the video driver has no popups: "
                 << created.error().message;
  }
  std::unique_ptr<extension::PlatformWindow> popup = std::move(*created);
  popup->show();
  const auto [notFocusable, focused] = app.on_main([] {
    SDL_Window* found = nullptr;
    for (SDL_Window* window : sdl_windows()) {
      if ((SDL_GetWindowFlags(window) & SDL_WINDOW_POPUP_MENU) != 0) {
        found = window;
      }
    }
    const bool flag = found != nullptr && (SDL_GetWindowFlags(found) &
                                           SDL_WINDOW_NOT_FOCUSABLE) != 0;
    return std::pair{flag, found != nullptr && SDL_GetKeyboardFocus() == found};
  });
  popup.reset();
  window.reset();

  // Then
  EXPECT_TRUE(notFocusable);
  EXPECT_FALSE(focused);
}

TEST(SdlPlatformTest, TheApplicationIsActiveWhileOneOfItsWindowsHasTheFocus) {
  // What is tested: A window shown, a second one shown (SDL's offscreen
  // driver gives each shown window the keyboard focus), the second one
  // hidden (the focus goes to none), then the first one hidden.
  // Success criteria: app_activated() hears true when the first window
  // shows and false when the focus has left them; nothing when it moves
  // from the first window to the second, nor when the first one hides
  // without the focus.
  // Why it matters: The platform tells the application B_APP_ACTIVATED
  // from SDL's keyboard focus after all events, so that the focus moving
  // between its windows (a loss, then a gain) does not look like leaving
  // it.
  //
  // Given
  std::mutex lock;
  std::vector<bool> calls;
  const RunningApp app([&](bool active) {
    const std::scoped_lock guard(lock);
    calls.push_back(active);
  });
  ASSERT_NE(app.platform(), nullptr);
  const auto calls_so_far = [&] {
    const std::scoped_lock guard(lock);
    return calls;
  };
  // the calls once there are \a count, or after \a timeout; then a
  // little longer for one that should not come
  const auto wait_for = [&](std::size_t count,
                            std::chrono::milliseconds timeout = 5s) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (calls_so_far().size() < count &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(5ms);
    }
    std::this_thread::sleep_for(100ms);
    return calls_so_far();
  };
  extension::WindowSpec spec;
  spec.title = "one";
  spec.frame = {10, 20, 40, 30};
  std::unique_ptr<extension::PlatformWindow> one =
      *app.platform()->create_platform_window(spec);
  spec.title = "two";
  spec.frame = {60, 20, 90, 30};
  std::unique_ptr<extension::PlatformWindow> two =
      *app.platform()->create_platform_window(spec);

  // When
  one->show();
  const std::vector<bool> after_first = wait_for(1);
  two->show();
  const std::vector<bool> after_second = wait_for(2, 300ms);
  two->hide();
  const std::vector<bool> after_hiding = wait_for(2);
  one->hide();
  const std::vector<bool> after_all = wait_for(3, 300ms);
  two.reset();
  one.reset();

  // Then
  EXPECT_EQ(after_first, std::vector<bool>{true});
  EXPECT_EQ(after_second, std::vector<bool>{true});
  EXPECT_EQ(after_hiding, (std::vector<bool>{true, false}));
  EXPECT_EQ(after_all, (std::vector<bool>{true, false}));
}

TEST(SdlPlatformTest, AResizedWindowShowsTheWholeFrame) {
  // What is tested: A window of 30 × 10 with a red frame presented; then
  // the SDL window resized by 2 pixels and back, as a window system
  // does when it applies a size after the frame was drawn, and the
  // events processed.
  // Success criteria: Afterwards SDL's window surface (a new one after
  // each resize) shows the red frame everywhere, not only where the last
  // frame was dirty.
  // Why it matters: Under Wayland the size arrives after the frame;
  // the window showed a stale, squeezed surface with black areas, and
  // the mouse no longer matched what it showed.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "test";
  spec.frame = {10, 20, 40, 30};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const std::int32_t width = 30;
  const std::int32_t height = 10;
  std::vector<std::byte> red(static_cast<std::size_t>(width * height * 4));
  for (std::size_t i = 0; i < red.size(); i += 4) {
    red[i + 2] = std::byte{255};
    red[i + 3] = std::byte{255};
  }
  const std::array<gfx::IntRect, 1> all = {
      {{.x0 = 0, .y0 = 0, .x1 = width, .y1 = height}}};
  ASSERT_TRUE(window
                  ->present({width, height, static_cast<std::size_t>(width) * 4,
                             gfx::extension::PixelFormat::bgra8_premul, red},
                            all)
                  .has_value());
  const auto resize = [&](int w, int h) {
    (void)app.on_main([w, h] {
      const std::vector<SDL_Window*> windows = sdl_windows();
      if (!windows.empty()) {
        SDL_SetWindowSize(windows.front(), w, h);
      }
      return 0;
    });
  };

  // When
  resize(width + 2, height + 2);
  resize(width, height);
  // two rounds on the main thread: the events are processed in between
  (void)app.on_main([] { return 0; });
  (void)app.on_main([] { return 0; });
  const auto pixels = app.on_main([] {
    const std::vector<SDL_Window*> windows = sdl_windows();
    SDL_Window* shown = windows.empty() ? nullptr : windows.front();
    SDL_Surface* surface =
        shown != nullptr ? SDL_GetWindowSurface(shown) : nullptr;
    std::array<std::uint8_t, 3> left{};
    std::array<std::uint8_t, 3> right{};
    if (surface != nullptr) {
      SDL_ReadSurfacePixel(surface, 1, 1, left.data(), &left[1], &left[2],
                           nullptr);
      SDL_ReadSurfacePixel(surface, 28, 8, right.data(), &right[1], &right[2],
                           nullptr);
    }
    return std::pair{left, right};
  });
  window.reset();

  // Then
  EXPECT_EQ(pixels.first, (std::array<std::uint8_t, 3>{255, 0, 0}));
  EXPECT_EQ(pixels.second, (std::array<std::uint8_t, 3>{255, 0, 0}));
}

TEST(SdlPlatformTest, AWakeBeforeTheWaitEndsTheWait) {
  // What is tested: SdlPlatform without an application, on a thread of the
  // test as its main thread: process_events() until SDL's queue is empty,
  // then wake() from the test thread while nobody waits, then
  // wait_for_events() on the platform's thread.
  // Success criteria: SDL's queue was empty before the wake, and
  // wait_for_events() returns within 10 s on its own: the wake that came
  // before the wait was kept (the event the test pushes after that time to
  // free the thread was not needed).
  // Why it matters: The application's loop looks for its messages and then
  // waits; a message that arrives in between calls wake() before the wait.
  // A platform that forgot such a wake would leave the message lying until
  // the next event of the window system (the latch Platform::wake() asks
  // for).
  //
  // Given
  std::promise<SdlPlatform*> started;
  std::promise<void> woken;
  std::promise<void> waited;
  std::atomic<bool> queue_empty = false;
  std::thread main_thread([&] {
    auto platform = SdlPlatform::create();
    if (!platform.has_value()) {
      started.set_value(nullptr);
      return;
    }
    // what SDL queued while it started
    (*platform)->process_events();
    queue_empty = !SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    started.set_value(platform->get());
    woken.get_future().wait();
    (*platform)->wait_for_events();
    waited.set_value();
  });
  SdlPlatform* const platform = started.get_future().get();
  if (platform == nullptr) {
    main_thread.join();
    FAIL() << "SDL did not start";
  }

  // When
  platform->wake();
  woken.set_value();
  const bool returned =
      waited.get_future().wait_for(10s) == std::future_status::ready;
  if (!returned) {
    SDL_Event rescue{};
    rescue.type = SDL_EVENT_USER;
    (void)SDL_PushEvent(&rescue);
  }
  main_thread.join();

  // Then
  EXPECT_TRUE(queue_empty);
  EXPECT_TRUE(returned);
}

TEST(SdlPlatformTest, CursorsAreSdls) {
  // What is tested: set_cursor() from another thread with system cursors
  // (the arrow, the I-beam, one SDL has no match for, no_cursor) and with a
  // 2 × 2 image; set_cursor_visible(false) and (true); a window open, so
  // that SDL has a mouse focus to show cursors in.
  // Success criteria: Nothing fails or crashes, also where the video
  // driver makes no cursors (offscreen); after set_cursor_visible(false)
  // SDL reports the cursor hidden, after (true) shown.
  // Why it matters: Cursors are SDL's state on the main thread; windows
  // set them from their own threads.
  //
  // Given
  RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "test";
  spec.frame = {10, 20, 40, 30};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  auto image = std::make_shared<extension::CursorImage>();
  image->width = 2;
  image->height = 2;
  image->hotspot = {1, 1};
  image->rgba.assign(16, 0xff);

  // When
  for (const StandardCursor cursor :
       {StandardCursor::system_default, StandardCursor::i_beam,
        StandardCursor::zoom_in, StandardCursor::no_cursor}) {
    app.platform()->set_cursor(
        {.system = static_cast<std::uint8_t>(cursor), .image = nullptr});
  }
  app.platform()->set_cursor(
      {.system = static_cast<std::uint8_t>(StandardCursor::system_default),
       .image = image});
  app.platform()->set_cursor_visible(false);
  const bool hidden = !app.on_main([] { return SDL_CursorVisible(); });
  app.platform()->set_cursor_visible(true);
  const bool shown = app.on_main([] { return SDL_CursorVisible(); });
  window.reset();

  // Then
  EXPECT_TRUE(hidden);
  EXPECT_TRUE(shown);
}

}  // namespace
