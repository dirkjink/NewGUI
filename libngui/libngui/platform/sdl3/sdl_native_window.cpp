/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of SdlPlatform that handles the native windows: their
// handles, geometry and screens, their stacking, SDL's hit test of
// NewGUI's frames, OpenGL's procedures, the input shape of transparent
// windows and the CPU's frames in them. The other parts are in
// sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/platform/sdl3/private/sdl_native_window.hpp>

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

gfx::extension::NativeWindow native_of(SDL_Window* window) {
  gfx::extension::NativeWindow native;
  const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
  const std::string_view driver =
      SDL_GetCurrentVideoDriver() != nullptr ? SDL_GetCurrentVideoDriver() : "";
  if (driver == "x11") {
    native.kind = gfx::extension::NativeWindow::Kind::x11;
    native.display = SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    native.window = static_cast<std::uintptr_t>(SDL_GetNumberProperty(
        properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  } else if (driver == "wayland") {
    native.kind = gfx::extension::NativeWindow::Kind::wayland;
    native.display = SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
    native.window = std::bit_cast<std::uintptr_t>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr));
  } else if (driver == "windows") {
    native.kind = gfx::extension::NativeWindow::Kind::win32;
    native.window = std::bit_cast<std::uintptr_t>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  } else if (driver == "cocoa") {
    native.kind = gfx::extension::NativeWindow::Kind::cocoa;
    native.window = std::bit_cast<std::uintptr_t>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr));
  }
  return native;
}

// Reads position, size and pixel density of \a state's window into it;
// main thread, with the state's lock held or before others see the state
// (register_window()). Takes the lock of a popup's parent meanwhile.
void update_geometry(WindowState& state) {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  SDL_GetWindowPosition(state.window, &x, &y);
  // A popup's position is relative to its parent's content area.
  if (const std::shared_ptr<WindowState> parent = state.parent.lock()) {
    const std::scoped_lock lock(parent->lock);
    x += static_cast<int>(std::lround(parent->frame.x0));
    y += static_cast<int>(std::lround(parent->frame.y0));
  }
  SDL_GetWindowSize(state.window, &width, &height);
  const float density = SDL_GetWindowPixelDensity(state.window);
  state.scale = density > 0 ? density : 1;
  state.frame = {static_cast<float>(x), static_cast<float>(y),
                 static_cast<float>(x + width), static_cast<float>(y + height)};
  state.native.size = {static_cast<float>(width), static_cast<float>(height)};
  state.native.scale = state.scale;
  // the window system's frame (not under every window system, e.g. not
  // under Wayland)
  int top = 0;
  int left = 0;
  int bottom = 0;
  int right = 0;
  state.outer.reset();
  if (SDL_GetWindowBordersSize(state.window, &top, &left, &bottom, &right)) {
    state.outer = gfx::Rect{state.frame.x0 - static_cast<float>(left),
                            state.frame.y0 - static_cast<float>(top),
                            state.frame.x1 + static_cast<float>(right),
                            state.frame.y1 + static_cast<float>(bottom)};
  }
}

// Whether the screen of \a state's window differs from the one it knew;
// it then knows the new one. On the main thread, with state's lock or
// before others see it.
bool screen_of(WindowState& state) {
  if (state.window == nullptr) {
    return false;
  }
  const SDL_DisplayID display = SDL_GetDisplayForWindow(state.window);
  SDL_Rect bounds{};
  if (display == 0 || !SDL_GetDisplayBounds(display, &bounds)) {
    return false;
  }
  const float content_scale = SDL_GetDisplayContentScale(display);
  const gfx::Rect frame = {static_cast<float>(bounds.x),
                           static_cast<float>(bounds.y),
                           static_cast<float>(bounds.x + bounds.w),
                           static_cast<float>(bounds.y + bounds.h)};
  const float scale = content_scale > 0 ? content_scale : 1;
  if (frame == state.screen_frame && scale == state.screen_scale) {
    return false;
  }
  state.screen_frame = frame;
  state.screen_scale = scale;
  return true;
}

// Whether windows of \a kind can be restacked (stack_behind_x11(),
// stack_behind_win32(), stack_behind_cocoa()).
bool can_restack(gfx::extension::NativeWindow::Kind kind) {
  switch (kind) {
#ifdef LIBNGUI_WITH_X11_DND
    case gfx::extension::NativeWindow::Kind::x11:
      return true;
#endif
#ifdef _WIN32
    case gfx::extension::NativeWindow::Kind::win32:
      return true;
#endif
#ifdef __APPLE__
    case gfx::extension::NativeWindow::Kind::cocoa:
      return true;
#endif
    default:
      return false;
  }
}

// Puts \a window right behind the window with the handle \a sibling, or
// behind all with 0; false if the window system refused.
bool stack_behind(const gfx::extension::NativeWindow& window,
                  std::uintptr_t sibling) {
  switch (window.kind) {
#ifdef LIBNGUI_WITH_X11_DND
    case gfx::extension::NativeWindow::Kind::x11:
      return details::stack_behind_x11(window.display, window.window, sibling);
#endif
#ifdef _WIN32
    case gfx::extension::NativeWindow::Kind::win32:
      return details::stack_behind_win32(window.window, sibling);
#endif
#ifdef __APPLE__
    case gfx::extension::NativeWindow::Kind::cocoa:
      return details::stack_behind_cocoa(window.window, sibling);
#endif
    default:
      (void)sibling;
      return false;
  }
}

namespace {

std::optional<gfx::extension::PixelFormat> format_of(SDL_PixelFormat format) {
  switch (format) {
    case SDL_PIXELFORMAT_BGRA32:
    case SDL_PIXELFORMAT_BGRX32:
      return gfx::extension::PixelFormat::bgra8_premul;
    case SDL_PIXELFORMAT_RGBA32:
    case SDL_PIXELFORMAT_RGBX32:
      return gfx::extension::PixelFormat::rgba8_premul;
    default:
      return std::nullopt;
  }
}

}  // namespace

// SDL's hit test of a window with NewGUI's frame; main thread.
SDL_HitTestResult SDLCALL frame_hit_test(SDL_Window* /* window*/,
                                         const SDL_Point* area, void* data) {
  auto* state = static_cast<WindowState*>(data);
  const std::scoped_lock lock(state->frame_lock);
  const SDL_HitTestResult hit = details::hit_of(
      state->frame_layout,
      {static_cast<float>(area->x), static_cast<float>(area->y)});
  // NGUI_TRACE_FRAME: what the window system does there, when it changes
  if (hit != state->last_hit && ngui::details::frame_trace_on()) {
    static constexpr auto hits = std::to_array<const char*>(
        {"normal", "move", "resize left top", "resize top", "resize right top",
         "resize right", "resize right bottom", "resize bottom",
         "resize left bottom", "resize left"});
    const auto index = static_cast<std::size_t>(hit);
    ngui::details::frame_trace(
        std::format("window system at ({}, {}): {}", area->x, area->y,
                    index < std::size(hits) ? hits.at(index) : "?"));
  }
  state->last_hit = hit;
  return hit;
}

// SDL_GL_GetProcAddress() for Skia, which looks up eglQueryString and
// eglGetCurrentDisplay to read the extensions of EGL: an EGL function only
// where the context is EGL's. Under GLX, glXGetProcAddress() gives a
// function for any name, and Skia crashed calling it.
SDL_FunctionPointer gl_proc_address(const char* name) {
  if (std::string_view(name).starts_with("egl")) {
    return SDL_EGL_GetCurrentDisplay() != nullptr ? SDL_EGL_GetProcAddress(name)
                                                  : nullptr;
  }
  return SDL_GL_GetProcAddress(name);
}

// NewGUI (18.16): lets clicks through the parts of a transparent window
// outside \a input (a frame's shadow), as SDL's window shape does where the
// window system can; no shape when \a input covers the window; main thread.
// Under macOS, Wayland and X11 natively: SDL's renderer, which shows the
// window there, would also mask the window with SDL's shape and so erase
// the shadow. Without the native way there (no headers when NewGUI was
// built, no library now) the window takes the mouse everywhere, but keeps
// its shadow.
void apply_input_shape(SDL_Window* window,
                       const std::vector<gfx::Rect>& input) {
  if (window == nullptr ||
      (SDL_GetWindowFlags(window) & SDL_WINDOW_TRANSPARENT) == 0) {
    return;
  }
  int width = 0;
  int height = 0;
  if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 ||
      height <= 0) {
    return;
  }
  const bool whole =
      std::ranges::any_of(input, [width, height](const gfx::Rect& rect) {
        return rect.x0 <= 0 && rect.y0 <= 0 &&
               rect.x1 >= static_cast<float>(width) &&
               rect.y1 >= static_cast<float>(height);
      });
#ifdef __APPLE__
  void* const ns_window =
      SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                             SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  details::set_input_shape_cocoa(std::bit_cast<std::uintptr_t>(ns_window),
                                 whole ? std::vector<gfx::Rect>{} : input);
  return;
#endif
#if defined(__linux__) || defined(__FreeBSD__)
  const std::string_view driver =
      SDL_GetCurrentVideoDriver() != nullptr ? SDL_GetCurrentVideoDriver() : "";
  // unused where NewGUI was built without the headers
  [[maybe_unused]] const std::vector<gfx::Rect> parts =
      whole ? std::vector<gfx::Rect>{} : input;
  [[maybe_unused]] const SDL_PropertiesID properties =
      SDL_GetWindowProperties(window);
  if (driver == "wayland") {
#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
    (void)details::set_input_shape_wayland(
        SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr),
        SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr),
        parts);
#endif
    return;
  }
  if (driver == "x11") {
#ifdef LIBNGUI_WITH_X11_INPUT_SHAPE
    // in pixels
    const float density = SDL_GetWindowPixelDensity(window);
    std::vector<gfx::Rect> pixels;
    pixels.reserve(parts.size());
    for (const gfx::Rect& rect : parts) {
      pixels.emplace_back(rect.x0 * density, rect.y0 * density,
                          rect.x1 * density, rect.y1 * density);
    }
    (void)details::set_input_shape_x11(
        SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER,
                               nullptr),
        static_cast<std::uint64_t>(SDL_GetNumberProperty(
            properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)),
        pixels);
#endif
    return;
  }
#endif
  if (input.empty() || whole) {
    (void)SDL_SetWindowShape(window, nullptr);
    return;
  }
  SDL_Surface* shape =
      SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
  if (shape == nullptr) {
    return;
  }
  (void)SDL_FillSurfaceRect(shape, nullptr, 0);
  const Uint32 opaque = SDL_MapSurfaceRGBA(shape, 255, 255, 255, 255);
  for (const gfx::Rect& rect : input) {
    const SDL_Rect area{
        static_cast<int>(std::floor(rect.x0)),
        static_cast<int>(std::floor(rect.y0)),
        static_cast<int>(std::ceil(rect.x1) - std::floor(rect.x0)),
        static_cast<int>(std::ceil(rect.y1) - std::floor(rect.y0))};
    (void)SDL_FillSurfaceRect(shape, &area, opaque);
  }
  (void)SDL_SetWindowShape(window, shape);
  SDL_DestroySurface(shape);
}

// Copies the dirty areas of the last frame into the window; main thread.
void show_frame(WindowState& state) {
  const std::scoped_lock lock(state.lock);
  state.show_queued = false;
  if (state.window == nullptr || state.dirty.empty()) {
    return;
  }
  SDL_Surface* surface = SDL_GetWindowSurface(state.window);
  if (surface == nullptr) {
    return;
  }
  // Workaround (SDL 3.4.20 of the vcpkg baseline, GNOME 46):
  // SDL may keep a surface of the size before (GNOME's Mutter under
  // Wayland, a window resized before it was first shown): one that does
  // not fit the window's pixels is made anew, or the frame would be cut.
  // It did not show under Weston or a headless Mutter, so no test has it,
  // and no issue is filed with SDL. It can go when SDL_GetWindowSurface()
  // gives a surface of the window's pixel size in that case, tried by hand
  // on such a desktop with a window resized before it is shown.
  int pixel_width = 0;
  int pixel_height = 0;
  if (SDL_GetWindowSizeInPixels(state.window, &pixel_width, &pixel_height) &&
      (surface->w != pixel_width || surface->h != pixel_height)) {
    (void)SDL_DestroyWindowSurface(state.window);
    surface = SDL_GetWindowSurface(state.window);
    if (surface == nullptr) {
      return;
    }
  }

  // A new surface (the window's size changed, under Wayland after the
  // frame was drawn) holds nothing yet: all of the frame goes into it.
  if (surface->w != state.surface_width || surface->h != state.surface_height) {
    state.surface_width = surface->w;
    state.surface_height = surface->h;
    state.dirty.assign(
        1,
        gfx::IntRect{.x0 = 0, .y0 = 0, .x1 = state.width, .y1 = state.height});
  }

  const gfx::extension::CpuPixels source{.width = state.width,
                                         .height = state.height,
                                         .stride = state.stride,
                                         .format = state.format,
                                         .bytes = state.pixels};
  const std::optional<gfx::extension::PixelFormat> format =
      format_of(surface->format);
  if (format.has_value() && SDL_LockSurface(surface)) {
    const PixelTarget target{
        .width = surface->w,
        .height = surface->h,
        .stride = static_cast<std::size_t>(surface->pitch),
        .format = *format,
        .bytes = std::span(static_cast<std::byte*>(surface->pixels),
                           static_cast<std::size_t>(surface->pitch) *
                               static_cast<std::size_t>(surface->h))};
    copy_pixels(source, target, state.dirty);
    SDL_UnlockSurface(surface);
  } else {
    // Another format: SDL converts.
    SDL_Surface* frame = SDL_CreateSurfaceFrom(
        state.width, state.height,
        state.format == gfx::extension::PixelFormat::bgra8_premul
            ? SDL_PIXELFORMAT_BGRA32
            : SDL_PIXELFORMAT_RGBA32,
        state.pixels.data(), static_cast<int>(state.stride));
    if (frame != nullptr) {
      SDL_SetSurfaceBlendMode(frame, SDL_BLENDMODE_NONE);
      for (const gfx::IntRect& area : state.dirty) {
        const SDL_Rect rect{area.x0, area.y0, area.width(), area.height()};
        SDL_BlitSurface(frame, &rect, surface, &rect);
      }
      SDL_DestroySurface(frame);
    }
  }

  std::vector<SDL_Rect> rects;
  rects.reserve(state.dirty.size());
  for (const gfx::IntRect& area : state.dirty) {
    rects.push_back({area.x0, area.y0, area.width(), area.height()});
  }
  SDL_UpdateWindowSurfaceRects(state.window, rects.data(),
                               static_cast<int>(rects.size()));
  state.dirty.clear();
}

}  // namespace ngui::platform::details
