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
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/platform/cpu_presenter.hpp>
#include <libngui/platform/sdl3/private/frame_hit.hpp>
#include <libngui/platform/sdl3/private/interface_scale.hpp>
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

// Device pixels per SDL unit of \a window.
float pixel_density_of(SDL_Window* window) {
  return usable_factor(SDL_GetWindowPixelDensity(window));
}

// The system's scale of \a window, no popup (ADR-165): the size
// the user set for the display where SDL's units are device pixels (Windows,
// X11), 1 where they are logical ones (macOS, Wayland).
float system_scale_of(SDL_Window* window) {
  return usable_factor(usable_factor(SDL_GetWindowDisplayScale(window)) /
                       pixel_density_of(window));
}

// How positions on the screen \a display become logical ones, with the user's
// scale \a user.
DesktopScale desktop_scale_of(SDL_DisplayID display, float user) {
  DesktopScale screen;
  screen.user = user;
  SDL_Rect bounds{};
  if (display != 0 && SDL_GetDisplayBounds(display, &bounds)) {
    screen.origin = {static_cast<float>(bounds.x),
                     static_cast<float>(bounds.y)};
    screen.scale = usable_factor(SDL_GetDisplayContentScale(display));
  }
  return screen;
}

// The same for the screen a window with the logical \a frame belongs to: the
// one with its center, or the nearest.
DesktopScale desktop_scale_for(const gfx::Rect& frame, float user) {
  std::vector<DesktopScale> scales;
  std::vector<gfx::Rect> areas;
  int count = 0;
  SDL_DisplayID* const list = SDL_GetDisplays(&count);
  if (list != nullptr && count > 0) {
    for (const SDL_DisplayID id :
         std::span(list, static_cast<std::size_t>(count))) {
      SDL_Rect bounds{};
      if (!SDL_GetDisplayBounds(id, &bounds)) {
        continue;
      }
      const DesktopScale screen = desktop_scale_of(id, user);
      scales.push_back(screen);
      areas.push_back(to_logical(
          gfx::Rect{static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                    static_cast<float>(bounds.x + bounds.w),
                    static_cast<float>(bounds.y + bounds.h)},
          screen));
    }
  }
  SDL_free(list);
  if (scales.empty()) {
    return {.user = user};
  }
  return scales[nearest_screen(
      areas, {(frame.x0 + frame.x1) / 2, (frame.y0 + frame.y1) / 2})];
}

// SDL's units per logical pixel of \a state's window as it is now, a popup's
// its parent's: the system's scale times the user's; main thread.
float current_interface_scale(const WindowState& state) {
  SDL_Window* window = state.guarded.window;
  if (const std::shared_ptr<WindowState> parent = state.fixed.parent.lock()) {
    window = parent->guarded.window;
  }
  return window != nullptr ? system_scale_of(window) * state.main.user_scale
                           : 1.0F;
}

// Reads position, size and scale of \a state's window into it;
// main thread, with the state's lock held or before others see the state
// (register_window()). Takes the lock of a popup's parent meanwhile.
void update_geometry(WindowState& state) {
  WindowState::Guarded& guarded = state.guarded;
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  SDL_GetWindowPosition(guarded.window, &x, &y);
  SDL_GetWindowSize(guarded.window, &width, &height);
  const float scale = current_interface_scale(state);
  gfx::Point position = {0, 0};
  // A popup's position is relative to its parent's content area.
  if (const std::shared_ptr<WindowState> parent = state.fixed.parent.lock()) {
    const std::scoped_lock lock(parent->lock);
    position = {parent->guarded.frame.x0 +
                    logical_of(x, scale, {guarded.asked_position.x}),
                parent->guarded.frame.y0 +
                    logical_of(y, scale, {guarded.asked_position.y})};
    x += static_cast<int>(std::lround(parent->guarded.native_frame.x0));
    y += static_cast<int>(std::lround(parent->guarded.native_frame.y0));
  } else {
    DesktopScale screen = desktop_scale_of(
        SDL_GetDisplayForWindow(guarded.window), state.main.user_scale);
    screen.scale = system_scale_of(guarded.window);
    position = to_logical(
        gfx::Point{static_cast<float>(x), static_cast<float>(y)}, screen);
    // the position it asked for, if that is there
    const gfx::Point asked = from_logical(guarded.asked_position, screen);
    if (std::lround(asked.x) == x) {
      position.x = guarded.asked_position.x;
    }
    if (std::lround(asked.y) == y) {
      position.y = guarded.asked_position.y;
    }
  }
  const gfx::Size size = {logical_of(width, scale,
                                     {guarded.asked_size.w, guarded.min_size.w,
                                      guarded.max_size.w}),
                          logical_of(height, scale,
                                     {guarded.asked_size.h, guarded.min_size.h,
                                      guarded.max_size.h})};
  guarded.interface_scale = scale;
  guarded.scale = pixel_density_of(guarded.window) * scale;
  guarded.native_frame = {static_cast<float>(x), static_cast<float>(y),
                          static_cast<float>(x + width),
                          static_cast<float>(y + height)};
  guarded.frame = {position.x, position.y, position.x + size.w,
                   position.y + size.h};
  guarded.native.size = size;
  guarded.native.scale = guarded.scale;
  // the window system's frame (not under every window system, e.g. not
  // under Wayland)
  int top = 0;
  int left = 0;
  int bottom = 0;
  int right = 0;
  guarded.outer.reset();
  if (SDL_GetWindowBordersSize(guarded.window, &top, &left, &bottom, &right)) {
    guarded.outer =
        gfx::Rect{guarded.frame.x0 - (static_cast<float>(left) / scale),
                  guarded.frame.y0 - (static_cast<float>(top) / scale),
                  guarded.frame.x1 + (static_cast<float>(right) / scale),
                  guarded.frame.y1 + (static_cast<float>(bottom) / scale)};
  }
}

// Gives SDL the size limits of \a state's window in its units, at the scale
// the window has now; main thread, with the state's lock held.
void apply_size_limits(const WindowState& state) {
  const float scale = current_interface_scale(state);
  // SDL: 0 is no limit; sizes beyond int are no limit either.
  const auto limit = [scale](float size) {
    return size >= layout::size_unlimited || !(size > 0)
               ? 0
               : units_of(size, scale);
  };
  const gfx::Size min = state.guarded.min_size;
  const gfx::Size max = state.guarded.max_size;
  SDL_SetWindowMinimumSize(state.guarded.window, limit(min.w), limit(min.h));
  // Workaround (SDL 3.4.20 of the vcpkg baseline, GNOME 46):
  // With one side limited, SDL tells X11's window manager 0 for
  // the other, which it takes as 0 (GNOME's Mutter then keeps the
  // window at its minimum height): the largest side X11 has instead.
  // No issue is filed with SDL. It can go when SDL leaves the other
  // side out of WM_NORMAL_HINTS or writes a usable maximum itself:
  // SdlX11WindowTest.OneLimitedSideLeavesTheOtherFree reads the hints
  // as the window manager does and read 0 there without this.
  int max_width = limit(max.w);
  int max_height = limit(max.h);
  constexpr int largest_side = 32767;
  if (max_width == 0 && max_height != 0) {
    max_width = largest_side;
  } else if (max_height == 0 && max_width != 0) {
    max_height = largest_side;
  }
  SDL_SetWindowMaximumSize(state.guarded.window, max_width, max_height);
}

// Moves \a state's window to WindowState::Guarded::asked_position; main
// thread, with the state's lock held or before others see the state.
void place_window(const WindowState& state) {
  const WindowState::Guarded& guarded = state.guarded;
  const gfx::Point asked = guarded.asked_position;
  if (state.fixed.parent.lock() != nullptr) {
    const float scale = current_interface_scale(state);
    SDL_SetWindowPosition(guarded.window, units_of(asked.x, scale),
                          units_of(asked.y, scale));
    return;
  }
  const DesktopScale screen =
      desktop_scale_for({asked.x, asked.y, asked.x + guarded.asked_size.w,
                         asked.y + guarded.asked_size.h},
                        state.main.user_scale);
  const gfx::Point where = from_logical(asked, screen);
  SDL_SetWindowPosition(guarded.window, static_cast<int>(std::lround(where.x)),
                        static_cast<int>(std::lround(where.y)));
}

// Gives \a state's window the pixels its logical size has at the scale it has
// now, unless the window system dictates its size; main thread, with the
// state's lock held or before others see the state.
void keep_logical_size(const WindowState& state) {
  const WindowState::Guarded& guarded = state.guarded;
  if ((SDL_GetWindowFlags(guarded.window) &
       (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) != 0) {
    return;
  }
  const float scale = current_interface_scale(state);
  const int width = units_of(guarded.asked_size.w, scale);
  const int height = units_of(guarded.asked_size.h, scale);
  int now_width = 0;
  int now_height = 0;
  SDL_GetWindowSize(guarded.window, &now_width, &now_height);
  if (width != now_width || height != now_height) {
    SDL_SetWindowSize(guarded.window, width, height);
  }
}

// Keeps \a state's window, which the user's scale enlarges, on its screen: one
// the user can resize asks for no more than the area free of panels, less the
// window system's frame, and one that would reach beyond its right or lower
// edge moves back. The size is set by keep_logical_size() afterwards; main
// thread, with the state's lock held.
void fit_on_screen(WindowState& state) {
  WindowState::Guarded& guarded = state.guarded;
  SDL_Rect area{};
  if ((SDL_GetWindowFlags(guarded.window) &
       (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) != 0 ||
      !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(guarded.window),
                                  &area)) {
    return;
  }
  int top = 0;
  int left = 0;
  int bottom = 0;
  int right = 0;
  if (SDL_GetWindowBordersSize(guarded.window, &top, &left, &bottom, &right)) {
    area = {.x = area.x + left,
            .y = area.y + top,
            .w = area.w - left - right,
            .h = area.h - top - bottom};
  }
  if (area.w <= 0 || area.h <= 0) {
    return;
  }
  const float scale = current_interface_scale(state);
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  SDL_GetWindowPosition(guarded.window, &x, &y);
  SDL_GetWindowSize(guarded.window, &width, &height);
  const bool resizable =
      (SDL_GetWindowFlags(guarded.window) & SDL_WINDOW_RESIZABLE) != 0;
  // along one side: the asked length kept to the screen's, the place moved
  const auto fit = [scale, resizable](float& asked, float smallest, int now,
                                      int from, int length, int place) {
    if (units_of(asked, scale) <= now) {
      return place;
    }
    if (resizable && units_of(asked, scale) > length) {
      asked = std::max({static_cast<float>(length) / scale, smallest,
                        static_cast<float>(now) / scale});
    }
    const int beyond = place + units_of(asked, scale) - (from + length);
    return beyond > 0 ? std::max(std::min(place, from), place - beyond) : place;
  };
  const int to_x =
      fit(guarded.asked_size.w, guarded.min_size.w, width, area.x, area.w, x);
  const int to_y =
      fit(guarded.asked_size.h, guarded.min_size.h, height, area.y, area.h, y);
  if (to_x != x || to_y != y) {
    SDL_SetWindowPosition(guarded.window, to_x, to_y);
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
  const DesktopScale screen = desktop_scale_of(display, state.main.user_scale);
  const gfx::Rect frame = to_logical(
      gfx::Rect{static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                static_cast<float>(bounds.x + bounds.w),
                static_cast<float>(bounds.y + bounds.h)},
      screen);
  if (frame == state.main.screen_frame &&
      screen.interface_scale() == state.main.screen_scale) {
    return false;
  }
  state.main.screen_frame = frame;
  state.main.screen_scale = screen.interface_scale();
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
  // the scale is written on this thread only
  const float scale = state->guarded.interface_scale;
  const SDL_HitTestResult hit = details::hit_of(
      state->hits.layout, {static_cast<float>(area->x) / scale,
                           static_cast<float>(area->y) / scale});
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
// outside \a input (a frame's shadow, in SDL's units), as SDL's window shape
// does where the window system can; no shape when \a input covers the window;
// main thread. Under macOS, Wayland and X11 natively: SDL's renderer, which
// shows the window there, would also mask the window with SDL's shape and so
// erase the shadow. Without the native way there (no headers when NewGUI was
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

// Fills the column and the row a surface may have more than the frame with the
// pixels beside them. Under Wayland with a fractional density, the logical
// size times the user's scale is rounded to SDL's units and these to pixels,
// the frame's size at once: they may differ by one, and the edge stayed black.
void repeat_edges(const PixelTarget& target, std::int32_t width,
                  std::int32_t height) {
  constexpr std::size_t pixel = 4;
  if (width > 0 && target.width == width + 1) {
    const std::size_t last = static_cast<std::size_t>(width) * pixel;
    for (std::int32_t y = 0; y < std::min(height, target.height); y++) {
      const std::span<std::byte> row = target.bytes.subspan(
          static_cast<std::size_t>(y) * target.stride, last + pixel);
      std::ranges::copy(row.subspan(last - pixel, pixel),
                        row.subspan(last).begin());
    }
  }
  if (height > 0 && target.height == height + 1) {
    const std::size_t length = static_cast<std::size_t>(target.width) * pixel;
    const std::size_t below = static_cast<std::size_t>(height) * target.stride;
    std::ranges::copy(target.bytes.subspan(below - target.stride, length),
                      target.bytes.subspan(below).begin());
  }
}

// The changed areas of \a state's frame on \a surface, with the edges
// repeat_edges() filled; its lock is held.
std::vector<SDL_Rect> changed_areas(const WindowState& state,
                                    const SDL_Surface& surface) {
  const WindowState::Guarded& guarded = state.guarded;
  const int more_width = surface.w == guarded.width + 1 ? 1 : 0;
  const int more_height = surface.h == guarded.height + 1 ? 1 : 0;
  std::vector<SDL_Rect> rects;
  rects.reserve(guarded.dirty.size());
  for (const gfx::IntRect& area : guarded.dirty) {
    rects.push_back(
        {.x = area.x0,
         .y = area.y0,
         .w = area.width() + (area.x1 == guarded.width ? more_width : 0),
         .h = area.height() + (area.y1 == guarded.height ? more_height : 0)});
  }
  return rects;
}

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
    repeat_edges(target, source.width, source.height);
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

  const std::vector<SDL_Rect> rects = changed_areas(state, *surface);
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
