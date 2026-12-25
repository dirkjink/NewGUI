// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The part of SdlPlatform that handles the windows that render on the
// GPU (phase G): their frames, and how such a window is made. The other
// parts are in sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/platform/sdl3/private/sdl_gpu.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/private/application_link.hpp>
#include <libngui/platform/sdl3/private/gpu_renderer.hpp>
#include <libngui/platform/sdl3/private/sdl_native_window.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/private/foundation/function_symbol.hpp>
#include <libngui/private/foundation/report_diagnostic.hpp>
#include <libngui/text/text_system.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::platform::details {

gfx::extension::Backend* GpuRenderer::backend() {
  if (!tried_) {
    tried_ = true;
    auto made = gfx::BackendRegistry::get_default().create_preferred({});
    if (made.has_value() && (*made)->capabilities().gpu_surfaces) {
      backend_ = std::move(*made);
    }
  }
  return backend_.get();
}

void GpuRenderer::add_fonts() {
  for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
    if (fonts_.insert(font.id).second) {
      // each font is added once, so each failure is told once
      if (const auto added =
              backend_->add_font(font.id, font.data, font.face_index);
          !added.has_value()) {
        ngui::details::report_diagnostic(std::format(
            "a font cannot be drawn on the GPU: {}", added.error().message));
      }
    }
  }
}

void GpuRenderer::warn_once(std::string_view reason) {
  if (warned_) {
    return;
  }
  warned_ = true;
  ngui::details::report_diagnostic(
      std::format("no GPU rendering ({}), drawing on the CPU", reason));
}

namespace {

// Phase G: draws \a frame on \a clear into the back buffer of a GPU
// window, its OpenGL context made current, the surface fitted to the
// window's size; on the main thread. not_found for a window that is closed.
std::expected<void, Error> draw_gpu_frame(details::PlatformState& platform,
                                          WindowState& state,
                                          const gfx::DisplayList& frame,
                                          const gfx::Color& clear) {
  gfx::extension::Backend* backend = platform.gpu.backend();
  if (backend == nullptr || state.guarded.window == nullptr ||
      state.guarded.gl == nullptr || state.main.gpu_surface == nullptr) {
    return failure(ErrorCode::not_found, "the window is closed");
  }
  if (!SDL_GL_MakeCurrent(state.guarded.window, state.guarded.gl)) {
    return failure(ErrorCode::io_error, std::string("SDL: ") + SDL_GetError());
  }
  int width = 0;
  int height = 0;
  SDL_GetWindowSizeInPixels(state.guarded.window, &width, &height);
  float scale = 1;
  {
    const std::scoped_lock lock(state.lock);
    scale = state.guarded.scale;
  }
  const gfx::Size device = {static_cast<float>(width),
                            static_cast<float>(height)};
  if (state.main.gpu_surface->device_size() != device ||
      state.main.gpu_surface->scale() != scale) {
    backend->resize_surface(*state.main.gpu_surface, device, scale);
  }
  platform.gpu.add_fonts();
  // the application's way of blending (specification 24.1)
  backend->set_blending(details::blending());
  backend->begin_frame(*state.main.gpu_surface, clear);
  backend->render(frame, {0, 0});
  backend->end_frame(*state.main.gpu_surface);
  return {};
}

// A frame that could not be shown waits for the next try, when the window
// system asks for the window's pixels (show_gpu_frame_again()), unless the
// window has handed over a newer one meanwhile.
void keep_gpu_frame(WindowState& state, gfx::DisplayListRef frame,
                    const gfx::Color& clear) {
  const std::scoped_lock lock(state.lock);
  if (state.guarded.pending_frame == nullptr) {
    state.guarded.pending_frame = std::move(frame);
    state.guarded.pending_clear = clear;
  }
}

}  // namespace

// Phase G: renders the frame the window handed over last and shows it; on
// the main thread.
void show_gpu_frame(details::PlatformState& platform, WindowState& state) {
  gfx::DisplayListRef frame;
  gfx::Color clear{};
  {
    const std::scoped_lock lock(state.lock);
    state.guarded.render_queued = false;
    frame = std::move(state.guarded.pending_frame);
    clear = state.guarded.pending_clear;
  }
  if (frame == nullptr) {
    return;
  }
  auto drawn = draw_gpu_frame(platform, state, *frame, clear);
  if (drawn.has_value() && !SDL_GL_SwapWindow(state.guarded.window)) {
    drawn = failure(ErrorCode::io_error, std::string("SDL: ") + SDL_GetError());
  }
  if (!drawn.has_value()) {
    if (drawn.error().code != ErrorCode::not_found) {
      keep_gpu_frame(state, std::move(frame), clear);
      report_show_failure(state, drawn.error().message);
    }
    return;
  }
  state.main.shown_frame = std::move(frame);
  state.main.shown_clear = clear;
}

// Phase G: shows the last frame of a GPU window again, which the window system
// asks for when it lost the window's pixels (X11 without a compositing
// manager, after another window lay over it). Not with a newer frame on its
// way. On the main thread.
void show_gpu_frame_again(details::PlatformState& platform,
                          WindowState& state) {
  bool kept = false;
  {
    const std::scoped_lock lock(state.lock);
    if (state.guarded.render_queued) {
      return;
    }
    kept = state.guarded.pending_frame != nullptr;
  }
  if (kept) {
    // one that could not be shown (keep_gpu_frame()), newer than the last
    // shown
    show_gpu_frame(platform, state);
    return;
  }
  if (state.main.shown_frame != nullptr &&
      draw_gpu_frame(platform, state, *state.main.shown_frame,
                     state.main.shown_clear)
          .has_value()) {
    SDL_GL_SwapWindow(state.guarded.window);
  }
}

// Phase G: what a GPU window shows: its last frame drawn again into the
// back buffer and read with glReadPixels(), past the backend, the top row
// first; on the main thread.
std::expected<extension::ShownFrame, Error> read_gpu_frame(
    details::PlatformState& platform, WindowState& state) {
  if (state.main.shown_frame == nullptr) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  if (const auto drawn = draw_gpu_frame(
          platform, state, *state.main.shown_frame, state.main.shown_clear);
      !drawn.has_value()) {
    return failure(
        ErrorCode::not_supported,
        "the window cannot draw on the GPU: " + drawn.error().message);
  }

  using ReadPixels = void (*)(int, int, int, int, unsigned, unsigned, void*);
  using Finish = void (*)();
  using Bind = void (*)(unsigned, unsigned);
  using PixelStore = void (*)(unsigned, int);
  const auto read = ngui::details::function_from_symbol<ReadPixels>(
      SDL_GL_GetProcAddress("glReadPixels"));
  const auto finish = ngui::details::function_from_symbol<Finish>(
      SDL_GL_GetProcAddress("glFinish"));
  const auto bind_framebuffer = ngui::details::function_from_symbol<Bind>(
      SDL_GL_GetProcAddress("glBindFramebuffer"));
  const auto bind_buffer = ngui::details::function_from_symbol<Bind>(
      SDL_GL_GetProcAddress("glBindBuffer"));
  const auto pixel_store = ngui::details::function_from_symbol<PixelStore>(
      SDL_GL_GetProcAddress("glPixelStorei"));
  if (read == nullptr || finish == nullptr || bind_framebuffer == nullptr ||
      bind_buffer == nullptr || pixel_store == nullptr) {
    return failure(ErrorCode::not_supported, "OpenGL lacks glReadPixels()");
  }
  // the values of OpenGL's header, which SDL's offscreen builds lack
  constexpr unsigned gl_framebuffer = 0x8D40;
  constexpr unsigned gl_pixel_pack_buffer = 0x88EB;
  constexpr unsigned gl_pack_row_length = 0x0D02;
  constexpr unsigned gl_pack_alignment = 0x0D05;
  constexpr unsigned gl_rgba = 0x1908;
  constexpr unsigned gl_unsigned_byte = 0x1401;
  // the state the backend may have left: the default framebuffer, no
  // pixel buffer, tight rows
  bind_framebuffer(gl_framebuffer, 0);
  bind_buffer(gl_pixel_pack_buffer, 0);
  pixel_store(gl_pack_row_length, 0);
  pixel_store(gl_pack_alignment, 4);
  finish();

  const gfx::Size device = state.main.gpu_surface->device_size();
  extension::ShownFrame shown;
  shown.width = static_cast<std::int32_t>(device.w);
  shown.height = static_cast<std::int32_t>(device.h);
  const auto stride = static_cast<std::size_t>(shown.width) * 4;
  std::vector<std::byte> bottom_up(stride *
                                   static_cast<std::size_t>(shown.height));
  read(0, 0, shown.width, shown.height, gl_rgba, gl_unsigned_byte,
       bottom_up.data());
  shown.rgba.resize(bottom_up.size());
  for (std::int32_t y = 0; y < shown.height; y++) {
    std::copy_n(bottom_up.begin() + static_cast<std::ptrdiff_t>(stride) *
                                        (shown.height - 1 - y),
                stride,
                shown.rgba.begin() + static_cast<std::ptrdiff_t>(stride) * y);
  }
  return shown;
}

std::expected<GpuWindow, std::string> make_gpu_window(
    details::PlatformState& platform, const extension::WindowSpec& spec,
    SDL_WindowFlags flags) {
  gfx::extension::Backend* backend = platform.gpu.backend();
  if (backend == nullptr) {
    return std::unexpected("no backend with GPU surfaces");
  }
  // what the backend wraps: RGBA8 with a stencil, double buffered
  (void)SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  (void)SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  (void)SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  (void)SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
  (void)SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  (void)SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  GpuWindow made;
  made.window = SDL_CreateWindow(
      spec.title.c_str(), static_cast<int>(std::lround(spec.frame.width())),
      static_cast<int>(std::lround(spec.frame.height())),
      flags | SDL_WINDOW_OPENGL);
  if (made.window == nullptr) {
    return std::unexpected(std::string("SDL: ") + SDL_GetError());
  }
  made.gl = SDL_GL_CreateContext(made.window);
  if (made.gl == nullptr) {
    std::string error = std::string("SDL: ") + SDL_GetError();
    SDL_DestroyWindow(made.window);
    return std::unexpected(std::move(error));
  }
  // no waiting for the display: the main thread also handles the events
  (void)SDL_GL_SetSwapInterval(0);

  int width = 0;
  int height = 0;
  SDL_GetWindowSizeInPixels(made.window, &width, &height);
  const float density = SDL_GetWindowPixelDensity(made.window);
  const float scale = density > 0 ? density : 1;
  gfx::extension::NativeWindow native = native_of(made.window);
  native.size = {static_cast<float>(width) / scale,
                 static_cast<float>(height) / scale};
  native.scale = scale;
  native.gl_proc_address = gl_proc_address;
  made.surface =
      backend->create_window_surface(native, gfx::extension::SurfaceKind::gpu);
  if (made.surface == nullptr) {
    (void)SDL_GL_DestroyContext(made.gl);
    SDL_DestroyWindow(made.window);
    return std::unexpected(
        "the backend cannot draw into the window's OpenGL context");
  }
  return made;
}

}  // namespace ngui::platform::details
