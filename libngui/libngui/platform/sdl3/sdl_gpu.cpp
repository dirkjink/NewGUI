/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of SdlPlatform that handles the windows that render on the
// GPU (phase G): their frames, and how such a window is made. The other
// parts are in sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/platform/sdl3/private/sdl_gpu.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/cpu_presenter.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/platform_registry.hpp>
#include <libngui/platform/sdl3/private/drop_payload.hpp>
#include <libngui/platform/sdl3/private/frame_hit.hpp>
#include <libngui/platform/sdl3/private/sdl_events.hpp>
#include <libngui/platform/sdl3/private/sdl_native_window.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/environment.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/function_symbol.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <exception>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>
#ifdef LIBNGUI_WITH_ACCESSKIT
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>
#endif
#ifdef LIBNGUI_WITH_X11_DND
#include <libngui/platform/sdl3/private/x11_drag_drop.hpp>
#endif
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
#include <libngui/platform/sdl3/private/dbus_notifications.hpp>
#endif
#ifdef _WIN32
#include <libngui/platform/sdl3/private/win_notifications.hpp>
#endif
#if defined(LIBNGUI_WITH_WAYLAND_INPUT_SHAPE) || \
    defined(LIBNGUI_WITH_X11_INPUT_SHAPE)
#include <libngui/platform/sdl3/private/linux_input_shape.hpp>
#endif
#ifdef __APPLE__
#include <libngui/platform/sdl3/private/cocoa_drag_drop.hpp>
#include <libngui/platform/sdl3/private/cocoa_input_shape.hpp>
#include <libngui/platform/sdl3/private/cocoa_materials.hpp>
#include <libngui/platform/sdl3/private/cocoa_menu_bar.hpp>
#include <libngui/platform/sdl3/private/cocoa_notifications.hpp>
#endif
#ifdef _WIN32
#include <libngui/platform/sdl3/private/ole_drag_drop.hpp>
#endif

namespace ngui::platform::details {

namespace {

// Phase G: draws \a frame on \a clear into the back buffer of a GPU
// window, its OpenGL context made current, the surface fitted to the
// window's size; on the main thread. False if it cannot.
bool draw_gpu_frame(details::PlatformState& platform, WindowState& state,
                    const gfx::DisplayList& frame, const gfx::Color& clear) {
  gfx::extension::Backend* backend = platform.ensure_gpu_backend();
  if (backend == nullptr || state.window == nullptr || state.gl == nullptr ||
      state.gpu_surface == nullptr ||
      !SDL_GL_MakeCurrent(state.window, state.gl)) {
    return false;
  }
  int width = 0;
  int height = 0;
  SDL_GetWindowSizeInPixels(state.window, &width, &height);
  float scale = 1;
  {
    const std::scoped_lock lock(state.lock);
    scale = state.scale;
  }
  const gfx::Size device = {static_cast<float>(width),
                            static_cast<float>(height)};
  if (state.gpu_surface->device_size() != device ||
      state.gpu_surface->scale() != scale) {
    backend->resize_surface(*state.gpu_surface, device, scale);
  }
  platform.add_gpu_fonts();
  // the application's way of blending (specification 24.1)
  backend->set_blending(Application::blending());
  backend->begin_frame(*state.gpu_surface, clear);
  backend->render(frame, {0, 0});
  backend->end_frame(*state.gpu_surface);
  return true;
}

}  // namespace

// Phase G: renders the frame the window handed over last and shows it; on
// the main thread.
void show_gpu_frame(details::PlatformState& platform, WindowState& state) {
  gfx::DisplayListRef frame;
  gfx::Color clear{};
  {
    const std::scoped_lock lock(state.lock);
    state.render_queued = false;
    frame = std::move(state.pending_frame);
    clear = state.pending_clear;
  }
  if (frame == nullptr || !draw_gpu_frame(platform, state, *frame, clear)) {
    return;
  }
  SDL_GL_SwapWindow(state.window);
  state.shown_frame = std::move(frame);
  state.shown_clear = clear;
}

// Phase G: what a GPU window shows: its last frame drawn again into the
// back buffer and read with glReadPixels(), past the backend, the top row
// first; on the main thread.
std::expected<extension::ShownFrame, Error> read_gpu_frame(
    details::PlatformState& platform, WindowState& state) {
  if (state.shown_frame == nullptr) {
    return failure(ErrorCode::not_found, "no frame shown yet");
  }
  if (!draw_gpu_frame(platform, state, *state.shown_frame, state.shown_clear)) {
    return failure(ErrorCode::not_supported,
                   "the window cannot draw on the GPU");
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

  const gfx::Size device = state.gpu_surface->device_size();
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
  gfx::extension::Backend* backend = platform.ensure_gpu_backend();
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
