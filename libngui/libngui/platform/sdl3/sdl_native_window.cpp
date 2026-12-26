// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The part of SdlPlatform that handles the native windows: their
// handles, geometry and screens, SDL's hit test of
// NewGUI's frames, OpenGL's procedures, the input shape of transparent
// windows and the CPU's frames in them. The other parts are in
// sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/platform/sdl3/private/sdl_native_window.hpp>

#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/platform/cpu_presenter.hpp>
#include <libngui/platform/sdl3/private/frame_hit.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/window_input_shape.hpp>
#include <libngui/private/foundation/frame_trace.hpp>
#include <libngui/private/foundation/report_diagnostic.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
  SDL_GetWindowPosition(state.guarded.window, &x, &y);
  // A popup's position is relative to its parent's content area.
  if (const std::shared_ptr<WindowState> parent = state.fixed.parent.lock()) {
    const std::scoped_lock lock(parent->lock);
    x += static_cast<int>(std::lround(parent->guarded.frame.x0));
    y += static_cast<int>(std::lround(parent->guarded.frame.y0));
  }
  SDL_GetWindowSize(state.guarded.window, &width, &height);
  const float density = SDL_GetWindowPixelDensity(state.guarded.window);
  state.guarded.scale = density > 0 ? density : 1;
  state.guarded.frame = {static_cast<float>(x), static_cast<float>(y),
                         static_cast<float>(x + width),
                         static_cast<float>(y + height)};
  state.guarded.native.size = {static_cast<float>(width),
                               static_cast<float>(height)};
  state.guarded.native.scale = state.guarded.scale;
  // the window system's frame (not under every window system, e.g. not
  // under Wayland)
  int top = 0;
  int left = 0;
  int bottom = 0;
  int right = 0;
  state.guarded.outer.reset();
  if (SDL_GetWindowBordersSize(state.guarded.window, &top, &left, &bottom,
                               &right)) {
    state.guarded.outer =
        gfx::Rect{state.guarded.frame.x0 - static_cast<float>(left),
                  state.guarded.frame.y0 - static_cast<float>(top),
                  state.guarded.frame.x1 + static_cast<float>(right),
                  state.guarded.frame.y1 + static_cast<float>(bottom)};
  }
}

// Whether the screen of \a state's window differs from the one it knew;
// it then knows the new one. On the main thread, with state's lock or
// before others see it.
bool screen_of(WindowState& state) {
  if (state.guarded.window == nullptr) {
    return false;
  }
  const SDL_DisplayID display = SDL_GetDisplayForWindow(state.guarded.window);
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
  if (frame == state.main.screen_frame && scale == state.main.screen_scale) {
    return false;
  }
  state.main.screen_frame = frame;
  state.main.screen_scale = scale;
  return true;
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
                                         const SDL_Point* area,
                                         void* data) noexcept {
  auto* state = static_cast<WindowState*>(data);
  const std::scoped_lock lock(state->hits.lock);
  const SDL_HitTestResult hit = details::hit_of(
      state->hits.layout,
      {static_cast<float>(area->x), static_cast<float>(area->y)});
  // NGUI_TRACE_FRAME: what the window system does there, when it changes
  if (hit != state->hits.last && ngui::details::frame_trace_on()) {
    static constexpr auto hits = std::to_array<const char*>(
        {"normal", "move", "resize left top", "resize top", "resize right top",
         "resize right", "resize right bottom", "resize bottom",
         "resize left bottom", "resize left"});
    const auto index = static_cast<std::size_t>(hit);
    ngui::details::frame_trace(
        std::format("window system at ({}, {}): {}", area->x, area->y,
                    index < std::size(hits) ? hits.at(index) : "?"));
  }
  state->hits.last = hit;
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
  // the window system's own way where SDL's renderer would also mask the
  // window with SDL's shape (window_input_shape.hpp)
  if (details::set_native_input_shape(
          window, whole ? std::vector<gfx::Rect>{} : input)) {
    return;
  }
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
        .x = static_cast<int>(std::floor(rect.x0)),
        .y = static_cast<int>(std::floor(rect.y0)),
        .w = static_cast<int>(std::ceil(rect.x1) - std::floor(rect.x0)),
        .h = static_cast<int>(std::ceil(rect.y1) - std::floor(rect.y0))};
    (void)SDL_FillSurfaceRect(shape, &area, opaque);
  }
  (void)SDL_SetWindowShape(window, shape);
  SDL_DestroySurface(shape);
}

namespace {

// show_frame() with WindowState::lock held; the error if SDL cannot show it.
std::expected<void, std::string> show_frame_locked(WindowState& state) {
  state.guarded.show_queued = false;
  if (state.guarded.window == nullptr || state.guarded.dirty.empty()) {
    return {};
  }
  SDL_Surface* surface = SDL_GetWindowSurface(state.guarded.window);
  if (surface == nullptr) {
    return std::unexpected(std::string("SDL: ") + SDL_GetError());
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
  if (SDL_GetWindowSizeInPixels(state.guarded.window, &pixel_width,
                                &pixel_height) &&
      (surface->w != pixel_width || surface->h != pixel_height)) {
    (void)SDL_DestroyWindowSurface(state.guarded.window);
    surface = SDL_GetWindowSurface(state.guarded.window);
    if (surface == nullptr) {
      return std::unexpected(std::string("SDL: ") + SDL_GetError());
    }
  }

  // A new surface (the window's size changed, under Wayland after the
  // frame was drawn) holds nothing yet: all of the frame goes into it.
  if (surface->w != state.main.surface_width ||
      surface->h != state.main.surface_height) {
    state.main.surface_width = surface->w;
    state.main.surface_height = surface->h;
    state.guarded.dirty.assign(1, gfx::IntRect{.x0 = 0,
                                               .y0 = 0,
                                               .x1 = state.guarded.width,
                                               .y1 = state.guarded.height});
  }

  const gfx::extension::CpuPixels source{.width = state.guarded.width,
                                         .height = state.guarded.height,
                                         .stride = state.guarded.stride,
                                         .format = state.guarded.format,
                                         .bytes = state.guarded.pixels};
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
    copy_pixels(source, target, state.guarded.dirty);
    SDL_UnlockSurface(surface);
  } else {
    // Another format: SDL converts.
    SDL_Surface* frame = SDL_CreateSurfaceFrom(
        state.guarded.width, state.guarded.height,
        state.guarded.format == gfx::extension::PixelFormat::bgra8_premul
            ? SDL_PIXELFORMAT_BGRA32
            : SDL_PIXELFORMAT_RGBA32,
        state.guarded.pixels.data(), static_cast<int>(state.guarded.stride));
    if (frame != nullptr) {
      SDL_SetSurfaceBlendMode(frame, SDL_BLENDMODE_NONE);
      for (const gfx::IntRect& area : state.guarded.dirty) {
        const SDL_Rect rect{
            .x = area.x0, .y = area.y0, .w = area.width(), .h = area.height()};
        SDL_BlitSurface(frame, &rect, surface, &rect);
      }
      SDL_DestroySurface(frame);
    }
  }

  std::vector<SDL_Rect> rects;
  rects.reserve(state.guarded.dirty.size());
  for (const gfx::IntRect& area : state.guarded.dirty) {
    rects.push_back(
        {.x = area.x0, .y = area.y0, .w = area.width(), .h = area.height()});
  }
  if (!SDL_UpdateWindowSurfaceRects(state.guarded.window, rects.data(),
                                    static_cast<int>(rects.size()))) {
    // the areas stay, for the next frame
    return std::unexpected(std::string("SDL: ") + SDL_GetError());
  }
  state.guarded.dirty.clear();
  return {};
}

}  // namespace

// Copies the dirty areas of the last frame into the window; main thread.
void show_frame(WindowState& state) {
  std::expected<void, std::string> shown;
  {
    const std::scoped_lock lock(state.lock);
    shown = show_frame_locked(state);
  }
  if (!shown.has_value()) {
    report_show_failure(state, shown.error());
  }
}

void report_show_failure(WindowState& state, std::string_view reason) {
  if (state.main.show_failure_told || state.guarded.window == nullptr) {
    return;
  }
  state.main.show_failure_told = true;
  const char* const title = SDL_GetWindowTitle(state.guarded.window);
  ngui::details::report_diagnostic(
      std::format("window \"{}\": a frame cannot be shown: {}",
                  title != nullptr ? title : "", reason));
}

}  // namespace ngui::platform::details
