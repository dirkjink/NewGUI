/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The Skia backend on a GPU surface (phase G, conformance level G): an
// OpenGL context of EGL over a pbuffer, without a window, as Mesa offers
// it on machines without a GPU (llvmpipe). Without EGL and OpenGL the tests
// are skipped.

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/test/image.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include "look/look_gallery.hpp"
#include "support/bytes.hpp"

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;

// An OpenGL context of \a width × \a height pixels over an EGL pbuffer,
// current on this thread while it lives; valid() is false if EGL or
// desktop OpenGL is missing.
class PbufferContext {
 public:
  PbufferContext(int width, int height) {
    // Mesa's surfaceless platform needs no display server
    const auto platform_display =
        ngui::test::function_from_symbol<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
            eglGetProcAddress("eglGetPlatformDisplayEXT"));
    if (platform_display != nullptr) {
      display_ = platform_display(EGL_PLATFORM_SURFACELESS_MESA,
                                  EGL_DEFAULT_DISPLAY, nullptr);
    }
    if (display_ == EGL_NO_DISPLAY) {
      display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    }
    if (display_ == EGL_NO_DISPLAY ||
        eglInitialize(display_, nullptr, nullptr) != EGL_TRUE ||
        eglBindAPI(EGL_OPENGL_API) != EGL_TRUE) {
      return;
    }
    const auto attributes = std::to_array<EGLint>(
        {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
         EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE,
         8, EGL_STENCIL_SIZE, 8, EGL_NONE});
    EGLConfig config = nullptr;
    EGLint count = 0;
    if (eglChooseConfig(display_, attributes.data(), &config, 1, &count) !=
            EGL_TRUE ||
        count < 1) {
      return;
    }
    const auto size =
        std::to_array<EGLint>({EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE});
    surface_ = eglCreatePbufferSurface(display_, config, size.data());
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, nullptr);
    valid_ = surface_ != EGL_NO_SURFACE && context_ != EGL_NO_CONTEXT &&
             eglMakeCurrent(display_, surface_, surface_, context_) == EGL_TRUE;
  }

  ~PbufferContext() {
    if (display_ == EGL_NO_DISPLAY) {
      return;
    }
    eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (context_ != EGL_NO_CONTEXT) {
      eglDestroyContext(display_, context_);
    }
    if (surface_ != EGL_NO_SURFACE) {
      eglDestroySurface(display_, surface_);
    }
    eglTerminate(display_);
  }

  PbufferContext(const PbufferContext&) = delete;
  PbufferContext& operator=(const PbufferContext&) = delete;
  PbufferContext(PbufferContext&&) = delete;
  PbufferContext& operator=(PbufferContext&&) = delete;

  [[nodiscard]] bool valid() const { return valid_; }

  // The window a backend sees: no native handles, the pbuffer's size and
  // eglGetProcAddress() for the functions of OpenGL.
  static gfx::extension::NativeWindow window(float width, float height,
                                             float scale) {
    gfx::extension::NativeWindow window;
    window.size = {width / scale, height / scale};
    window.scale = scale;
    window.gl_proc_address = [](const char* name) {
      return ngui::test::function_from_symbol<
          gfx::extension::NativeWindow::GlFunction>(eglGetProcAddress(name));
    };
    return window;
  }

 private:
  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLSurface surface_ = EGL_NO_SURFACE;
  EGLContext context_ = EGL_NO_CONTEXT;
  bool valid_ = false;
};

// What the default framebuffer of the current OpenGL context holds, read
// with glReadPixels() past Skia, top row first: what a window would show.
Image read_framebuffer(int width, int height) {
  using ReadPixels = void (*)(int, int, int, int, unsigned, unsigned, void*);
  using Finish = void (*)();
  using BindFramebuffer = void (*)(unsigned, unsigned);
  using BindBuffer = void (*)(unsigned, unsigned);
  using PixelStore = void (*)(unsigned, int);
  constexpr unsigned rgba = 0x1908;               // GL_RGBA
  constexpr unsigned unsigned_byte = 0x1401;      // GL_UNSIGNED_BYTE
  constexpr unsigned framebuffer = 0x8D40;        // GL_FRAMEBUFFER
  constexpr unsigned pixel_pack_buffer = 0x88EB;  // GL_PIXEL_PACK_BUFFER
  constexpr unsigned pack_row_length = 0x0D02;    // GL_PACK_ROW_LENGTH
  constexpr unsigned pack_alignment = 0x0D05;     // GL_PACK_ALIGNMENT
  const auto read = ngui::test::function_from_symbol<ReadPixels>(
      eglGetProcAddress("glReadPixels"));
  const auto finish =
      ngui::test::function_from_symbol<Finish>(eglGetProcAddress("glFinish"));
  const auto bind_framebuffer =
      ngui::test::function_from_symbol<BindFramebuffer>(
          eglGetProcAddress("glBindFramebuffer"));
  const auto bind_buffer = ngui::test::function_from_symbol<BindBuffer>(
      eglGetProcAddress("glBindBuffer"));
  const auto pixel_store = ngui::test::function_from_symbol<PixelStore>(
      eglGetProcAddress("glPixelStorei"));
  if (read == nullptr || finish == nullptr || bind_framebuffer == nullptr ||
      bind_buffer == nullptr || pixel_store == nullptr) {
    return {};
  }
  // the state Skia may have left
  bind_framebuffer(framebuffer, 0);
  bind_buffer(pixel_pack_buffer, 0);
  pixel_store(pack_row_length, 0);
  pixel_store(pack_alignment, 4);
  finish();
  const auto stride = static_cast<std::size_t>(width) * 4;
  std::vector<std::byte> bottom_up(stride * static_cast<std::size_t>(height));
  read(0, 0, width, height, rgba, unsigned_byte, bottom_up.data());
  std::vector<std::byte> top_down(bottom_up.size());
  for (int y = 0; y < height; y++) {
    std::copy_n(bottom_up.begin() +
                    static_cast<std::ptrdiff_t>(stride) * (height - 1 - y),
                stride,
                top_down.begin() + static_cast<std::ptrdiff_t>(stride) * y);
  }
  return Image::from_cpu_pixels(
      {.width = width,
       .height = height,
       .stride = stride,
       .format = gfx::extension::PixelFormat::rgba8_premul,
       .bytes = top_down});
}

// \a list rendered by \a backend into its GPU surface \a surface: the
// framebuffer as a window would show it; with \a read_back what the surface
// reads back.
Image render_on_gpu(SkiaBackend& backend, gfx::extension::Surface& surface,
                    const DisplayList& list, Image* read_back = nullptr) {
  backend.begin_frame(surface, {1, 1, 1, 1});
  backend.render(list, {-list.bounds().x0, -list.bounds().y0});
  backend.end_frame(surface);
  if (read_back != nullptr) {
    const std::optional<gfx::extension::CpuPixels> pixels = surface.pixels();
    *read_back = pixels.has_value() ? Image::from_cpu_pixels(*pixels) : Image();
  }
  const Size device = surface.device_size();
  return read_framebuffer(static_cast<int>(device.w),
                          static_cast<int>(device.h));
}

TEST(SkiaGpuTest, TheGalleriesLookAsOnTheCpu) {
  // What is tested: The gallery of controls (test::look_gallery(), 240 ×
  // 136) in the BeOS, Haiku and flat looks, rendered by Skia on a GPU
  // surface over an OpenGL context of EGL (Mesa's llvmpipe in the CI) at
  // scale 1 and 2, its framebuffer read with glReadPixels() and through
  // the surface, against the same rendered on a CPU raster surface.
  // Success criteria: The backend reports GPU surfaces and makes one of
  // kind gpu over the context's framebuffer, of the window's size in
  // device pixels. The framebuffer (as a window shows it, the right way
  // up) equals what the surface reads back (pixels()); each image looks
  // like its CPU reference as two rasterizers' images do
  // (compare_rasterizers(), conformance level G, 21.2 and 21.4). Skipped
  // without EGL and OpenGL, or if Skia is built without OpenGL.
  // Why it matters: The GPU must draw what the reference images show;
  // differences are allowed only where rasterizers differ (edges,
  // gradients).
  //
  for (const float scale : {1.0F, 2.0F}) {
    // Given
    const int width = static_cast<int>(240 * scale);
    const int height = static_cast<int>(136 * scale);
    const PbufferContext context(width, height);
    if (!context.valid()) {
      GTEST_SKIP() << "no OpenGL context of EGL";
    }
    SkiaBackend backend;
    if (!backend.capabilities().gpu_surfaces) {
      GTEST_SKIP() << "Skia is built without OpenGL";
    }
    SkiaBackend cpu;
    const gfx::extension::SurfaceRef surface = backend.create_window_surface(
        PbufferContext::window(static_cast<float>(width),
                               static_cast<float>(height), scale),
        gfx::extension::SurfaceKind::gpu);
    ASSERT_NE(surface, nullptr);

    for (const auto& look : {look::create_be_look(), look::create_haiku_look(),
                             look::create_flat_look()}) {
      // When
      const DisplayListRef list = look_gallery(*look);
      Image read_back;
      const Image gpu = render_on_gpu(backend, *surface, *list, &read_back);
      const auto reference = render_to_image(cpu, *list, scale);

      // Then
      ASSERT_TRUE(reference.has_value()) << reference.error().message;
      EXPECT_TRUE(compare_images(gpu, read_back, Tolerance::exact()).passed)
          << look->info().id << " at scale " << scale;
      const RasterizerComparison alike = compare_rasterizers(*reference, gpu);
      EXPECT_TRUE(alike.passed) << look->info().id << " at scale " << scale
                                << ": " << alike.describe();
    }
    EXPECT_TRUE(backend.capabilities().gpu_surfaces);
    EXPECT_EQ(surface->kind(), gfx::extension::SurfaceKind::gpu);
    EXPECT_EQ(surface->device_size(),
              (Size{static_cast<float>(width), static_cast<float>(height)}));
  }
}

TEST(SkiaGpuTest, TextAndImagesLookAsOnTheCpu) {
  // What is tested: Two lines of text in the bundled Noto Sans (plain and
  // bold, shaped by the text subsystem) and an image of 32 × 32 pixels
  // (a color ramp, registered with ImageRegistry::get_default()) drawn 1:1,
  // enlarged to 64 × 48 and at half alpha, on 240 × 100, rendered by Skia
  // on a GPU surface at scale 1 and 2 (its framebuffer read with
  // glReadPixels()) and on a CPU raster surface.
  // Success criteria: Each GPU image looks like its CPU reference as two
  // rasterizers' images do (compare_rasterizers()). Skipped without EGL
  // and OpenGL, or if Skia is built without OpenGL.
  // Why it matters: On the GPU, glyphs come from Skia's glyph atlas and
  // images from textures, paths of their own that the galleries do not
  // take.
  //
  const auto text = std::move(*ngui::text::FontTextSystem::create_bundled());
  std::vector<std::uint8_t> ramp(std::size_t{32} * 32 * 4);
  for (std::size_t i = 0; i < std::size_t{32} * 32; i++) {
    ramp[i * 4] = static_cast<std::uint8_t>(i % 32 * 8);
    ramp[(i * 4) + 1] = static_cast<std::uint8_t>(i / 32 * 8);
    ramp[(i * 4) + 2] = 128;
    ramp[(i * 4) + 3] = 255;
  }
  ImageRegistry& registry = ImageRegistry::get_default();
  const ImageHandle image = *registry.add({.width = 32,
                                           .height = 32,
                                           .stride = std::size_t{32} * 4,
                                           .bytes = ramp});
  Canvas canvas({0, 0, 240, 100});
  canvas.fill_rect({0, 0, 240, 100}, {.color = {1, 1, 1, 1}});
  text->shape("Haiku's Interface Kit on the GPU", text::FontRole::plain)
      .draw(canvas, {4, 16}, {.color = {0, 0, 0, 1}});
  text->shape("Quick brown fox", text::FontRole::bold)
      .draw(canvas, {4, 36}, {.color = {0.2F, 0.2F, 0.6F, 1}});
  canvas.draw_image(image, {0, 0, 32, 32}, {4, 48, 36, 80});
  canvas.draw_image(image, {0, 0, 32, 32}, {44, 46, 108, 94});
  canvas.draw_image(image, {0, 0, 32, 32}, {116, 48, 148, 80}, 0.5F);
  const DisplayListRef list = canvas.finish();
  (void)registry.release(image);

  for (const float scale : {1.0F, 2.0F}) {
    // Given
    const int width = static_cast<int>(240 * scale);
    const int height = static_cast<int>(100 * scale);
    const PbufferContext context(width, height);
    if (!context.valid()) {
      GTEST_SKIP() << "no OpenGL context of EGL";
    }
    SkiaBackend backend;
    if (!backend.capabilities().gpu_surfaces) {
      GTEST_SKIP() << "Skia is built without OpenGL";
    }
    SkiaBackend cpu;
    for (const text::FontFile& font : text->fonts()) {
      ASSERT_TRUE(backend.add_font(font.id, font.data));
      ASSERT_TRUE(cpu.add_font(font.id, font.data));
    }
    const gfx::extension::SurfaceRef surface = backend.create_window_surface(
        PbufferContext::window(static_cast<float>(width),
                               static_cast<float>(height), scale),
        gfx::extension::SurfaceKind::gpu);
    ASSERT_NE(surface, nullptr);

    // When
    const Image gpu = render_on_gpu(backend, *surface, *list);
    const auto reference = render_to_image(cpu, *list, scale);

    // Then
    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    const RasterizerComparison alike = compare_rasterizers(*reference, gpu);
    EXPECT_TRUE(alike.passed)
        << "at scale " << scale << ": " << alike.describe();
  }
}

TEST(SkiaGpuTest, TheGpuBlendsInLinearLightToo) {
  // What is tested: Black at half opacity over white on a GPU surface over
  // an OpenGL context of EGL, with Blending::linear, then encoded, on the
  // same surface; the framebuffer read with glReadPixels() and through
  // the surface.
  // Success criteria: With linear both show 188 (half the light in linear
  // light, sRGB-encoded), with encoded 128; the surface stays of kind gpu.
  // Skipped without EGL and OpenGL, or if Skia is built without OpenGL.
  // Why it matters: Windows that render on the GPU (phase G) must blend as
  // the application chose, as on the CPU (specification 24.1).
  //
  // Given
  const PbufferContext context(8, 8);
  if (!context.valid()) {
    GTEST_SKIP() << "no OpenGL context of EGL";
  }
  SkiaBackend backend;
  if (!backend.capabilities().gpu_surfaces) {
    GTEST_SKIP() << "Skia is built without OpenGL";
  }
  const gfx::extension::SurfaceRef surface = backend.create_window_surface(
      PbufferContext::window(8, 8, 1), gfx::extension::SurfaceKind::gpu);
  ASSERT_NE(surface, nullptr);
  Canvas canvas({0, 0, 8, 8});
  canvas.fill_rect({0, 0, 8, 8}, {.color = {0, 0, 0, 0.5F}});
  const DisplayListRef list = canvas.finish();

  // When
  backend.set_blending(gfx::extension::Blending::linear);
  Image linear_back;
  const Image linear = render_on_gpu(backend, *surface, *list, &linear_back);
  backend.set_blending(gfx::extension::Blending::encoded);
  Image encoded_back;
  const Image encoded = render_on_gpu(backend, *surface, *list, &encoded_back);

  // Then
  EXPECT_NEAR(linear.at(4, 4).r, 188, 2);
  EXPECT_NEAR(linear_back.at(4, 4).r, 188, 2);
  EXPECT_NEAR(encoded.at(4, 4).r, 128, 2);
  EXPECT_NEAR(encoded_back.at(4, 4).r, 128, 2);
  EXPECT_EQ(surface->kind(), gfx::extension::SurfaceKind::gpu);
}

TEST(SkiaGpuTest, WithoutOpenGLThereIsNoGpuSurface) {
  // What is tested: create_window_surface() for SurfaceKind::gpu with a
  // window without gl_proc_address.
  // Success criteria: nullptr: the caller falls back to a CPU surface.
  // Why it matters: The GPU is optional (phase G); a window without an
  // OpenGL context must not get a surface it cannot draw into.
  //
  // Given
  SkiaBackend backend;
  gfx::extension::NativeWindow window;
  window.size = {100, 50};

  // When / Then
  EXPECT_EQ(
      backend.create_window_surface(window, gfx::extension::SurfaceKind::gpu),
      nullptr);
  EXPECT_NE(backend.create_window_surface(
                window, gfx::extension::SurfaceKind::cpu_raster),
            nullptr);
}

}  // namespace
