/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// GPU windows of the SDL platform (phase G): the main thread renders the
// windows' lists with Skia through each window's OpenGL context. SDL's
// offscreen driver makes its contexts with EGL, Mesa's llvmpipe in the CI;
// where there is no OpenGL the windows draw on the CPU and the tests that
// need a GPU window are skipped.

#include "look/look_gallery.hpp"
#include "running_app.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <format>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// The pixels \a window shows, as an Image.
Image shown_image(extension::PlatformWindow& window) {
  const auto shown = window.read_shown_frame();
  if (!shown.has_value()) {
    return {};
  }
  return Image::from_cpu_pixels(
      {.width = shown->width,
       .height = shown->height,
       .stride = static_cast<std::size_t>(shown->width) * 4,
       .format = gfx::extension::PixelFormat::rgba8_premul,
       .bytes = shown->rgba});
}

TEST(SdlGpuTest, GpuWindowsShowTheirLists) {
  // What is tested: With GPU rendering on and Skia registered: a window of
  // 240 × 136, the gallery of controls in the Haiku look handed over as a
  // list (present_list()), then the one in the flat look; what the window
  // shows, read from its framebuffer (read_shown_frame()).
  // Success criteria: The window draws lists (draws_lists()); it shows
  // each gallery at its size in device pixels, looking like the same
  // rendered on the CPU (compare_rasterizers()), the second replacing the
  // first. Skipped where there is no OpenGL.
  // Why it matters: This is the path of every frame of a GPU window
  // (phase G): the window thread records, the main thread renders and
  // swaps.
  //
  // Given
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  app.platform()->set_gpu_rendering(true);
  extension::WindowSpec spec;
  spec.title = "gpu";
  spec.frame = {10, 20, 250, 156};
  auto created = app.platform()->create_platform_window(spec);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  std::unique_ptr<extension::PlatformWindow> window = std::move(*created);
  if (!window->draws_lists()) {
    GTEST_SKIP() << "no OpenGL for the offscreen driver";
  }
  window->show();
  gfx::SkiaBackend cpu;

  for (const auto& look :
       {look::create_haiku_look(), look::create_flat_look()}) {
    // When
    const gfx::DisplayListRef gallery = look_gallery(*look);
    ASSERT_TRUE(window->present_list(gallery, {1, 1, 1, 1}).has_value());
    const Image shown = shown_image(*window);
    const auto reference = render_to_image(cpu, *gallery, window->scale());

    // Then
    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    EXPECT_EQ(shown.width(), reference->width());
    EXPECT_EQ(shown.height(), reference->height());
    const RasterizerComparison alike = compare_rasterizers(*reference, shown);
    EXPECT_TRUE(alike.passed) << look->info().id << ": " << alike.describe();
  }
  window.reset();
}

// X11 with GLX is Linux only.
#if LIBNGUI_IS(OS_LINUX)
TEST(SdlX11GpuTest, GpuWindowsDrawWithGlx) {
  // What is tested: SDL's X11 driver with OpenGL through GLX (EGL not
  // forced), GPU rendering on and Skia registered: a window of 240 × 136
  // given the gallery of controls in the Haiku look as a list; what it
  // shows, read from its framebuffer.
  // Success criteria: The window draws lists and shows the gallery at its
  // size in device pixels, looking like the same rendered on the CPU.
  // Skipped without an X server or without OpenGL there.
  // Why it matters: Skia looks up EGL's functions to read its extensions;
  // GLX hands out a function for any name, and calling the one for
  // eglQueryString crashed every GPU window under X11.
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  const ScopedEnvironment egl("SDL_VIDEO_FORCE_EGL", "0");
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  app.platform()->set_gpu_rendering(true);
  extension::WindowSpec spec;
  spec.title = "glx";
  spec.frame = {10, 20, 250, 156};
  auto created = app.platform()->create_platform_window(spec);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  std::unique_ptr<extension::PlatformWindow> window = std::move(*created);
  if (!window->draws_lists()) {
    GTEST_SKIP() << "no OpenGL under X11";
  }
  window->show();
  gfx::SkiaBackend cpu;
  const auto look = look::create_haiku_look();
  const gfx::DisplayListRef gallery = look_gallery(*look);

  // When
  ASSERT_TRUE(window->present_list(gallery, {1, 1, 1, 1}).has_value());
  const Image shown = shown_image(*window);
  const auto reference = render_to_image(cpu, *gallery, window->scale());
  window.reset();

  // Then
  ASSERT_TRUE(reference.has_value()) << reference.error().message;
  EXPECT_EQ(shown.width(), reference->width());
  EXPECT_EQ(shown.height(), reference->height());
  const RasterizerComparison alike = compare_rasterizers(*reference, shown);
  EXPECT_TRUE(alike.passed) << alike.describe();
}
#endif

TEST(SdlGpuTest, WithoutOpenGLWindowsDrawOnTheCpu) {
  // What is tested: GPU rendering asked for with NGUI_RENDERER=gpu while
  // SDL is told to load OpenGL and EGL from files that do not exist; a
  // window made then and a frame presented to it.
  // Success criteria: The platform takes the variable; the window draws
  // on the CPU (no lists), present() of pixels works, present_list() is
  // not_supported.
  // Why it matters: The GPU is a request, not a requirement: a program
  // started with it on a machine without OpenGL must still show its
  // windows.
  //
  // Given
  const ScopedEnvironment renderer("NGUI_RENDERER", "gpu");
  const ScopedEnvironment gl("SDL_OPENGL_LIBRARY", "/nonexistent/libGL.so");
  const ScopedEnvironment egl("SDL_EGL_LIBRARY", "/nonexistent/libEGL.so");
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  extension::WindowSpec spec;
  spec.title = "cpu";
  spec.frame = {10, 20, 40, 30};

  // When
  auto created = app.platform()->create_platform_window(spec);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  std::unique_ptr<extension::PlatformWindow> window = std::move(*created);
  window->show();
  std::vector<std::byte> pixels(std::size_t{30} * 10 * 4, std::byte{255});
  const std::array<gfx::IntRect, 1> all = {
      {{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 10}}};
  const auto presented =
      window->present({.width = 30,
                       .height = 10,
                       .stride = 120,
                       .format = gfx::extension::PixelFormat::bgra8_premul,
                       .bytes = pixels},
                      all);
  const auto list = window->present_list(nullptr, {1, 1, 1, 1});

  // Then
  EXPECT_TRUE(app.platform()->gpu_rendering());
  EXPECT_FALSE(window->draws_lists());
  EXPECT_TRUE(presented.has_value());
  ASSERT_FALSE(list.has_value());
  EXPECT_EQ(list.error().code, ErrorCode::not_supported);
  window.reset();
}

// A window of 200 × 100 with a box around a red and a blue area, for
// capture_frame().
class GpuWindow : public Window {
 public:
  GpuWindow() : Window({30, 40, 230, 140}, "gpu", WindowLook::titled) {
    add_child(
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 190, 90}, "box"));
    auto red = std::make_unique<View>(gfx::Rect{20, 20, 100, 80}, "red",
                                      follow_left_top, ViewFlag::will_draw);
    red->set_view_color(gfx::Color{1, 0, 0, 1});
    add_child(std::move(red));
    auto blue = std::make_unique<View>(gfx::Rect{110, 20, 180, 80}, "blue",
                                       follow_left_top, ViewFlag::will_draw);
    blue->set_view_color(gfx::Color{0, 0, 1, 1});
    add_child(std::move(blue));
  }
};

TEST(SdlGpuTest, AWindowShowsOnTheGpuWhatItDraws) {
  // What is tested: A Window with a red and a blue area in a box, in an
  // application on the SDL platform with GPU rendering on: what it shows
  // (capture_frame(): read from the framebuffer) against what it draws
  // (snapshot(): rendered anew on the CPU).
  // Success criteria: Both have the window's size in device pixels and
  // look alike as two rasterizers' images (compare_rasterizers()).
  // Skipped where there is no OpenGL.
  // Why it matters: The window hands its frames to the main thread instead
  // of rendering them; what reaches the screen must be what the window
  // drew.
  //
  // Given
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  app.platform()->set_gpu_rendering(true);
  {
    extension::WindowSpec probe;
    probe.frame = {0, 0, 10, 10};
    auto created = app.platform()->create_platform_window(probe);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    if (!(*created)->draws_lists()) {
      GTEST_SKIP() << "no OpenGL for the offscreen driver";
    }
  }
  auto owned = std::make_unique<GpuWindow>();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  // a frame shown first: the window draws when it is shown
  auto shown = Window::capture_frame(window).get();
  for (int i = 0; i < 100 && !shown.has_value(); i++) {
    std::this_thread::sleep_for(10ms);
    shown = Window::capture_frame(window).get();
  }
  const auto drawn = Window::snapshot(window, {}).get();
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(shown.has_value()) << shown.error().message;
  ASSERT_TRUE(drawn.has_value()) << drawn.error().message;
  const Image on_screen = Image::from_bitmap(*shown);
  const Image rendered = Image::from_bitmap(*drawn);
  EXPECT_EQ(on_screen.width(), rendered.width());
  EXPECT_EQ(on_screen.height(), rendered.height());
  const RasterizerComparison alike = compare_rasterizers(rendered, on_screen);
  EXPECT_TRUE(alike.passed) << alike.describe();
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

TEST(SdlGpuTest, TheMainThreadCapturesAGpuWindow) {
  // What is tested: The window of AWindowShowsOnTheGpuWhatItDraws, with
  // GPU rendering on; once it has shown a frame, the main thread calls
  // the static capture_frame() and waits for the result.
  // Success criteria: The main thread gets the frame within 5 s, at the
  // size the test thread captures. Skipped where there is no OpenGL.
  // Why it matters: Finding 8 of the defect analysis of 2026-12-06: the
  // window reads its GPU frame on the main thread, and the main thread
  // waited for the window without doing that work: a hang for good.
  //
  // Given
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  app.platform()->set_gpu_rendering(true);
  {
    extension::WindowSpec probe;
    probe.frame = {0, 0, 10, 10};
    auto created = app.platform()->create_platform_window(probe);
    ASSERT_TRUE(created.has_value()) << created.error().message;
    if (!(*created)->draws_lists()) {
      GTEST_SKIP() << "no OpenGL for the offscreen driver";
    }
  }
  auto owned = std::make_unique<GpuWindow>();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  auto shown = Window::capture_frame(window).get();
  for (int i = 0; i < 100 && !shown.has_value(); i++) {
    std::this_thread::sleep_for(10ms);
    shown = Window::capture_frame(window).get();
  }
  ASSERT_TRUE(shown.has_value()) << shown.error().message;

  // When
  std::promise<std::expected<gfx::Bitmap, Error>> on_main;
  auto captured = on_main.get_future();
  app.platform()->run_on_main_thread([&on_main, window] {
    on_main.set_value(Window::capture_frame(window).get());
  });
  if (captured.wait_for(5s) != std::future_status::ready) {
    fail_deadlocked("the main thread waits for the frame of a GPU window");
  }
  const auto frame = captured.get();
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(frame.has_value()) << frame.error().message;
  EXPECT_EQ(frame->bounds(), shown->bounds());
}

// The color of the pixel in the middle of \a shown, 0 for each channel of an
// empty frame.
std::array<int, 4> middle_of(const extension::ShownFrame& shown) {
  if (shown.width <= 0 || shown.height <= 0) {
    return {};
  }
  const std::size_t at = ((static_cast<std::size_t>(shown.height) / 2) *
                              static_cast<std::size_t>(shown.width) +
                          static_cast<std::size_t>(shown.width) / 2) *
                         4;
  return {std::to_integer<int>(shown.rgba.at(at)),
          std::to_integer<int>(shown.rgba.at(at + 1)),
          std::to_integer<int>(shown.rgba.at(at + 2)),
          std::to_integer<int>(shown.rgba.at(at + 3))};
}

TEST(SdlGpuTest, AGpuWindowShowsOnlyItsNewestFrameAtItsNewSize) {
  // What is tested: A GPU window of 40 × 30: read_shown_frame() before any
  // frame; two empty lists on red and on blue presented while the main
  // thread is busy; the window resized to 60 × 40 and a list on green
  // presented; then present_list() without a list.
  // Success criteria: Before any frame read_shown_frame() is not_found;
  // both presents succeed and the window shows blue, at 40 × 30 times its
  // scale; after the resize it shows green at 60 × 40 times its scale;
  // without a list it still shows green. Skipped where there is no
  // OpenGL.
  // Why it matters: A window that draws faster than the main thread shows
  // must not queue frames up, and a resized window must render at its new
  // size, not stretch the old surface.
  //
  // Given
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  ASSERT_NE(app.platform(), nullptr);
  app.platform()->set_gpu_rendering(true);
  extension::WindowSpec spec;
  spec.title = "newest";
  spec.frame = {10, 20, 50, 50};
  auto created = app.platform()->create_platform_window(spec);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  std::unique_ptr<extension::PlatformWindow> window = std::move(*created);
  if (!window->draws_lists()) {
    GTEST_SKIP() << "no OpenGL for the offscreen driver";
  }
  window->show();
  gfx::Canvas canvas({0, 0, 10, 10});
  const gfx::DisplayListRef empty = canvas.finish();
  const float scale = window->scale();

  // When
  const auto before = window->read_shown_frame();
  std::promise<void> release;
  const std::shared_future<void> released = release.get_future().share();
  app.platform()->run_on_main_thread([released] { released.wait(); });
  const auto red = window->present_list(empty, {1, 0, 0, 1});
  const auto blue = window->present_list(empty, {0, 0, 1, 1});
  release.set_value();
  const auto first = window->read_shown_frame();
  window->resize_to({60, 40});
  (void)window->present_list(empty, {0, 1, 0, 1});
  const auto resized = window->read_shown_frame();
  const auto without = window->present_list(nullptr, {1, 0, 0, 1});
  const auto last = window->read_shown_frame();
  window.reset();

  // Then
  ASSERT_FALSE(before.has_value());
  EXPECT_EQ(before.error().code, ErrorCode::not_found);
  EXPECT_TRUE(red.has_value());
  EXPECT_TRUE(blue.has_value());
  ASSERT_TRUE(first.has_value()) << first.error().message;
  EXPECT_EQ(first->width, static_cast<std::int32_t>(std::lround(40 * scale)));
  EXPECT_EQ(first->height, static_cast<std::int32_t>(std::lround(30 * scale)));
  EXPECT_EQ(middle_of(*first), (std::array<int, 4>{0, 0, 255, 255}));
  ASSERT_TRUE(resized.has_value()) << resized.error().message;
  EXPECT_EQ(resized->width, static_cast<std::int32_t>(std::lround(60 * scale)));
  EXPECT_EQ(resized->height,
            static_cast<std::int32_t>(std::lround(40 * scale)));
  EXPECT_EQ(middle_of(*resized), (std::array<int, 4>{0, 255, 0, 255}));
  EXPECT_TRUE(without.has_value());
  ASSERT_TRUE(last.has_value()) << last.error().message;
  EXPECT_EQ(middle_of(*last), (std::array<int, 4>{0, 255, 0, 255}));
}

}  // namespace
