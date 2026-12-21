/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of SdlPlatform that handles its windows: the members of
// SdlWindow, declared in private/sdl_window.hpp, and on macOS the menus
// of a window in the menu bar. The other parts are in sdl_platform.cpp
// and the other sdl_*.cpp files.

#include <libngui/platform/sdl3/private/sdl_window.hpp>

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
#include <libngui/platform/sdl3/private/sdl_gpu.hpp>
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

SdlWindow::SdlWindow(std::shared_ptr<details::PlatformState> platform,
                     std::shared_ptr<WindowState> state)
    : platform_(std::move(platform)), state_(std::move(state)) {}

SdlWindow::~SdlWindow() {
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

bool SdlWindow::can_drag_to_system() const {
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

std::expected<void, Error> SdlWindow::start_system_drag(
    std::vector<extension::DragItem> items) {
#ifdef _WIN32
  if (!can_drag_to_system()) {
    return failure(ErrorCode::not_supported, "no drags to other applications");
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
      (void)up.add_point(
          "where", {x / scale - state->frame.x0, y / scale - state->frame.y0});
      target = state->target;
    }
    (void)up.add_int32("buttons", 0);
    ngui::details::PlatformEventMark::set(up);
    (void)target.send_message(up);
  });
  return {};
#elif defined(__APPLE__)
  if (!can_drag_to_system()) {
    return failure(ErrorCode::not_supported, "no drags to other applications");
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
    return failure(ErrorCode::not_supported, "no drags to other applications");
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

bool SdlWindow::has_system_menu_bar() const {
#ifdef __APPLE__
  const std::scoped_lock lock(state_->lock);
  return state_->cocoa;
#else
  return false;
#endif
}

void SdlWindow::set_materials(
    const std::vector<extension::MaterialArea>& areas) {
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

void SdlWindow::set_frame_layout(const extension::WindowFrameLayout& layout) {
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

void SdlWindow::set_system_menu_bar(
    std::vector<extension::SystemMenuItem> menus) {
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

bool SdlWindow::draws_lists() const {
  const std::scoped_lock lock(state_->lock);
  return state_->gl != nullptr;
}

std::expected<void, Error> SdlWindow::present_list(gfx::DisplayListRef frame,
                                                   const gfx::Color& clear) {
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

std::expected<extension::ShownFrame, Error> SdlWindow::read_shown_frame() {
  return platform_->on_main([state = state_, platform = platform_] {
    return read_gpu_frame(*platform, *state);
  });
}

void SdlWindow::set_text_input_area(gfx::Rect rect, std::int32_t cursor) {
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

void SdlWindow::activate() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      (void)SDL_RaiseWindow(state->window);
    }
  });
}

bool SdlWindow::is_accessibility_active() const {
#ifdef LIBNGUI_WITH_ACCESSKIT
  return state_->accessibility != nullptr && state_->accessibility->is_active();
#else
  return false;
#endif
}

void SdlWindow::update_accessibility(
    const accessibility::AccessibleTree& tree) {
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

void SdlWindow::clear_composition() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      (void)SDL_ClearComposition(state->window);
    }
  });
}

void SdlWindow::set_title(std::string_view title) {
  run_on_main([state = state_, text = std::string(title)] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      SDL_SetWindowTitle(state->window, text.c_str());
    }
  });
}

void SdlWindow::show() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      SDL_ShowWindow(state->window);
    }
  });
}

void SdlWindow::hide() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      SDL_HideWindow(state->window);
    }
  });
}

std::expected<void, Error> SdlWindow::send_behind(
    extension::PlatformWindow* other) {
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

void SdlWindow::set_always_on_top(bool on_top) {
  run_on_main([state = state_, on_top] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      (void)SDL_SetWindowAlwaysOnTop(state->window, on_top);
    }
  });
}

void SdlWindow::set_decorated(bool decorated) {
  run_on_main([state = state_, decorated] {
    const std::scoped_lock lock(state->lock);
    if (state->window != nullptr) {
      SDL_SetWindowBordered(state->window, decorated);
    }
  });
}

void SdlWindow::minimize(bool minimize) {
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

void SdlWindow::move_to(gfx::Point where) {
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

void SdlWindow::set_size_limits(gfx::Size min, gfx::Size max) {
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

void SdlWindow::resize_to(gfx::Size size) {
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

gfx::Rect SdlWindow::frame() const {
  const std::scoped_lock lock(state_->lock);
  return state_->frame;
}

std::optional<gfx::Rect> SdlWindow::outer_frame() const {
  const std::scoped_lock lock(state_->lock);
  return state_->outer;
}

float SdlWindow::scale() const {
  const std::scoped_lock lock(state_->lock);
  return state_->scale;
}

gfx::extension::NativeWindow SdlWindow::native() const {
  const std::scoped_lock lock(state_->lock);
  return state_->native;
}

const std::shared_ptr<WindowState>& SdlWindow::state() const { return state_; }

void SdlWindow::set_target(Messenger target) {
  const std::scoped_lock lock(state_->lock);
#ifdef LIBNGUI_WITH_ACCESSKIT
  // the requests of assistive technology follow the window's events
  if (state_->accessibility != nullptr) {
    state_->accessibility->set_target(target);
  }
#endif
  state_->target = std::move(target);
}

std::expected<void, Error> SdlWindow::present(
    const gfx::extension::CpuPixels& pixels,
    std::span<const gfx::IntRect> dirty) {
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

}  // namespace ngui::platform::details
