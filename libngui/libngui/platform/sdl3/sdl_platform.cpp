/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/platform/sdl_platform.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/cursor.hpp>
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
#include <libngui/platform/sdl3/private/system_accent.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/environment.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/function_symbol.hpp>
#include <libngui/private/platform_event.hpp>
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

namespace ngui::platform {

namespace {

// The state of one window, shared by the window object, the work queued
// for the main thread and the event routing, so that none of them outlives
// what it uses. SDL objects are touched on the main thread only.
//
// Invariant: the locks of this file and their order, which nothing checks:
// - WindowState::lock guards the fields of its window, except those that
//   belong to frame_lock or to the main thread alone, as they say. What
//   only the main thread writes (window, gl, the geometry) it writes under
//   the lock and may read without it; other threads read it under the lock.
// - A third kind is set before register_window() publishes the window and
//   not changed while its SdlWindow lives (id, parent, native, x11_drops,
//   cocoa, the accessibility pointer): any thread may read it without the
//   lock through the SdlWindow. Only the task of ~SdlWindow resets one of
//   them, when no member of the SdlWindow runs any more.
// - Only the main thread holds two of these locks at once. Any other thread
//   takes one at a time: present() and present_list() leave the window's
//   lock before they queue work, which takes PlatformState::lock.
// - On the main thread a popup's lock comes before its parent's
//   (update_geometry(), move_to()) and a window's lock before
//   PlatformState::lock (~SdlWindow). The locks of two windows that are not
//   popup and parent are never held together (send_behind()).
// - PlatformState::lock is a leaf: nothing is locked while it is held, so
//   send_screen_changes() collects the windows under it and locks each one
//   afterwards. frame_lock is a leaf too; SDL's hit test takes it while the
//   main thread may hold the window's lock, never the other way round.
// - PlatformState's accent_lock and notify_lock guard only what their
//   comments name and are not held together with any of the locks above.
//
// The fields stay grouped by their use; there is one per window.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
struct WindowState {
  std::mutex lock;
  SDL_Window* window = nullptr;
  SDL_WindowID id = 0;
  // The window a popup belongs to; SDL places popups relative to it.
  std::weak_ptr<WindowState> parent;
  Messenger target;
  gfx::Rect frame = {0, 0, 0, 0};
  // the window with the window system's frame, if SDL tells it
  std::optional<gfx::Rect> outer;
  float scale = 1;
  // the scale its window knows: scale() when the window was made, then the
  // "be:scale" of the last msg_window_resized sent to it. A pixel density
  // that differs from it is told (translation_context()).
  float told_scale = 1;
  gfx::extension::NativeWindow native;
  // the screen it is on, as msg_screen_changed told it last (main thread)
  gfx::Rect screen_frame = {0, 0, 0, 0};
  float screen_scale = 0;

  // The pixels of the last frame, as present() copied them, and the
  // device-pixel areas not shown yet.
  std::vector<std::byte> pixels;
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::size_t stride = 0;
  gfx::extension::PixelFormat format =
      gfx::extension::PixelFormat::bgra8_premul;
  std::vector<gfx::IntRect> dirty;
  bool show_queued = false;
  // The size of SDL's window surface the last frame went into: SDL makes
  // a new, empty one when the window's size changes.
  int surface_width = 0;
  int surface_height = 0;

  // Phase G: a window whose lists the main thread renders on the GPU,
  // through the window's OpenGL context (SDL allows OpenGL only there).
  // gl is set before the window is published and reset on the main thread
  // under `lock` when the window closes; as a context only the main thread
  // uses it, other threads only test it for nullptr, under `lock`
  // (draws_lists(), present_list()). gpu_surface belongs to the main thread
  // alone. The window thread hands over the next frame (present_list()).
  SDL_GLContext gl = nullptr;
  gfx::extension::SurfaceRef gpu_surface;
  gfx::DisplayListRef pending_frame;
  gfx::Color pending_clear = {1, 1, 1, 1};
  bool render_queued = false;
  // the frame shown last, for read_shown_frame(); main thread only
  gfx::DisplayListRef shown_frame;
  gfx::Color shown_clear = {1, 1, 1, 1};
#ifdef LIBNGUI_WITH_ACCESSKIT
  // assistive technology (windows, not popups): made by register_window()
  // before the window is published and freed by the task of ~SdlWindow,
  // both on the main thread. The pointer is read without the lock on the
  // caller's thread (is_accessibility_active(), update_accessibility()),
  // since it does not change while the SdlWindow lives; the bridge's own
  // members may be called from any thread.
  std::unique_ptr<details::AccessKitBridge> accessibility;
#endif
#ifdef _WIN32
  // NewGUI's OLE drop target in place of SDL's (windows, not popups):
  // registered and revoked on the main thread under `lock`; other threads
  // test it for nullptr under `lock` (can_drag_to_system())
  void* drop_target = nullptr;
#endif
#ifdef LIBNGUI_WITH_X11_DND
  // an X11 window (not a popup) that takes drops and drags out with XDND
  bool x11_drops = false;
#endif
  // the frame its Window draws (WindowFrames::look), for SDL's hit test,
  // under a lock of its own: SDL asks while it handles events, when the
  // main thread may hold the window's
  std::mutex frame_lock;
  extension::WindowFrameLayout frame_layout;
  bool hit_test = false;
  // the last answer of frame_hit_test(), for NGUI_TRACE_FRAME
  SDL_HitTestResult last_hit = SDL_HITTEST_NORMAL;
#ifdef __APPLE__
  // an NSWindow of SDL's Cocoa driver (not a popup): its menus go into
  // the application's menu bar, as its Window passed them on
  bool cocoa = false;
  std::vector<extension::SystemMenuItem> system_menus;
#endif
};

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

// Whether \a event may change the screen a window is on.
bool changes_screens(const SDL_Event& event) {
  switch (event.type) {
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
      return true;
    default:
      return false;
  }
}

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

}  // namespace

// What the platform and its windows share; the windows keep it alive, but
// not SDL: once ~SdlPlatform has shut SDL down, nothing here may be used
// any more, and the windows have to be gone by then
// (Platform::create_platform_window()). The fields stay grouped by their
// use; there is one per process.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding)
class details::PlatformState {
 public:
  // Made by SdlPlatform::create(): on the main thread, SDL's video
  // initialized.
  PlatformState()
      : main_thread(std::this_thread::get_id()),
        wake_event(SDL_RegisterEvents(1)),
        drop_data_event(SDL_RegisterEvents(1)),
        video_driver(SdlPlatform::video_driver()) {}

  // The four below are fixed from then on and read from any thread.
  const std::thread::id main_thread;
  const std::uint32_t wake_event;
  // a drop with all its data (details::DropPayload says who pushes and who
  // frees it)
  const std::uint32_t drop_data_event;
  // SDL's video driver; SDL tells it on the main thread only
  const std::string video_driver;
  // whether one of the windows had the input focus after the last events
  // (msg_app_activated); only the main thread uses it
  bool app_active = false;
  std::atomic<bool> wake_pending = false;
  // Invariant: guards work and windows. A leaf: nothing is locked while it
  // is held (the order of the locks stands at WindowState).
  std::mutex lock;
  std::deque<std::function<void()>> work;
  std::map<SDL_WindowID, std::weak_ptr<WindowState>> windows;
  // the cursors made so far (main thread only): system ones by Haiku's
  // StandardCursor, the image cursor shown last
  std::map<std::uint8_t, SDL_Cursor*> system_cursors;
  SDL_Cursor* image_cursor = nullptr;
  // Phase G: whether new windows render on the GPU (NGUI_RENDERER=gpu,
  // set_gpu_rendering()); the backend that renders them and the fonts it
  // has, main thread only, made on first use
  std::atomic<bool> gpu_wanted = false;
  std::unique_ptr<gfx::extension::Backend> gpu_backend;
  bool gpu_backend_tried = false;
  std::unordered_set<gfx::FontId> gpu_fonts;
  bool gpu_warned = false;
#ifdef __APPLE__
  // the window whose menus the menu bar shows (main thread only)
  std::weak_ptr<WindowState> menu_owner;
#endif
  // guards app_id and notifications
  std::mutex notify_lock;
  // the application's ID (set_app_metadata()), under notify_lock: the
  // notifications' desktop-entry
  std::string app_id;
  // the system's notifications, made on first use, under notify_lock: the
  // desktop's over D-Bus on Linux, the icon in the notification area on
  // Windows, UNUserNotificationCenter on macOS
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  std::unique_ptr<details::DbusNotifications> notifications;
#elif defined(_WIN32)
  std::unique_ptr<details::WinNotifications> notifications;
#elif defined(__APPLE__)
  std::unique_ptr<details::CocoaNotifications> notifications;
#endif
  // guards accent_asked and accent
  std::mutex accent_lock;
  // whether accent was asked for (accent_color()), under accent_lock
  bool accent_asked = false;
  // the system's accent color, asked on first use, under accent_lock;
  // nullptr where it cannot be asked
  std::unique_ptr<details::SystemAccent> accent;

  // The backend with GPU surfaces that renders GPU windows, or nullptr;
  // on the main thread.
  gfx::extension::Backend* ensure_gpu_backend() {
    if (!gpu_backend_tried) {
      gpu_backend_tried = true;
      auto backend = gfx::BackendRegistry::get_default().create_preferred({});
      if (backend.has_value() && (*backend)->capabilities().gpu_surfaces) {
        gpu_backend = std::move(*backend);
      }
    }
    return gpu_backend.get();
  }

  // Hands the fonts of the text system to the GPU backend, those it does
  // not have yet; on the main thread.
  void add_gpu_fonts() {
    for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
      if (gpu_fonts.insert(font.id).second) {
        (void)gpu_backend->add_font(font.id, font.data, font.face_index);
      }
    }
  }

  bool on_main_thread() const {
    return std::this_thread::get_id() == main_thread;
  }

  void wake() {
    // One pending wake event is enough.
    if (wake_pending.exchange(true)) {
      return;
    }
    SDL_Event event{};
    event.type = wake_event;
    SDL_PushEvent(&event);
  }

  void queue(std::function<void()> task) {
    {
      const std::scoped_lock guard(lock);
      work.push_back(std::move(task));
    }
    wake();
  }

  // Runs the work queued so far, one task at a time: a task that waits
  // for a window runs the tasks after it meanwhile (run_queued_work()), in
  // their order.
  void run_work() {
    std::size_t count = 0;
    {
      const std::scoped_lock guard(lock);
      count = work.size();
    }
    for (; count > 0; count--) {
      std::function<void()> task;
      {
        const std::scoped_lock guard(lock);
        if (work.empty()) {
          return;
        }
        task = std::move(work.front());
        work.pop_front();
      }
      task();
    }
  }

  // Runs \a task on the main thread and returns its result; from the
  // main thread directly. An exception of \a task reaches the caller.
  // A queued task is never dropped unrun, so the caller sees no
  // std::future_error: the queue lives in this state, which the caller
  // holds, and ~SdlPlatform runs what is queued before it shuts SDL down.
  // A call that came after that would wait for ever, since no main thread
  // takes the queue any more. NewGUI's own callers hold the platform for
  // the length of their call (ADR-003), and the windows are gone by then.
  //
  // Workaround (GCC 13, -Wfree-nonheap-object): a promise, not
  // std::packaged_task: the packaged task moves the result out of a
  // temporary and destroys that, and GCC 13 at -O3 misreads the
  // destruction of a moved-from std::vector in it as operator delete on an
  // object not on the heap (-Wfree-nonheap-object, for
  // read_shown_frame()'s ShownFrame). It can go once every GCC of the
  // matrix builds std::packaged_task here with warnings as errors; whether
  // GCC 14 and later still warn was not tried.
  template <typename Task>
  auto on_main(Task task) -> decltype(task()) {
    using Result = decltype(task());
    if (on_main_thread()) {
      return task();
    }
    struct Call {
      Task task;
      std::promise<Result> promise;
    };
    auto call = std::make_shared<Call>(std::move(task), std::promise<Result>{});
    auto result = call->promise.get_future();
    queue([call] {
      try {
        if constexpr (std::is_void_v<Result>) {
          call->task();
          call->promise.set_value();
        } else {
          call->promise.set_value(call->task());
        }
      } catch (...) {
        call->promise.set_exception(std::current_exception());
      }
    });
    return result.get();
  }

  // Shows \a shape; on the main thread.
  void apply_cursor(const extension::CursorSpec& shape) {
    apply_cursor_on_main(shape);
#ifdef LIBNGUI_WITH_X11_DND
    // a drag to other applications keeps its cursor
    details::show_x11_drag_cursor();
#endif
  }

  void apply_cursor_on_main(const extension::CursorSpec& shape) {
    if (shape.image != nullptr) {
      const extension::CursorImage& image = *shape.image;
      if (image.width <= 0 || image.height <= 0 ||
          image.rgba.size() != static_cast<std::size_t>(image.width) *
                                   static_cast<std::size_t>(image.height) * 4) {
        return;
      }
      std::vector<std::uint8_t> pixels = image.rgba;
      SDL_Surface* surface = SDL_CreateSurfaceFrom(
          image.width, image.height, SDL_PIXELFORMAT_RGBA32, pixels.data(),
          image.width * 4);
      if (surface == nullptr) {
        return;
      }
      SDL_Cursor* cursor =
          SDL_CreateColorCursor(surface, static_cast<int>(image.hotspot.x),
                                static_cast<int>(image.hotspot.y));
      SDL_DestroySurface(surface);
      if (cursor == nullptr) {
        return;
      }
      SDL_SetCursor(cursor);
      if (image_cursor != nullptr) {
        SDL_DestroyCursor(image_cursor);
      }
      image_cursor = cursor;
      return;
    }
    if (SDL_Cursor* cursor = system_cursor(shape.system)) {
      SDL_SetCursor(cursor);
    }
  }

  // The SDL cursor of a StandardCursor value, made on first use; nullptr if SDL
  // has none.
  SDL_Cursor* system_cursor(std::uint8_t id) {
    const auto found = system_cursors.find(id);
    if (found != system_cursors.end()) {
      return found->second;
    }
    SDL_Cursor* cursor = nullptr;
    if (id == static_cast<std::uint8_t>(StandardCursor::no_cursor)) {
      // a transparent pixel (SDL has no such system cursor; hiding it
      // would mix with hide_cursor())
      std::array<std::uint8_t, 4> clear = {0, 0, 0, 0};
      SDL_Surface* surface =
          SDL_CreateSurfaceFrom(1, 1, SDL_PIXELFORMAT_RGBA32, clear.data(), 4);
      if (surface != nullptr) {
        cursor = SDL_CreateColorCursor(surface, 0, 0);
        SDL_DestroySurface(surface);
      }
    } else {
      cursor = SDL_CreateSystemCursor(system_cursor_for(id));
    }
    if (cursor != nullptr) {
      system_cursors[id] = cursor;
    }
    return cursor;
  }

  // The nearest SDL cursor of a StandardCursor value; the arrow for a value
  // that is none. Without a default, so that the compiler asks for a place
  // here when StandardCursor gets a new enumerator (-Wswitch).
  static SDL_SystemCursor system_cursor_for(std::uint8_t id) {
    switch (static_cast<StandardCursor>(id)) {
      case StandardCursor::i_beam:
      case StandardCursor::i_beam_horizontal:
        return SDL_SYSTEM_CURSOR_TEXT;
      case StandardCursor::cross_hair:
        return SDL_SYSTEM_CURSOR_CROSSHAIR;
      case StandardCursor::follow_link:
        return SDL_SYSTEM_CURSOR_POINTER;
      case StandardCursor::grab:
      case StandardCursor::grabbing:
      case StandardCursor::move:
        return SDL_SYSTEM_CURSOR_MOVE;
      case StandardCursor::not_allowed:
        return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
      case StandardCursor::progress:
        return SDL_SYSTEM_CURSOR_PROGRESS;
      case StandardCursor::resize_north:
        return SDL_SYSTEM_CURSOR_N_RESIZE;
      case StandardCursor::resize_east:
        return SDL_SYSTEM_CURSOR_E_RESIZE;
      case StandardCursor::resize_south:
        return SDL_SYSTEM_CURSOR_S_RESIZE;
      case StandardCursor::resize_west:
        return SDL_SYSTEM_CURSOR_W_RESIZE;
      case StandardCursor::resize_north_east:
        return SDL_SYSTEM_CURSOR_NE_RESIZE;
      case StandardCursor::resize_north_west:
        return SDL_SYSTEM_CURSOR_NW_RESIZE;
      case StandardCursor::resize_south_east:
        return SDL_SYSTEM_CURSOR_SE_RESIZE;
      case StandardCursor::resize_south_west:
        return SDL_SYSTEM_CURSOR_SW_RESIZE;
      case StandardCursor::resize_north_south:
        return SDL_SYSTEM_CURSOR_NS_RESIZE;
      case StandardCursor::resize_east_west:
        return SDL_SYSTEM_CURSOR_EW_RESIZE;
      case StandardCursor::resize_north_east_south_west:
        return SDL_SYSTEM_CURSOR_NESW_RESIZE;
      case StandardCursor::resize_north_west_south_east:
        return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
      case StandardCursor::system_default:
      // SDL has no context menu, copy, link, help or zoom cursor
      case StandardCursor::context_menu:
      case StandardCursor::copy:
      case StandardCursor::help:
      case StandardCursor::zoom_in:
      case StandardCursor::zoom_out:
      case StandardCursor::create_link:
      // never asked here: system_cursor() shows a transparent pixel for it
      case StandardCursor::no_cursor:
        return SDL_SYSTEM_CURSOR_DEFAULT;
    }
    return SDL_SYSTEM_CURSOR_DEFAULT;
  }

  // Frees the cursors; on the main thread, before SDL_Quit().
  void destroy_cursors() {
    for (const auto& [id, cursor] : system_cursors) {
      SDL_DestroyCursor(cursor);
    }
    system_cursors.clear();
    if (image_cursor != nullptr) {
      SDL_DestroyCursor(image_cursor);
    }
    image_cursor = nullptr;
  }
};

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

// A window the CPU presenter draws, popup if \a parent is given (\a x and
// \a y then relative to it). Without a graphics context of SDL: under macOS
// SDL gives a window without one of OpenGL, Metal or Vulkan an OpenGL
// context, which fails where there is no OpenGL (the offscreen driver
// without EGL).
SDL_Window* create_cpu_window(const std::string& title, int width, int height,
                              SDL_WindowFlags flags,
                              SDL_Window* parent = nullptr, int x = 0,
                              int y = 0) {
  const SDL_PropertiesID properties = SDL_CreateProperties();
  if (properties == 0) {
    return nullptr;
  }
  (void)SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING,
                              title.c_str());
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER,
                              width);
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER,
                              height);
  (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                              static_cast<Sint64>(flags));
  (void)SDL_SetBooleanProperty(
      properties, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN,
      true);
  if (parent != nullptr) {
    (void)SDL_SetPointerProperty(properties,
                                 SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent);
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
    (void)SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
  }
  SDL_Window* window = SDL_CreateWindowWithProperties(properties);
  SDL_DestroyProperties(properties);
  // The surface now, while the window is hidden: SDL may back it with an
  // OpenGL renderer and then makes the window anew (SDL_RecreateWindow()),
  // which hides and shows it again. Done at the first frame, after show(),
  // that took the focus away for a moment (a window that closes when it
  // loses the focus closed at once).
  if (window != nullptr) {
    (void)SDL_GetWindowSurface(window);
  }
  return window;
}

// Phase G: a window with an OpenGL context and a GPU surface over it, or
// why there is none; on the main thread.
struct GpuWindow {
  SDL_Window* window = nullptr;
  SDL_GLContext gl = nullptr;
  gfx::extension::SurfaceRef surface;
};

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

#ifdef __APPLE__
// Puts the menus of \a state's window into the application's menu bar: when
// it got the focus, or when it changed them and is the window in front (or
// none was yet); main thread.
void show_menus_of(details::PlatformState& platform,
                   const std::shared_ptr<WindowState>& state, bool focused) {
  const std::shared_ptr<WindowState> owner = platform.menu_owner.lock();
  if (!focused && owner != nullptr && owner != state) {
    return;
  }
  std::vector<extension::SystemMenuItem> menus;
  Messenger target;
  {
    const std::scoped_lock lock(state->lock);
    if (state->window == nullptr || !state->cocoa) {
      return;
    }
    menus = state->system_menus;
    target = state->target;
  }
  platform.menu_owner = state;
  details::install_menu_bar(menus, target);
}
#endif

// A window of SdlPlatform. Its members only copy state under the window's
// lock or hand work to the main thread without waiting for it; only
// read_shown_frame() waits (on_main()).
class SdlWindow final : public extension::PlatformWindow {
 public:
  SdlWindow(std::shared_ptr<details::PlatformState> platform,
            std::shared_ptr<WindowState> state)
      : platform_(std::move(platform)), state_(std::move(state)) {}

  ~SdlWindow() override {
    const std::shared_ptr<WindowState> state = state_;
    const std::shared_ptr<details::PlatformState> platform = platform_;
    run_on_main([state, platform] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      {
        const std::scoped_lock guard(platform->lock);
        platform->windows.erase(state->id);
      }
#ifdef LIBNGUI_WITH_ACCESSKIT
      // before the window it subclasses
      state->accessibility.reset();
#endif
#ifdef _WIN32
      if (state->drop_target != nullptr) {
        details::revoke_drop_target(
            // the platform layer keeps the HWND as an integer
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            reinterpret_cast<void*>(state->native.window), state->drop_target);
        state->drop_target = nullptr;
      }
#endif
#ifdef LIBNGUI_WITH_X11_DND
      if (state->x11_drops) {
        details::forget_x11_drops(state->window);
      }
#endif
#ifdef __APPLE__
      if (state->cocoa) {
        details::forget_cocoa_drops(state->window);
      }
      // its menus leave the menu bar with it
      if (platform->menu_owner.lock() == state) {
        platform->menu_owner.reset();
        details::install_menu_bar({}, Messenger());
      }
#endif
      // the GPU surface with its context current, then the context
      if (state->gl != nullptr) {
        (void)SDL_GL_MakeCurrent(state->window, state->gl);
        state->gpu_surface.reset();
        state->pending_frame.reset();
        state->shown_frame.reset();
        (void)SDL_GL_DestroyContext(state->gl);
        state->gl = nullptr;
      }
      SDL_DestroyWindow(state->window);
      state->window = nullptr;
    });
  }
  SdlWindow(const SdlWindow&) = delete;
  SdlWindow& operator=(const SdlWindow&) = delete;
  SdlWindow(SdlWindow&&) = delete;
  SdlWindow& operator=(SdlWindow&&) = delete;

  [[nodiscard]] bool can_drag_to_system() const override {
#ifdef _WIN32
    const std::scoped_lock lock(state_->lock);
    return state_->drop_target != nullptr;
#elif defined(__APPLE__)
    const std::scoped_lock lock(state_->lock);
    return state_->cocoa;
#elif defined(LIBNGUI_WITH_X11_DND)
    const std::scoped_lock lock(state_->lock);
    return state_->x11_drops;
#else
    return false;
#endif
  }

  std::expected<void, Error> start_system_drag(
      std::vector<extension::DragItem> items) override {
#ifdef _WIN32
    if (!can_drag_to_system()) {
      return failure(ErrorCode::not_supported,
                     "no drags to other applications");
    }
    // OLE's modal drag on the main thread; the release it takes comes to
    // the window afterwards
    run_on_main([state = state_, items = std::move(items)] {
      details::run_system_drag(items);
      float x = 0;
      float y = 0;
      (void)SDL_GetGlobalMouseState(&x, &y);
      Message up(msg_mouse_up);
      Messenger target;
      {
        const std::scoped_lock lock(state->lock);
        const float scale = state->scale > 0 ? state->scale : 1;
        (void)up.add_point("where", {x / scale - state->frame.x0,
                                     y / scale - state->frame.y0});
        target = state->target;
      }
      (void)up.add_int32("buttons", 0);
      ngui::details::PlatformEventMark::set(up);
      (void)target.send_message(up);
    });
    return {};
#elif defined(__APPLE__)
    if (!can_drag_to_system()) {
      return failure(ErrorCode::not_supported,
                     "no drags to other applications");
    }
    // an NSDraggingSession from the window's content view; it runs on
    // its own, and gives the window the release when it ends
    run_on_main([state = state_, items = std::move(items)] {
      SDL_Window* window = nullptr;
      Messenger target;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
        target = state->target;
      }
      if (window != nullptr) {
        (void)details::start_cocoa_drag(window, items, target);
      }
    });
    return {};
#elif defined(LIBNGUI_WITH_X11_DND)
    if (!can_drag_to_system()) {
      return failure(ErrorCode::not_supported,
                     "no drags to other applications");
    }
    // XDND from the window, following the pointer while SDL keeps it
    // grabbed; the release comes to the window as usual
    run_on_main([state = state_, items = std::move(items)] {
      SDL_Window* window = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
      }
      if (window != nullptr) {
        (void)details::start_x11_drag(window, items);
      }
    });
    return {};
#else
    (void)items;
    return failure(ErrorCode::not_supported, "no drags to other applications");
#endif
  }

  [[nodiscard]] bool has_system_menu_bar() const override {
#ifdef __APPLE__
    const std::scoped_lock lock(state_->lock);
    return state_->cocoa;
#else
    return false;
#endif
  }

  void set_materials(
      const std::vector<extension::MaterialArea>& areas) override {
#ifdef __APPLE__
    // NewGUI (18.20): NSVisualEffectViews behind SDL's view
    run_on_main([state = state_, areas] {
      SDL_Window* window = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
      }
      if (window == nullptr) {
        return;
      }
      void* const ns_window =
          SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                 SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
      details::set_materials_cocoa(std::bit_cast<std::uintptr_t>(ns_window),
                                   areas);
    });
#else
    (void)areas;
#endif
  }

  void set_frame_layout(const extension::WindowFrameLayout& layout) override {
    bool install = false;
    {
      const std::scoped_lock lock(state_->frame_lock);
      state_->frame_layout = layout;
      install = !state_->hit_test;
      state_->hit_test = true;
    }
    // NewGUI (18.16): clicks through a shadow around the frame
    run_on_main([state = state_, input = layout.input] {
      SDL_Window* window = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
      }
      apply_input_shape(window, input);
    });
    if (!install) {
      return;
    }
    // the window system moves and resizes by the frame's areas
    run_on_main([state = state_] {
      SDL_Window* window = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
      }
      if (window != nullptr) {
        (void)SDL_SetWindowHitTest(window, &frame_hit_test, state.get());
      }
    });
  }

  void set_system_menu_bar(
      std::vector<extension::SystemMenuItem> menus) override {
#ifdef __APPLE__
    {
      const std::scoped_lock lock(state_->lock);
      state_->system_menus = std::move(menus);
    }
    run_on_main([state = state_, platform = platform_] {
      show_menus_of(*platform, state, false);
    });
#else
    (void)menus;
#endif
  }

  [[nodiscard]] bool draws_lists() const override {
    const std::scoped_lock lock(state_->lock);
    return state_->gl != nullptr;
  }

  std::expected<void, Error> present_list(gfx::DisplayListRef frame,
                                          const gfx::Color& clear) override {
    {
      const std::scoped_lock lock(state_->lock);
      if (state_->window == nullptr) {
        return failure(ErrorCode::not_found, "the window is closed");
      }
      if (state_->gl == nullptr) {
        return failure(ErrorCode::not_supported, "the window draws on the CPU");
      }
      // only the newest frame is drawn
      state_->pending_frame = std::move(frame);
      state_->pending_clear = clear;
      if (state_->render_queued) {
        return {};
      }
      state_->render_queued = true;
    }
    platform_->queue([state = state_, platform = platform_] {
      show_gpu_frame(*platform, *state);
    });
    return {};
  }

  std::expected<extension::ShownFrame, Error> read_shown_frame() override {
    return platform_->on_main([state = state_, platform = platform_] {
      return read_gpu_frame(*platform, *state);
    });
  }

  void set_text_input_area(gfx::Rect rect, std::int32_t cursor) override {
    run_on_main([state = state_, rect, cursor] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      const SDL_Rect area{static_cast<int>(std::lround(rect.x0)),
                          static_cast<int>(std::lround(rect.y0)),
                          static_cast<int>(std::lround(rect.width())),
                          static_cast<int>(std::lround(rect.height()))};
      (void)SDL_SetTextInputArea(state->window, &area, cursor);
    });
  }

  void activate() override {
    run_on_main([state = state_] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        (void)SDL_RaiseWindow(state->window);
      }
    });
  }

  [[nodiscard]] bool is_accessibility_active() const override {
#ifdef LIBNGUI_WITH_ACCESSKIT
    return state_->accessibility != nullptr &&
           state_->accessibility->is_active();
#else
    return false;
#endif
  }

  void update_accessibility(
      const accessibility::AccessibleTree& tree) override {
#ifdef LIBNGUI_WITH_ACCESSKIT
    if (state_->accessibility == nullptr) {
      return;
    }
    float scale = 1;
    {
      const std::scoped_lock lock(state_->lock);
      scale = state_->scale;
    }
    state_->accessibility->set_tree(tree, scale);
    run_on_main([state = state_] {
      details::AccessKitBridge* bridge = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        if (state->window != nullptr) {
          bridge = state->accessibility.get();
        }
      }
      // Without the window's lock, which window threads wait for: the
      // adapter calls update() back, which builds the whole tree under the
      // bridge's own lock, and on Windows and macOS raises its events into
      // the system. No handler of the bridge takes the window's lock; the
      // short calls set_bounds() and set_focused() take no handler and are
      // made with it held (track_window_message()).
      if (bridge != nullptr) {
        bridge->push();
      }
    });
#else
    (void)tree;
#endif
  }

  void clear_composition() override {
    run_on_main([state = state_] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        (void)SDL_ClearComposition(state->window);
      }
    });
  }

  void set_title(std::string_view title) override {
    run_on_main([state = state_, text = std::string(title)] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        SDL_SetWindowTitle(state->window, text.c_str());
      }
    });
  }

  void show() override {
    run_on_main([state = state_] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        SDL_ShowWindow(state->window);
      }
    });
  }

  void hide() override {
    run_on_main([state = state_] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        SDL_HideWindow(state->window);
      }
    });
  }

  std::expected<void, Error> send_behind(
      extension::PlatformWindow* other) override {
    std::shared_ptr<WindowState> behind;
    if (other != nullptr) {
      auto* window = dynamic_cast<SdlWindow*>(other);
      if (window == nullptr || window == this) {
        return failure(ErrorCode::invalid_argument,
                       "no other window of this platform");
      }
      behind = window->state_;
    }
    gfx::extension::NativeWindow::Kind kind =
        gfx::extension::NativeWindow::Kind::none;
    {
      const std::scoped_lock lock(state_->lock);
      kind = state_->native.kind;
    }
    if (!can_restack(kind)) {
      return failure(ErrorCode::not_supported,
                     "the window system does not restack windows");
    }
    run_on_main([state = state_, behind] {
      std::uintptr_t sibling = 0;
      if (behind != nullptr) {
        const std::scoped_lock lock(behind->lock);
        sibling = behind->native.window;
      }
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        (void)stack_behind(state->native, sibling);
      }
    });
    return {};
  }

  void set_always_on_top(bool on_top) override {
    run_on_main([state = state_, on_top] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        (void)SDL_SetWindowAlwaysOnTop(state->window, on_top);
      }
    });
  }

  void set_decorated(bool decorated) override {
    run_on_main([state = state_, decorated] {
      const std::scoped_lock lock(state->lock);
      if (state->window != nullptr) {
        SDL_SetWindowBordered(state->window, decorated);
      }
    });
  }

  void minimize(bool minimize) override {
    run_on_main([state = state_, minimize] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      if (minimize) {
        SDL_MinimizeWindow(state->window);
      } else {
        SDL_RestoreWindow(state->window);
      }
    });
  }

  void move_to(gfx::Point where) override {
    run_on_main([state = state_, where] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      // A popup is placed relative to its parent's content area.
      gfx::Point position = where;
      if (const std::shared_ptr<WindowState> parent = state->parent.lock()) {
        const std::scoped_lock parent_lock(parent->lock);
        position = {where.x - parent->frame.x0, where.y - parent->frame.y0};
      }
      SDL_SetWindowPosition(state->window,
                            static_cast<int>(std::lround(position.x)),
                            static_cast<int>(std::lround(position.y)));
      update_geometry(*state);
    });
  }

  void set_size_limits(gfx::Size min, gfx::Size max) override {
    run_on_main([state = state_, min, max] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      // SDL: 0 is no limit; sizes beyond int are no limit either.
      const auto limit = [](float size) {
        return size >= layout::size_unlimited || !(size > 0)
                   ? 0
                   : static_cast<int>(std::lround(size));
      };
      SDL_SetWindowMinimumSize(state->window, limit(min.w), limit(min.h));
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
      SDL_SetWindowMaximumSize(state->window, max_width, max_height);
    });
  }

  void resize_to(gfx::Size size) override {
    run_on_main([state = state_, size] {
      const std::scoped_lock lock(state->lock);
      if (state->window == nullptr) {
        return;
      }
      SDL_SetWindowSize(state->window, static_cast<int>(std::lround(size.w)),
                        static_cast<int>(std::lround(size.h)));
      update_geometry(*state);
    });
    // The window system may give another size (GNOME's Mutter refuses
    // one larger than the screen without its top bar); the window
    // hears the size it got.
    run_on_main([state = state_, size] {
      SDL_Window* window = nullptr;
      {
        const std::scoped_lock lock(state->lock);
        window = state->window;
      }
      if (window == nullptr) {
        return;
      }
      (void)SDL_SyncWindow(window);
      int width = 0;
      int height = 0;
      if (!SDL_GetWindowSize(window, &width, &height) ||
          (width == static_cast<int>(std::lround(size.w)) &&
           height == static_cast<int>(std::lround(size.h)))) {
        return;
      }
      Messenger target;
      float scale = 1;
      {
        const std::scoped_lock lock(state->lock);
        update_geometry(*state);
        target = state->target;
        scale = state->scale > 0 ? state->scale : 1;
        state->told_scale = scale;
      }
      Message resized(msg_window_resized);
      (void)resized.add_float("width", static_cast<float>(width));
      (void)resized.add_float("height", static_cast<float>(height));
      (void)resized.add_float("be:scale", scale);
      ngui::details::PlatformEventMark::set(resized);
      (void)target.send_message(resized);
    });
  }

  [[nodiscard]] gfx::Rect frame() const override {
    const std::scoped_lock lock(state_->lock);
    return state_->frame;
  }

  [[nodiscard]] std::optional<gfx::Rect> outer_frame() const override {
    const std::scoped_lock lock(state_->lock);
    return state_->outer;
  }

  [[nodiscard]] float scale() const override {
    const std::scoped_lock lock(state_->lock);
    return state_->scale;
  }

  [[nodiscard]] gfx::extension::NativeWindow native() const override {
    const std::scoped_lock lock(state_->lock);
    return state_->native;
  }

  // What the platform keeps of the window.
  [[nodiscard]] const std::shared_ptr<WindowState>& state() const {
    return state_;
  }

  void set_target(Messenger target) override {
    const std::scoped_lock lock(state_->lock);
#ifdef LIBNGUI_WITH_ACCESSKIT
    // the requests of assistive technology follow the window's events
    if (state_->accessibility != nullptr) {
      state_->accessibility->set_target(target);
    }
#endif
    state_->target = std::move(target);
  }

  std::expected<void, Error> present(
      const gfx::extension::CpuPixels& pixels,
      std::span<const gfx::IntRect> dirty) override {
    {
      const std::scoped_lock lock(state_->lock);
      if (state_->window == nullptr) {
        return failure(ErrorCode::not_found, "the window is closed");
      }
      if (pixels.width != state_->width || pixels.height != state_->height ||
          pixels.format != state_->format) {
        state_->width = pixels.width;
        state_->height = pixels.height;
        state_->format = pixels.format;
        state_->stride = static_cast<std::size_t>(pixels.width) * 4;
        state_->pixels.assign(
            state_->stride * static_cast<std::size_t>(pixels.height),
            std::byte{0});
        state_->dirty.clear();
      }
      const PixelTarget staging{.width = state_->width,
                                .height = state_->height,
                                .stride = state_->stride,
                                .format = state_->format,
                                .bytes = state_->pixels};
      copy_pixels(pixels, staging, dirty);
      state_->dirty.insert(state_->dirty.end(), dirty.begin(), dirty.end());
      if (state_->show_queued) {
        return {};
      }
      state_->show_queued = true;
    }
    platform_->queue([state = state_] { show_frame(*state); });
    return {};
  }

 private:
  template <typename Task>
  void run_on_main(Task task) {
    if (platform_->on_main_thread()) {
      task();
    } else {
      platform_->queue(std::move(task));
    }
  }

  std::shared_ptr<details::PlatformState> platform_;
  std::shared_ptr<WindowState> state_;
};

}  // namespace

SdlPlatform::SdlPlatform()
    : data_(std::make_shared<details::PlatformState>()) {}

std::expected<void, Error> SdlPlatform::add_to_registry(
    PlatformRegistry& registry, int priority) {
  return registry.add(
      "sdl3", priority,
      []() -> std::expected<std::unique_ptr<extension::Platform>, Error> {
        auto platform = create();
        if (!platform.has_value()) {
          return std::unexpected(platform.error());
        }
        return std::unique_ptr<extension::Platform>(std::move(*platform));
      });
}

std::expected<std::unique_ptr<SdlPlatform>, Error> SdlPlatform::create() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  // on this thread, the main thread, with SDL's video up: the state notes
  // the thread, its event types and the video driver
  std::unique_ptr<SdlPlatform> platform(new SdlPlatform());
  // Phase G on request, until it is the default
  static constexpr std::array<std::string_view, 2> renderers = {"cpu", "gpu"};
  if (ngui::details::environment_choice("NGUI_RENDERER", renderers) == 1U) {
    platform->data_->gpu_wanted = true;
  }
  if (platform->data_->wake_event == 0) {
    SDL_Quit();
    return failure(ErrorCode::not_supported, "SDL has no user events left");
  }
  return platform;
}

SdlPlatform::~SdlPlatform() {
  data_->run_work();
  data_->destroy_cursors();
#ifdef LIBNGUI_WITH_WAYLAND_INPUT_SHAPE
  details::release_wayland_compositors();
#endif
  SDL_Quit();
}

std::string_view SdlPlatform::name() const { return "sdl3"; }

std::string_view SdlPlatform::video_driver() {
  const char* driver = SDL_GetCurrentVideoDriver();
  return driver != nullptr ? driver : "";
}

namespace {

// The parent window of a popup; null for other windows.
std::expected<std::shared_ptr<WindowState>, Error> parent_of(
    const extension::WindowSpec& spec) {
  std::shared_ptr<WindowState> parent;
  if (spec.popup) {
    const auto* parent_window = dynamic_cast<const SdlWindow*>(spec.parent);
    if (parent_window == nullptr) {
      return failure(ErrorCode::invalid_argument,
                     "a popup needs an SDL parent window");
    }
    parent = parent_window->state();
  }
  return parent;
}

// What SDL made for a new window: the window, and on the GPU its OpenGL
// context and surface.
struct CreatedWindow {
  SDL_Window* window = nullptr;
  SDL_GLContext gl = nullptr;
  gfx::extension::SurfaceRef gpu_surface;
};

// The SDL window of a popup, placed relative to its parent's content area.
std::expected<SDL_Window*, Error> create_popup_window(
    const extension::WindowSpec& spec, WindowState& parent) {
  // SDL places a popup relative to its parent's content area; it
  // gets no keyboard focus.
  gfx::Point offset{};
  SDL_Window* parent_handle = nullptr;
  {
    const std::scoped_lock lock(parent.lock);
    parent_handle = parent.window;
    offset = {spec.frame.x0 - parent.frame.x0, spec.frame.y0 - parent.frame.y0};
  }
  if (parent_handle == nullptr) {
    return failure(ErrorCode::invalid_argument, "the parent window is closed");
  }
  // Not focusable: SDL would give a popup menu the keyboard focus
  // (under Wayland), and the window it belongs to would lose it,
  // which ends the menus' tracking. The keys go to that window.
  // A tooltip takes no input at all (SDL gives it no input region
  // under Wayland).
  SDL_Window* window = create_cpu_window(
      spec.title, static_cast<int>(std::lround(spec.frame.width())),
      static_cast<int>(std::lround(spec.frame.height())),
      (spec.tooltip ? SDL_WINDOW_TOOLTIP : SDL_WINDOW_POPUP_MENU) |
          SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_HIDDEN |
          SDL_WINDOW_HIGH_PIXEL_DENSITY
          // a menu's rounded corners and shadow (18.16): without
          // it macOS shows the window opaque, the shadow black
          | (spec.transparent ? SDL_WINDOW_TRANSPARENT : SDL_WindowFlags{0}),
      parent_handle, static_cast<int>(std::lround(offset.x)),
      static_cast<int>(std::lround(offset.y)));
  if (window == nullptr) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  return window;
}

// The SDL window flags of a window that is no popup.
SDL_WindowFlags top_level_flags(const extension::WindowSpec& spec) {
  SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (spec.resizable) {
    flags |= SDL_WINDOW_RESIZABLE;
  }
  if (!spec.decorated) {
    flags |= SDL_WINDOW_BORDERLESS;
  } else if (spec.utility) {
    flags |= SDL_WINDOW_UTILITY;
  }
  // NewGUI's frame: the desktop shows beside the tab
  if (spec.transparent) {
    flags |= SDL_WINDOW_TRANSPARENT;
  }
  return flags;
}

// The SDL window of a window that is no popup, on the GPU when wanted
// and possible, else on the CPU; placed and taking text input.
std::expected<CreatedWindow, Error> create_top_level_window(
    details::PlatformState& data, const extension::WindowSpec& spec) {
  CreatedWindow created;
  const SDL_WindowFlags flags = top_level_flags(spec);
  // Phase G on request; without OpenGL on the CPU, said once (a
  // transparent window keeps the CPU's surface for now)
  if (data.gpu_wanted && !spec.transparent) {
    auto made = make_gpu_window(data, spec, flags);
    if (made.has_value()) {
      created.window = made->window;
      created.gl = made->gl;
      created.gpu_surface = std::move(made->surface);
    } else if (!data.gpu_warned) {
      data.gpu_warned = true;
      std::fputs(
          std::format("ngui: no GPU rendering ({}), drawing on the CPU\n",
                      made.error())
              .c_str(),
          stderr);
    }
  }
  if (created.window == nullptr) {
    created.window = create_cpu_window(
        spec.title, static_cast<int>(std::lround(spec.frame.width())),
        static_cast<int>(std::lround(spec.frame.height())), flags);
  }
  if (created.window == nullptr) {
    return failure(ErrorCode::not_supported,
                   std::string("SDL: ") + SDL_GetError());
  }
  SDL_SetWindowPosition(created.window,
                        static_cast<int>(std::lround(spec.frame.x0)),
                        static_cast<int>(std::lround(spec.frame.y0)));
  SDL_StartTextInput(created.window);
  return created;
}

// The platform's state of a new SDL window, registered with the platform.
std::shared_ptr<WindowState> register_window(
    details::PlatformState& data, const extension::WindowSpec& spec,
    CreatedWindow& created, const std::shared_ptr<WindowState>& parent) {
  SDL_Window* const window = created.window;
  auto state = std::make_shared<WindowState>();
  state->parent = parent;
  state->window = window;
  state->id = SDL_GetWindowID(window);
  state->target = spec.target;
  // the final native window: SDL made a CPU window anew for its
  // surface, if at all, already in create_cpu_window() (see there); the
  // handle and what follows (drops, accessibility) would otherwise
  // belong to a replaced one
  state->native = native_of(window);
  state->gl = created.gl;
  state->gpu_surface = std::move(created.gpu_surface);
#ifdef __APPLE__
  state->cocoa = !spec.popup &&
                 SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                        SDL_PROP_WINDOW_COCOA_WINDOW_POINTER,
                                        nullptr) != nullptr;
  // drops with all their data
  if (state->cocoa) {
    details::accept_cocoa_drops(window, data.drop_data_event);
  }
#endif
#ifdef LIBNGUI_WITH_X11_DND
  // drops with all their data
  state->x11_drops =
      !spec.popup &&
      state->native.kind == gfx::extension::NativeWindow::Kind::x11 &&
      details::accept_x11_drops(window, data.drop_data_event);
#endif
#ifdef _WIN32
  // drops with all their data, drags out to other programs
  if (!spec.popup && state->native.window != 0) {
    state->drop_target = details::register_drop_target(
        // the platform layer keeps the HWND as an integer
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        reinterpret_cast<void*>(state->native.window), spec.target,
        [window] { return SDL_GetWindowPixelDensity(window); });
  }
#endif
  update_geometry(*state);
  state->told_scale = state->scale;
  (void)screen_of(*state);
#ifdef LIBNGUI_WITH_ACCESSKIT
  // while the window is hidden, as the Windows adapter requires
  if (!spec.popup) {
    state->accessibility =
        details::AccessKitBridge::create(window, spec.target, spec.title);
  }
#endif
  {
    const std::scoped_lock guard(data.lock);
    data.windows[state->id] = state;
  }
  return state;
}

}  // namespace

std::expected<std::unique_ptr<extension::PlatformWindow>, Error>
SdlPlatform::create_platform_window(const extension::WindowSpec& spec) {
  const std::shared_ptr<details::PlatformState> data = data_;
  return data_->on_main(
      [data, spec]()
          -> std::expected<std::unique_ptr<extension::PlatformWindow>, Error> {
        auto parent = parent_of(spec);
        if (!parent.has_value()) {
          return std::unexpected(std::move(parent).error());
        }

        CreatedWindow created;
        if (*parent != nullptr) {
          auto window = create_popup_window(spec, **parent);
          if (!window.has_value()) {
            return std::unexpected(std::move(window).error());
          }
          created.window = *window;
        } else {
          auto made = create_top_level_window(*data, spec);
          if (!made.has_value()) {
            return std::unexpected(std::move(made).error());
          }
          created = std::move(*made);
        }

        std::shared_ptr<WindowState> state =
            register_window(*data, spec, created, *parent);
        return std::make_unique<SdlWindow>(data, std::move(state));
      });
}

std::vector<extension::DisplayInfo> SdlPlatform::displays() const {
  return data_->on_main([] {
    std::vector<extension::DisplayInfo> displays;
    int count = 0;
    SDL_DisplayID* list = SDL_GetDisplays(&count);
    const std::span<const SDL_DisplayID> ids =
        list != nullptr && count > 0
            ? std::span(list, static_cast<std::size_t>(count))
            : std::span<const SDL_DisplayID>();
    const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    for (const SDL_DisplayID id : ids) {
      SDL_Rect bounds{};
      if (!SDL_GetDisplayBounds(id, &bounds)) {
        continue;
      }
      const float scale = SDL_GetDisplayContentScale(id);
      extension::DisplayInfo display{
          .frame = {static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                    static_cast<float>(bounds.x + bounds.w),
                    static_cast<float>(bounds.y + bounds.h)},
          .scale = scale > 0 ? scale : 1,
          .primary = id == primary};
      // without the system's panels (GNOME's top bar, a task bar)
      SDL_Rect usable{};
      if (SDL_GetDisplayUsableBounds(id, &usable) && usable.w > 0 &&
          usable.h > 0) {
        display.usable = {static_cast<float>(usable.x),
                          static_cast<float>(usable.y),
                          static_cast<float>(usable.x + usable.w),
                          static_cast<float>(usable.y + usable.h)};
      }
      if (display.primary) {
        displays.insert(displays.begin(), display);
      } else {
        displays.push_back(display);
      }
    }
    SDL_free(list);
    return displays;
  });
}

namespace {

// The platform's state of the window with SDL's \a id; null when it is
// gone.
std::shared_ptr<WindowState> window_of(details::PlatformState& data,
                                       SDL_WindowID id) {
  std::shared_ptr<WindowState> state;
  {
    const std::scoped_lock guard(data.lock);
    const auto found = data.windows.find(id);
    if (found != data.windows.end()) {
      state = found->second.lock();
    }
  }
  return state;
}

// Shows the last frame again, whole, in the windows that \a events show
// anew or at another size.
void show_frames_again(details::PlatformState& data,
                       const std::vector<SDL_Event>& events) {
  for (const SDL_Event& shown : events) {
    if (shown.type != SDL_EVENT_WINDOW_EXPOSED &&
        shown.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
        shown.type != SDL_EVENT_WINDOW_RESIZED) {
      continue;
    }
    const std::shared_ptr<WindowState> state =
        window_of(data, shown.window.windowID);
    if (state == nullptr) {
      continue;
    }
    {
      const std::scoped_lock lock(state->lock);
      if (state->pixels.empty()) {
        continue;
      }
      state->dirty.assign(
          1, gfx::IntRect{
                 .x0 = 0, .y0 = 0, .x1 = state->width, .y1 = state->height});
    }
    show_frame(*state);
  }
}

// What translating SDL's events needs to know now.
details::TranslationContext translation_context(details::PlatformState& data) {
  details::TranslationContext context;
  context.when = Clock::get_default().now();
  context.modifiers = details::modifiers_of(SDL_GetModState());
  context.buttons = details::buttons_of(SDL_GetMouseState(nullptr, nullptr));
  context.drop_data = data.drop_data_event;
  context.scale = [](SDL_WindowID id) {
    SDL_Window* window = SDL_GetWindowFromID(id);
    const float density =
        window != nullptr ? SDL_GetWindowPixelDensity(window) : 1;
    return density > 0 ? density : 1.0F;
  };
  // a window whose pixel density is not the scale it was told: its size
  // now. The context is used while \a data lives (deliver_events()).
  context.rescaled = [&data](SDL_WindowID id) -> std::optional<gfx::Size> {
    const std::shared_ptr<WindowState> state = window_of(data, id);
    if (state == nullptr) {
      return std::nullopt;
    }
    const std::scoped_lock lock(state->lock);
    if (state->window == nullptr) {
      return std::nullopt;
    }
    const float density = SDL_GetWindowPixelDensity(state->window);
    if ((density > 0 ? density : 1.0F) == state->told_scale) {
      return std::nullopt;
    }
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(state->window, &width, &height);
    return gfx::Size{static_cast<float>(width), static_cast<float>(height)};
  };
  return context;
}

// Updates the window's geometry and accessibility for a translated
// message; with the window's lock held.
void track_window_message(WindowState& state, const Message& message) {
  if (message.what == msg_window_resized || message.what == msg_window_moved) {
    update_geometry(state);
    if (message.what == msg_window_resized) {
      state.told_scale = message.get_float("be:scale", state.scale);
    }
#ifdef LIBNGUI_WITH_ACCESSKIT
    if (state.accessibility != nullptr) {
      const gfx::Rect& frame = state.frame;
      const double scale = state.scale;
      state.accessibility->set_bounds(frame.x0 * scale, frame.y0 * scale,
                                      frame.x1 * scale, frame.y1 * scale);
    }
#endif
  }
#ifdef LIBNGUI_WITH_ACCESSKIT
  if (message.what == msg_window_activated && state.accessibility != nullptr) {
    state.accessibility->set_focused(message.get_bool("active", false));
  }
#endif
}

// Sends a translated message to the application or its window.
void deliver(details::PlatformState& data,
             details::TranslatedEvent& translated) {
  // events of the platform, for Record & Replay
  ngui::details::PlatformEventMark::set(translated.message);
  if (translated.window == details::application_event) {
    (void)app_messenger().send_message(translated.message);
    return;
  }
  const std::shared_ptr<WindowState> state = window_of(data, translated.window);
  if (state == nullptr) {
    return;
  }
  Messenger target;
  {
    const std::scoped_lock lock(state->lock);
    track_window_message(*state, translated.message);
    target = state->target;
  }
#ifdef __APPLE__
  // the window in front shows its menus in the menu bar
  if (translated.message.what == msg_window_activated &&
      translated.message.get_bool("active", false)) {
    show_menus_of(data, state, true);
  }
#endif
  (void)target.send_message(translated.message);
}

// Sends msg_screen_changed to the windows whose screen changed.
void send_screen_changes(details::PlatformState& data) {
  std::vector<std::shared_ptr<WindowState>> states;
  {
    const std::scoped_lock guard(data.lock);
    for (const auto& [id, weak] : data.windows) {
      if (std::shared_ptr<WindowState> state = weak.lock()) {
        states.push_back(std::move(state));
      }
    }
  }
  for (const std::shared_ptr<WindowState>& state : states) {
    Message changed(msg_screen_changed);
    Messenger target;
    {
      const std::scoped_lock lock(state->lock);
      if (state->parent.lock() != nullptr || !screen_of(*state)) {
        continue;
      }
      (void)changed.add_rect("frame", state->screen_frame);
      (void)changed.add_float("scale", state->screen_scale);
      target = state->target;
    }
    ngui::details::PlatformEventMark::set(changed);
    (void)target.send_message(changed);
  }
}

// Translates SDL's events and sends them on; then what follows from all
// of them together.
void deliver_events(details::PlatformState& data,
                    const std::vector<SDL_Event>& events) {
  const details::TranslationContext context = translation_context(data);
  std::vector<details::TranslatedEvent> messages =
      details::translate(events, context);
  // the payloads of drops are translated now (translate() only reads
  // them): free each here, the one release that pairs with the drop
  // targets' SDL_PushEvent() (details::DropPayload)
  for (const SDL_Event& taken : events) {
    if (data.drop_data_event != 0 && taken.type == data.drop_data_event) {
      const std::unique_ptr<details::DropPayload> payload(
          static_cast<details::DropPayload*>(taken.user.data1));
    }
  }
  for (details::TranslatedEvent& translated : messages) {
    deliver(data, translated);
  }
  // msg_screen_changed to the windows whose screen changed
  if (std::ranges::any_of(events, changes_screens)) {
    send_screen_changes(data);
  }
  // The application is active while one of its windows has the input
  // focus; looked at after all events, since the focus moving between
  // its windows comes as a loss and a gain.
  const bool app_active = SDL_GetKeyboardFocus() != nullptr;
  if (app_active != data.app_active) {
    data.app_active = app_active;
    Message activated(msg_app_activated);
    (void)activated.add_bool("active", app_active);
    ngui::details::PlatformEventMark::set(activated);
    (void)app_messenger().send_message(activated);
  }
}

}  // namespace

void SdlPlatform::process_events() {
  // Invariant: the order matters (a lost wake-up hung the main thread):
  // first take all events, the wake events among them; then reset the flag,
  // so that any wake() from now on pushes a wake event again; only then look
  // at the work here and, in the looper, at its messages. Work or a message
  // that comes after that check has its wake event in the queue, and
  // wait_for_events() returns at once. (Resetting the flag before taking
  // the events left it set after its wake event was taken, and later
  // wake()s pushed nothing.)
  std::vector<SDL_Event> events;
  // The text of the events, copied: SDL frees its own the next time it
  // pumps events, and the work below runs before the events are translated.
  std::deque<std::string> strings;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type != data_->wake_event) {
      details::own_event_string(event, strings);
      events.push_back(event);
    }
  }
  data_->wake_pending = false;
  data_->run_work();

  // The window system shows a window anew or at another size: the last
  // frame goes into it again, whole (SDL's new window surface is empty;
  // under Wayland the size arrives after the frame was drawn).
  show_frames_again(*data_, events);

  if (!events.empty()) {
    deliver_events(*data_, events);
  }

  data_->run_work();
}

void SdlPlatform::wait_for_events() { SDL_WaitEvent(nullptr); }

void SdlPlatform::wake() { data_->wake(); }

void SdlPlatform::run_queued_work() {
  // The wake events of this work stay in SDL's queue: the next
  // process_events() takes them, and wait_for_events() returns at once.
  if (data_->on_main_thread()) {
    data_->run_work();
  }
}

void SdlPlatform::set_cursor(const extension::CursorSpec& cursor) {
  // The cursor is SDL's, on the main thread; the caller does not wait.
  const std::shared_ptr<details::PlatformState> data = data_;
  run_on_main_thread([data, cursor] { data->apply_cursor(cursor); });
}

void SdlPlatform::set_cursor_visible(bool visible) {
  run_on_main_thread([visible] {
    if (visible) {
      SDL_ShowCursor();
    } else {
      SDL_HideCursor();
    }
  });
}

namespace {

// What a file dialog needs until SDL calls back: the filters (SDL reads
// them until then) and the callback.
struct FileDialogRequest {
  std::vector<std::string> names;
  std::vector<std::string> patterns;
  std::vector<SDL_DialogFileFilter> filters;
  std::function<void(extension::FileDialogResult)> done;

  static void callback(void* userdata, const char* const* files,
                       int /* filter*/) {
    const std::unique_ptr<FileDialogRequest> request(
        static_cast<FileDialogRequest*>(userdata));
    if (files == nullptr) {
      request->done(failure(ErrorCode::io_error, SDL_GetError()));
      return;
    }
    std::vector<std::string> paths;
    // SDL's list of paths ends with a null pointer.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    for (const char* const* file = files; *file != nullptr; file++) {
      paths.emplace_back(*file);
    }
    request->done(std::move(paths));
  }
};

}  // namespace

std::expected<void, Error> SdlPlatform::show_file_dialog(
    const extension::FileDialogSpec& spec,
    std::function<void(extension::FileDialogResult)> done) {
  if (!done) {
    return failure(ErrorCode::invalid_argument, "no callback");
  }
  auto request = std::make_unique<FileDialogRequest>();
  for (const auto& [name, pattern] : spec.filters) {
    request->names.push_back(name);
    request->patterns.push_back(pattern);
  }
  for (std::size_t i = 0; i < request->names.size(); i++) {
    request->filters.push_back(
        {request->names[i].c_str(), request->patterns[i].c_str()});
  }
  request->done = std::move(done);

  std::shared_ptr<WindowState> parent;
  if (const auto* window = dynamic_cast<const SdlWindow*>(spec.parent)) {
    parent = window->state();
  }

  // SDL shows dialogs from the main thread; the caller does not wait. The
  // callback may come on another thread (zenity's under Linux).
  // The portal's comes from the event loop, on the main thread.
  FileDialogRequest* raw = request.release();
  run_on_main_thread([spec, parent, raw] {
    SDL_FileDialogType type = SDL_FILEDIALOG_OPENFILE;
    if (spec.kind == extension::FileDialogSpec::Kind::save) {
      type = SDL_FILEDIALOG_SAVEFILE;
    } else if (spec.kind == extension::FileDialogSpec::Kind::folder) {
      type = SDL_FILEDIALOG_OPENFOLDER;
    }
    const SDL_PropertiesID properties = SDL_CreateProperties();
    if (!raw->filters.empty()) {
      (void)SDL_SetPointerProperty(properties,
                                   SDL_PROP_FILE_DIALOG_FILTERS_POINTER,
                                   raw->filters.data());
      (void)SDL_SetNumberProperty(properties,
                                  SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER,
                                  static_cast<Sint64>(raw->filters.size()));
    }
    if (parent != nullptr) {
      SDL_Window* handle = nullptr;
      {
        const std::scoped_lock lock(parent->lock);
        handle = parent->window;
      }
      if (handle != nullptr) {
        (void)SDL_SetPointerProperty(
            properties, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, handle);
      }
    }
    const auto set_string = [&](const char* name, const std::string& value) {
      if (!value.empty()) {
        (void)SDL_SetStringProperty(properties, name, value.c_str());
      }
    };
    set_string(SDL_PROP_FILE_DIALOG_LOCATION_STRING, spec.location);
    set_string(SDL_PROP_FILE_DIALOG_TITLE_STRING, spec.title);
    set_string(SDL_PROP_FILE_DIALOG_ACCEPT_STRING, spec.accept_label);
    set_string(SDL_PROP_FILE_DIALOG_CANCEL_STRING, spec.cancel_label);
    (void)SDL_SetBooleanProperty(properties, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN,
                                 spec.many);
    SDL_ShowFileDialogWithProperties(type, &FileDialogRequest::callback, raw,
                                     properties);
    SDL_DestroyProperties(properties);
  });
  return {};
}

void SdlPlatform::set_gpu_rendering(bool gpu) { data_->gpu_wanted = gpu; }

bool SdlPlatform::gpu_rendering() const { return data_->gpu_wanted; }

void SdlPlatform::run_on_main_thread(std::function<void()> work) {
  if (data_->on_main_thread()) {
    work();
  } else {
    data_->queue(std::move(work));
  }
}

namespace {

// SDL's names of plain text, besides Haiku's "text/plain".
bool is_text_mime_type(std::string_view mime) {
  return mime.starts_with("text/plain") || mime == "UTF8_STRING" ||
         mime == "TEXT" || mime == "STRING";
}

// What SDL_SetClipboardData() serves: the data, and the MIME types in the
// form SDL wants them.
struct ClipboardOffer {
  extension::ClipboardData data;
  std::vector<std::string> mime_types;

  static const void* serve(void* userdata, const char* mime_type,
                           std::size_t* size) {
    const auto* offer = static_cast<const ClipboardOffer*>(userdata);
    std::string_view wanted = mime_type != nullptr ? mime_type : "";
    if (is_text_mime_type(wanted)) {
      wanted = "text/plain";
    }
    for (const auto& [mime, bytes] : offer->data) {
      if (mime == wanted) {
        *size = bytes.size();
        return bytes.data();
      }
    }
    *size = 0;
    return nullptr;
  }

  static void cleanup(void* userdata) {
    // taken back from SDL, which held it since set_clipboard(); nothing
    // else frees an offer
    const std::unique_ptr<ClipboardOffer> offer(
        static_cast<ClipboardOffer*>(userdata));
  }
};

}  // namespace

extension::SystemColorScheme SdlPlatform::color_scheme() const {
  return data_->on_main([] {
    switch (SDL_GetSystemTheme()) {
      case SDL_SYSTEM_THEME_LIGHT:
        return extension::SystemColorScheme::light;
      case SDL_SYSTEM_THEME_DARK:
        return extension::SystemColorScheme::dark;
      default:
        return extension::SystemColorScheme::unknown;
    }
  });
}

std::optional<gfx::Color> SdlPlatform::accent_color() const {
#if defined(LIBNGUI_WITH_DBUS_NOTIFICATIONS) || defined(_WIN32) || \
    defined(__APPLE__)
  // Made without accent_lock, which a thread asking meanwhile must not wait
  // for: on macOS the making waits for the main thread, which may be the
  // one asking, and on Linux its D-Bus calls may take long. Threads asking
  // at the same time may each make one; the first made is kept.
  const auto ask = [this] {
    {
      const std::scoped_lock lock(data_->accent_lock);
      if (data_->accent_asked) {
        return;
      }
    }
    // a change makes the application take its colors anew
    std::unique_ptr<details::SystemAccent> made =
        details::create_system_accent([] {
          (void)app_messenger().send_message(extension::system_colors_changed);
        });
    {
      const std::scoped_lock lock(data_->accent_lock);
      if (!data_->accent_asked) {
        data_->accent_asked = true;
        data_->accent = std::move(made);
      }
    }
    // one made too late ends here, without the lock
  };
#ifdef __APPLE__
  // AppKit's colors and notifications on the main thread
  data_->on_main(ask);
#else
  ask();
#endif
  const std::scoped_lock lock(data_->accent_lock);
  return data_->accent != nullptr ? data_->accent->color() : std::nullopt;
#else
  return std::nullopt;
#endif
}

bool SdlPlatform::has_materials() const {
#ifdef __APPLE__
  // the driver as create() noted it: callers are on any thread
  return data_->video_driver == "cocoa";
#else
  return false;
#endif
}

bool SdlPlatform::has_transparent_windows() const {
  // the driver as create() noted it: callers are on any thread, and SDL
  // tells its driver on the main thread only
  const std::string_view driver = data_->video_driver;
  if (driver == "wayland" || driver == "windows" || driver == "cocoa") {
    return true;
  }
#ifdef LIBNGUI_WITH_X11_DND
  if (driver == "x11") {
    // on the caller's thread: it opens a display connection of its own
    return details::x11_has_compositor();
  }
#endif
  return false;
}

void SdlPlatform::set_app_metadata(const extension::AppMetadata& metadata) {
  // SDL reads them as it opens a window (and for its audio and the
  // screen saver); safe from any thread
  const auto value_of = [](const std::string& value) {
    return value.empty() ? nullptr : value.c_str();
  };
  (void)SDL_SetAppMetadata(value_of(metadata.name), value_of(metadata.version),
                           value_of(metadata.id));
  const std::scoped_lock lock(data_->notify_lock);
  data_->app_id = metadata.id;
}

std::expected<void, Error> SdlPlatform::show_notification(
    const extension::NotificationSpec& spec) {
#if defined(LIBNGUI_WITH_DBUS_NOTIFICATIONS) || defined(_WIN32) || \
    defined(__APPLE__)
  const std::scoped_lock lock(data_->notify_lock);
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  // the session bus went away (D-Bus restarted): a new connection
  if (data_->notifications != nullptr &&
      !data_->notifications->is_connected()) {
    data_->notifications.reset();
  }
#endif
  if (data_->notifications == nullptr) {
#ifdef _WIN32
    auto connected = details::WinNotifications::create();
#elif defined(__APPLE__)
    auto connected = details::CocoaNotifications::create();
#else
    auto connected = details::DbusNotifications::create();
#endif
    if (!connected.has_value()) {
      return std::unexpected(connected.error());
    }
    data_->notifications = std::move(*connected);
  }
#ifdef LIBNGUI_WITH_DBUS_NOTIFICATIONS
  return data_->notifications->show(spec, data_->app_id);
#else
  data_->notifications->show(spec);
  return {};
#endif
#else
  (void)spec;
  return failure(ErrorCode::not_supported, "no notifications");
#endif
}

std::expected<void, Error> SdlPlatform::set_clipboard(
    const extension::ClipboardData& data) {
  return data_->on_main([&data]() -> std::expected<void, Error> {
    bool done = false;
    if (data.empty()) {
      done = SDL_ClearClipboardData();
    } else if (data.size() == 1 && data.front().first == "text/plain") {
      const std::vector<std::byte>& bytes = data.front().second;
      const std::string text(ngui::details::byte_pointer<char>(bytes.data()),
                             bytes.size());
      done = SDL_SetClipboardText(text.c_str());
    } else {
      auto offer = std::make_unique<ClipboardOffer>();
      offer->data = data;
      for (const auto& entry : data) {
        offer->mime_types.push_back(entry.first);
        if (entry.first == "text/plain") {
          offer->mime_types.emplace_back("text/plain;charset=utf-8");
        }
      }
      std::vector<const char*> mime_types;
      for (const std::string& mime : offer->mime_types) {
        mime_types.push_back(mime.c_str());
      }
      // SDL owns the offer from this call on, also when the call fails:
      // ClipboardOffer::cleanup() is the one place that frees it. SDL calls
      // it when the clipboard gets other data or is cleared and when the
      // video subsystem ends; after a failure at once where it gave the
      // offer up (it could not keep the MIME types), later where it kept
      // it (the window system refused the data). So the offer is not freed
      // here after a failure: that would free it a second time. SDL leaves
      // an offer untaken only without a video subsystem or without MIME
      // types; the platform has the one as long as it lives, and \a data
      // is not empty here. This is SDL_SetClipboardData() as SDL 3.4.20 of
      // the vcpkg baseline implements it (SDL_clipboard.c), not its
      // documented contract: check it again with an SDL update. The test
      // AClipboardOfferSdlCannotKeepIsFreedOnce covers the first failure.
      done = SDL_SetClipboardData(&ClipboardOffer::serve,
                                  &ClipboardOffer::cleanup, offer.release(),
                                  mime_types.data(), mime_types.size());
    }
    if (!done) {
      return failure(ErrorCode::io_error, SDL_GetError());
    }
    return {};
  });
}

std::expected<extension::ClipboardData, Error> SdlPlatform::clipboard() const {
  return data_->on_main([]() -> std::expected<extension::ClipboardData, Error> {
    extension::ClipboardData result;
    if (SDL_HasClipboardText()) {
      char* text = SDL_GetClipboardText();
      if (text != nullptr) {
        const std::string_view view(text);
        const std::span<const std::byte> bytes =
            ngui::details::as_byte_span(view);
        result.emplace_back("text/plain",
                            std::vector<std::byte>(bytes.begin(), bytes.end()));
        SDL_free(text);
      }
    }

    std::size_t count = 0;
    char** mime_types = SDL_GetClipboardMimeTypes(&count);
    const std::span<char* const> types = mime_types != nullptr
                                             ? std::span(mime_types, count)
                                             : std::span<char* const>();
    for (const char* type : types) {
      const std::string_view mime(type);
      if (is_text_mime_type(mime)) {
        continue;
      }
      std::size_t size = 0;
      void* data = SDL_GetClipboardData(type, &size);
      if (data == nullptr) {
        continue;
      }
      const std::span<const std::byte> bytes(
          static_cast<const std::byte*>(data), size);
      result.emplace_back(std::string(mime),
                          std::vector<std::byte>(bytes.begin(), bytes.end()));
      SDL_free(data);
    }
    SDL_free(static_cast<void*>(mime_types));
    return result;
  });
}

}  // namespace ngui::platform
