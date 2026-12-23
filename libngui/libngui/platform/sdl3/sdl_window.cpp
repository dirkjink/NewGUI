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
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/cpu_presenter.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/sdl_gpu.hpp>
#include <libngui/platform/sdl3/private/sdl_native_window.hpp>
#include <libngui/platform/sdl3/private/sdl_platform_state.hpp>
#include <libngui/platform/sdl3/private/sdl_window_state.hpp>
#include <libngui/platform/sdl3/private/system_drag_drop.hpp>
#include <libngui/platform/sdl3/private/window_stacking.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/private/platform_event.hpp>

#include <SDL3/SDL.h>

#include <bit>  // IWYU pragma: keep, std::bit_cast on macOS
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifdef LIBNGUI_WITH_ACCESSKIT
#  include <libngui/platform/sdl3/private/accesskit_bridge.hpp>
#endif
#if LIBNGUI_IS(OS_MACOS)
#  include <libngui/platform/sdl3/macos/private/cocoa_materials.hpp>
#  include <libngui/platform/sdl3/macos/private/cocoa_menu_bar.hpp>
#endif

namespace ngui::platform::details {

#if LIBNGUI_IS(OS_MACOS)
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
    if (state->guarded.window == nullptr || !state->fixed.cocoa) {
      return;
    }
    menus = state->guarded.system_menus;
    target = state->guarded.target;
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
    if (state->guarded.window == nullptr) {
      return;
    }
    platform->windows.remove(state->fixed.id);
#ifdef LIBNGUI_WITH_ACCESSKIT
    // before the window it subclasses
    state->fixed.accessibility.reset();
#endif
    details::forget_system_drops(*state);
#if LIBNGUI_IS(OS_MACOS)
    // its menus leave the menu bar with it
    if (platform->menu_owner.lock() == state) {
      platform->menu_owner.reset();
      details::install_menu_bar({}, Messenger());
    }
#endif
    // the GPU surface with its context current, then the context
    if (state->guarded.gl != nullptr) {
      (void)SDL_GL_MakeCurrent(state->guarded.window, state->guarded.gl);
      state->main.gpu_surface.reset();
      state->guarded.pending_frame.reset();
      state->main.shown_frame.reset();
      (void)SDL_GL_DestroyContext(state->guarded.gl);
      state->guarded.gl = nullptr;
    }
    SDL_DestroyWindow(state->guarded.window);
    state->guarded.window = nullptr;
  });
}

bool SdlWindow::can_drag_to_system() const {
  const std::scoped_lock lock(state_->lock);
  return state_->guarded.system_drops != nullptr;
}

std::expected<void, Error> SdlWindow::start_system_drag(
    std::vector<extension::DragItem> items) {
  if (!can_drag_to_system()) {
    return failure(ErrorCode::not_supported, "no drags to other applications");
  }
  // on the main thread: modal with OLE, on its own with AppKit and XDND
  // (system_drag_drop.hpp)
  run_on_main([state = state_, items = std::move(items)] {
    details::start_system_drag(state, items);
  });
  return {};
}

bool SdlWindow::has_system_menu_bar() const {
#if LIBNGUI_IS(OS_MACOS)
  const std::scoped_lock lock(state_->lock);
  return state_->fixed.cocoa;
#else
  return false;
#endif
}

void SdlWindow::set_materials(
    const std::vector<extension::MaterialArea>& areas) {
#if LIBNGUI_IS(OS_MACOS)
  // NewGUI (18.20): NSVisualEffectViews behind SDL's view
  run_on_main([state = state_, areas] {
    SDL_Window* window = nullptr;
    {
      const std::scoped_lock lock(state->lock);
      window = state->guarded.window;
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
    const std::scoped_lock lock(state_->hits.lock);
    state_->hits.layout = layout;
    install = !state_->hits.installed;
    state_->hits.installed = true;
  }
  // NewGUI (18.16): clicks through a shadow around the frame
  run_on_main([state = state_, input = layout.input] {
    SDL_Window* window = nullptr;
    {
      const std::scoped_lock lock(state->lock);
      window = state->guarded.window;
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
      window = state->guarded.window;
    }
    if (window != nullptr) {
      (void)SDL_SetWindowHitTest(window, &frame_hit_test, state.get());
    }
  });
}

void SdlWindow::set_system_menu_bar(
    std::vector<extension::SystemMenuItem> menus) {
#if LIBNGUI_IS(OS_MACOS)
  {
    const std::scoped_lock lock(state_->lock);
    state_->guarded.system_menus = std::move(menus);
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
  return state_->guarded.gl != nullptr;
}

std::expected<void, Error> SdlWindow::present_list(gfx::DisplayListRef frame,
                                                   const gfx::Color& clear) {
  {
    const std::scoped_lock lock(state_->lock);
    if (state_->guarded.window == nullptr) {
      return failure(ErrorCode::not_found, "the window is closed");
    }
    if (state_->guarded.gl == nullptr) {
      return failure(ErrorCode::not_supported, "the window draws on the CPU");
    }
    // only the newest frame is drawn
    state_->guarded.pending_frame = std::move(frame);
    state_->guarded.pending_clear = clear;
    if (state_->guarded.render_queued) {
      return {};
    }
    state_->guarded.render_queued = true;
  }
  platform_->main_thread.queue([state = state_, platform = platform_] {
    show_gpu_frame(*platform, *state);
  });
  return {};
}

std::expected<extension::ShownFrame, Error> SdlWindow::read_shown_frame() {
  return platform_->main_thread.on_main([state = state_, platform = platform_] {
    return read_gpu_frame(*platform, *state);
  });
}

void SdlWindow::set_text_input_area(gfx::Rect rect, std::int32_t cursor) {
  run_on_main([state = state_, rect, cursor] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return;
    }
    const SDL_Rect area{static_cast<int>(std::lround(rect.x0)),
                        static_cast<int>(std::lround(rect.y0)),
                        static_cast<int>(std::lround(rect.width())),
                        static_cast<int>(std::lround(rect.height()))};
    (void)SDL_SetTextInputArea(state->guarded.window, &area, cursor);
  });
}

void SdlWindow::activate() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      (void)SDL_RaiseWindow(state->guarded.window);
    }
  });
}

bool SdlWindow::is_accessibility_active() const {
#ifdef LIBNGUI_WITH_ACCESSKIT
  return state_->fixed.accessibility != nullptr &&
         state_->fixed.accessibility->is_active();
#else
  return false;
#endif
}

void SdlWindow::update_accessibility(
    const accessibility::AccessibleTree& tree) {
#ifdef LIBNGUI_WITH_ACCESSKIT
  if (state_->fixed.accessibility == nullptr) {
    return;
  }
  float scale = 1;
  {
    const std::scoped_lock lock(state_->lock);
    scale = state_->guarded.scale;
  }
  state_->fixed.accessibility->set_tree(tree, scale);
  run_on_main([state = state_] {
    details::AccessKitBridge* bridge = nullptr;
    {
      const std::scoped_lock lock(state->lock);
      if (state->guarded.window != nullptr) {
        bridge = state->fixed.accessibility.get();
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
    if (state->guarded.window != nullptr) {
      (void)SDL_ClearComposition(state->guarded.window);
    }
  });
}

void SdlWindow::set_title(std::string_view title) {
  run_on_main([state = state_, text = std::string(title)] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      SDL_SetWindowTitle(state->guarded.window, text.c_str());
    }
  });
}

void SdlWindow::show() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      SDL_ShowWindow(state->guarded.window);
    }
  });
}

void SdlWindow::hide() {
  run_on_main([state = state_] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      SDL_HideWindow(state->guarded.window);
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
    kind = state_->guarded.native.kind;
  }
  if (!can_restack(kind)) {
    return failure(ErrorCode::not_supported,
                   "the window system does not restack windows");
  }
  run_on_main([state = state_, behind] {
    std::uintptr_t sibling = 0;
    if (behind != nullptr) {
      const std::scoped_lock lock(behind->lock);
      // destroyed since: its handle names no window any more
      if (behind->guarded.window == nullptr) {
        return;
      }
      sibling = behind->guarded.native.window;
    }
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      (void)stack_behind(state->guarded.native, sibling);
    }
  });
  return {};
}

void SdlWindow::set_always_on_top(bool on_top) {
  run_on_main([state = state_, on_top] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      (void)SDL_SetWindowAlwaysOnTop(state->guarded.window, on_top);
    }
  });
}

void SdlWindow::set_decorated(bool decorated) {
  run_on_main([state = state_, decorated] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window != nullptr) {
      SDL_SetWindowBordered(state->guarded.window, decorated);
    }
  });
}

void SdlWindow::minimize(bool minimize) {
  run_on_main([state = state_, minimize] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return;
    }
    if (minimize) {
      SDL_MinimizeWindow(state->guarded.window);
    } else {
      SDL_RestoreWindow(state->guarded.window);
    }
  });
}

void SdlWindow::move_to(gfx::Point where) {
  run_on_main([state = state_, where] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return;
    }
    // A popup is placed relative to its parent's content area.
    gfx::Point position = where;
    if (const std::shared_ptr<WindowState> parent =
            state->fixed.parent.lock()) {
      const std::scoped_lock parent_lock(parent->lock);
      position = {where.x - parent->guarded.frame.x0,
                  where.y - parent->guarded.frame.y0};
    }
    SDL_SetWindowPosition(state->guarded.window,
                          static_cast<int>(std::lround(position.x)),
                          static_cast<int>(std::lround(position.y)));
    update_geometry(*state);
  });
}

void SdlWindow::set_size_limits(gfx::Size min, gfx::Size max) {
  run_on_main([state = state_, min, max] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return;
    }
    // SDL: 0 is no limit; sizes beyond int are no limit either.
    const auto limit = [](float size) {
      return size >= layout::size_unlimited || !(size > 0)
                 ? 0
                 : static_cast<int>(std::lround(size));
    };
    SDL_SetWindowMinimumSize(state->guarded.window, limit(min.w), limit(min.h));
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
    SDL_SetWindowMaximumSize(state->guarded.window, max_width, max_height);
  });
}

void SdlWindow::resize_to(gfx::Size size) {
  run_on_main([state = state_, size] {
    const std::scoped_lock lock(state->lock);
    if (state->guarded.window == nullptr) {
      return;
    }
    SDL_SetWindowSize(state->guarded.window,
                      static_cast<int>(std::lround(size.w)),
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
      window = state->guarded.window;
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
      target = state->guarded.target;
      scale = state->guarded.scale > 0 ? state->guarded.scale : 1;
      state->guarded.told_scale = scale;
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
  return state_->guarded.frame;
}

std::optional<gfx::Rect> SdlWindow::outer_frame() const {
  const std::scoped_lock lock(state_->lock);
  return state_->guarded.outer;
}

float SdlWindow::scale() const {
  const std::scoped_lock lock(state_->lock);
  return state_->guarded.scale;
}

gfx::extension::NativeWindow SdlWindow::native() const {
  const std::scoped_lock lock(state_->lock);
  return state_->guarded.native;
}

const std::shared_ptr<WindowState>& SdlWindow::state() const { return state_; }

void SdlWindow::set_target(Messenger target) {
  const std::scoped_lock lock(state_->lock);
#ifdef LIBNGUI_WITH_ACCESSKIT
  // the requests of assistive technology follow the window's events
  if (state_->fixed.accessibility != nullptr) {
    state_->fixed.accessibility->set_target(target);
  }
#endif
  state_->guarded.target = std::move(target);
}

std::expected<void, Error> SdlWindow::present(
    const gfx::extension::CpuPixels& pixels,
    std::span<const gfx::IntRect> dirty) {
  {
    const std::scoped_lock lock(state_->lock);
    if (state_->guarded.window == nullptr) {
      return failure(ErrorCode::not_found, "the window is closed");
    }
    if (pixels.width != state_->guarded.width ||
        pixels.height != state_->guarded.height ||
        pixels.format != state_->guarded.format) {
      state_->guarded.width = pixels.width;
      state_->guarded.height = pixels.height;
      state_->guarded.format = pixels.format;
      state_->guarded.stride = static_cast<std::size_t>(pixels.width) * 4;
      state_->guarded.pixels.assign(
          state_->guarded.stride * static_cast<std::size_t>(pixels.height),
          std::byte{0});
      state_->guarded.dirty.clear();
    }
    const PixelTarget staging{.width = state_->guarded.width,
                              .height = state_->guarded.height,
                              .stride = state_->guarded.stride,
                              .format = state_->guarded.format,
                              .bytes = state_->guarded.pixels};
    copy_pixels(pixels, staging, dirty);
    state_->guarded.dirty.insert(state_->guarded.dirty.end(), dirty.begin(),
                                 dirty.end());
    if (state_->guarded.show_queued) {
      return {};
    }
    state_->guarded.show_queued = true;
  }
  platform_->main_thread.queue([state = state_] { show_frame(*state); });
  return {};
}

}  // namespace ngui::platform::details
