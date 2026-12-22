/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Blending in linear light with the Skia backend (specification 24.1):
// kSRGBA_8888 surfaces in linear sRGB, the CPU presenter's format read back,
// and the application's choice reaching the windows.

#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/image.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;
using namespace std::chrono_literals;

// White, black at half opacity over it (left), a gradient from black to
// white (right, its middle in the middle row): 20 × 11.
DisplayListRef half_black_and_gradient() {
  const std::array<GradientStop, 2> gray = {
      {{.offset = 0, .color = {0, 0, 0, 1}},
       {.offset = 1, .color = {1, 1, 1, 1}}}};
  Canvas canvas({0, 0, 20, 11});
  canvas.fill_rect({0, 0, 10, 11}, {.color = {0, 0, 0, 0.5F}});
  canvas.fill_rect({10, 0, 20, 11}, {.gradient = *LinearGradient::create(
                                         {0, 0}, {0, 11}, gray)});
  return canvas.finish();
}

// \a list drawn by \a backend into \a surface on \a clear, its pixels read
// as the CPU presenter reads them.
Image draw(SkiaBackend& backend, gfx::extension::Surface& surface,
           const DisplayList& list, const Color& clear) {
  backend.begin_frame(surface, clear);
  backend.render(list, {0, 0});
  backend.end_frame(surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface.pixels();
  return pixels.has_value() ? Image::from_cpu_pixels(*pixels) : Image();
}

bool near(const Rgba8& pixel, int r, int g, int b, int a, int tolerance = 2) {
  return std::abs(pixel.r - r) <= tolerance &&
         std::abs(pixel.g - g) <= tolerance &&
         std::abs(pixel.b - b) <= tolerance &&
         std::abs(pixel.a - a) <= tolerance;
}

TEST(SkiaBlendingTest, LinearLightAddsUpAsLightDoes) {
  // What is tested: Black at half opacity over white and a gradient from
  // black to white, drawn by Skia with Blending::encoded and with
  // Blending::linear; an opaque mid gray (0.5) and red on their own.
  // Success criteria: encoded gives 128 for both, as Haiku's app_server;
  // linear gives 188, half the light in linear light, sRGB-encoded (Haiku's
  // 8-bit icon tables give 186); opaque colors keep their values either
  // way (0.5 is 128, red is 255, 0, 0). Skia reports linear blending.
  // Why it matters: Blending in linear light changes how paint adds up,
  // not the colors an application asks for (specification 24.1).
  //
  // Given
  const DisplayListRef list = half_black_and_gradient();
  Canvas opaque({0, 0, 2, 1});
  opaque.fill_rect({0, 0, 1, 1}, {.color = {0.5F, 0.5F, 0.5F, 1}});
  opaque.fill_rect({1, 0, 2, 1}, {.color = {1, 0, 0, 1}});
  const DisplayListRef colors = opaque.finish();
  SkiaBackend backend;

  // When
  const gfx::extension::SurfaceRef encoded_surface =
      backend.create_offscreen_surface({20, 11}, 1);
  const Image encoded = draw(backend, *encoded_surface, *list, {1, 1, 1, 1});
  backend.set_blending(gfx::extension::Blending::linear);
  const gfx::extension::SurfaceRef linear_surface =
      backend.create_offscreen_surface({20, 11}, 1);
  const Image linear = draw(backend, *linear_surface, *list, {1, 1, 1, 1});
  const gfx::extension::SurfaceRef color_surface =
      backend.create_offscreen_surface({2, 1}, 1);
  const Image linear_colors =
      draw(backend, *color_surface, *colors, {1, 1, 1, 1});

  // Then
  EXPECT_TRUE(backend.capabilities().linear_blending);
  EXPECT_TRUE(near(encoded.at(5, 5), 128, 128, 128, 255));
  EXPECT_TRUE(near(encoded.at(15, 5), 128, 128, 128, 255));
  EXPECT_TRUE(near(linear.at(5, 5), 188, 188, 188, 255));
  EXPECT_TRUE(near(linear.at(15, 5), 188, 188, 188, 255));
  EXPECT_TRUE(near(linear_colors.at(0, 0), 128, 128, 128, 255, 1));
  EXPECT_EQ(linear_colors.at(1, 0), (Rgba8{255, 0, 0, 255}));
}

TEST(SkiaBlendingTest, ThePresenterGetsItsFormat) {
  // What is tested: White at half opacity on a transparent surface (as on
  // a window whose frame NewGUI draws), with Blending::linear, read through
  // pixels().
  // Success criteria: 128, 128, 128 at alpha 128: premultiplied in the
  // sRGB-encoded values, the CPU presenter's format, although the surface
  // premultiplies in linear light (its bytes would say 188).
  // Why it matters: The presenter and the window system composite these
  // pixels; they must be in the format every other surface hands them.
  //
  // Given
  Canvas canvas({0, 0, 4, 4});
  canvas.fill_rect({0, 0, 4, 4}, {.color = {1, 1, 1, 0.5F}});
  const DisplayListRef list = canvas.finish();
  SkiaBackend backend;
  backend.set_blending(gfx::extension::Blending::linear);
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({4, 4}, 1);

  // When
  backend.begin_frame(*surface, {0, 0, 0, 0});
  backend.render(*list, {0, 0});
  backend.end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();

  // Then: the bytes themselves (an Image would unpremultiply them, and
  // 188 at alpha 128 would come out white as well)
  if (!pixels.has_value()) {
    FAIL() << "pixels has no value";
  }
  const std::size_t at = pixels->stride + 4;
  const auto byte = [&pixels, at](std::size_t i) {
    return static_cast<int>(pixels->bytes[at + i]);
  };
  EXPECT_NEAR(byte(0), 128, 1);
  EXPECT_NEAR(byte(1), 128, 1);
  EXPECT_NEAR(byte(2), 128, 1);
  EXPECT_NEAR(byte(3), 128, 1);
}

TEST(SkiaBlendingTest, ASurfaceFollowsTheBlending) {
  // What is tested: One offscreen surface made with Blending::encoded,
  // drawn into after set_blending(linear), then after set_blending(encoded).
  // Success criteria: The half black is 188 in the second frame and 128
  // in the third; the surface keeps its size.
  // Why it matters: Windows keep their surfaces; switching the way of
  // blending at run time must reach them at their next frame.
  //
  // Given
  const DisplayListRef list = half_black_and_gradient();
  SkiaBackend backend;
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({20, 11}, 1);

  // When
  backend.set_blending(gfx::extension::Blending::linear);
  const Image linear = draw(backend, *surface, *list, {1, 1, 1, 1});
  backend.set_blending(gfx::extension::Blending::encoded);
  const Image encoded = draw(backend, *surface, *list, {1, 1, 1, 1});

  // Then
  EXPECT_TRUE(near(linear.at(5, 5), 188, 188, 188, 255));
  EXPECT_TRUE(near(encoded.at(5, 5), 128, 128, 128, 255));
  EXPECT_EQ(surface->device_size(), (Size{20, 11}));
}

// A view of white with black at half opacity over its left half.
class HalfBlackView : public View {
 public:
  HalfBlackView()
      : View({0, 0, 40, 20}, "half", follow_left_top, ViewFlag::will_draw) {}

  void draw(look::DrawContext& context) override {
    context.canvas.fill_rect({0, 0, 40, 20}, {.color = {1, 1, 1, 1}});
    context.canvas.fill_rect({0, 0, 20, 20}, {.color = {0, 0, 0, 0.5F}});
  }
};

class HalfBlackWindow : public Window {
 public:
  HalfBlackWindow() : Window({100, 100, 140, 120}, "Half", WindowLook::titled) {
    (void)use_backend(std::make_unique<SkiaBackend>());
    add_child(std::make_unique<HalfBlackView>());
  }
};

// The red of the window's last frame at (10, 10), as the headless platform
// has it.
std::optional<int> shown_red(Driver& driver) {
  for (platform::HeadlessWindow* window : driver.platform().windows()) {
    const auto frame = window->last_frame();
    if (window->is_popup() || frame == nullptr) {
      continue;
    }
    const Image image = Image::from_cpu_pixels({.width = frame->width,
                                                .height = frame->height,
                                                .stride = frame->stride,
                                                .format = frame->format,
                                                .bytes = frame->bytes});
    return image.at(10, 10).r;
  }
  return std::nullopt;
}

TEST(SkiaBlendingTest, WindowsFollowTheApplication) {
  // What is tested: An application started with NGUI_BLENDING=linear, a
  // window drawing black at half opacity over white with Skia on the
  // headless platform; then Application::set_blending(encoded) while it
  // is open.
  // Success criteria: blending() is linear and the window shows 188; after
  // set_blending(encoded) it shows 128 without being touched otherwise,
  // and blending() is encoded.
  // Why it matters: The choice is the application's (process-wide), from
  // the environment or the API, and switching it reaches every open
  // window at once.
  //
  // Given
  const ScopedEnvironment variable("NGUI_BLENDING", "linear");
  Application app("application/x-vnd.ngui-blending-test");
  Driver driver(app);
  auto window = std::make_unique<HalfBlackWindow>();
  window->show();
  const Messenger shown = *Looper::run(std::move(window));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  const gfx::extension::Blending started = Application::blending();
  const std::optional<int> linear = shown_red(driver);
  Application::set_blending(gfx::extension::Blending::encoded);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::optional<int> encoded = shown_red(driver);

  // Then
  EXPECT_EQ(started, gfx::extension::Blending::linear);
  if (!linear.has_value() || !encoded.has_value()) {
    FAIL() << "the window was not shown in both blendings";
  }
  EXPECT_NEAR(*linear, 188, 2);
  EXPECT_NEAR(*encoded, 128, 2);
  EXPECT_EQ(Application::blending(), gfx::extension::Blending::encoded);
  (void)shown.send_message(msg_quit_requested);
  EXPECT_TRUE(shown.wait_for_looper_quit(5s).has_value());
}

}  // namespace
