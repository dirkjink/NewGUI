/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The state of one window of SdlPlatform, which the parts of the
// platform share: sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
#ifdef LIBNGUI_WITH_ACCESSKIT
#  include <libngui/platform/sdl3/private/accesskit_bridge.hpp>
#endif

namespace ngui::platform::details {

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
//   not changed while its SdlWindow lives (id, parent, the kind, display and
//   window of native, the accessibility pointer): any thread may read it
//   without the lock through the SdlWindow. native's size and scale are
//   geometry, written with every change of it. Only the task of ~SdlWindow
//   resets one of them, when no member of the SdlWindow runs any more.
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
  // the frame shown last, for read_shown_frame() and to show it again;
  // main thread only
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
  // what accept_system_drops() registered for drag and drop with other
  // programs (windows, not popups), nullptr if nothing: NewGUI's OLE drop
  // target in place of SDL's on Windows, the SDL window elsewhere
  // (system_drag_drop.hpp). Set on the main thread, under `lock` once the
  // state is shared; other threads test it for nullptr under `lock`
  // (can_drag_to_system())
  void* system_drops = nullptr;
  // the frame its Window draws (WindowFrames::look), for SDL's hit test,
  // under a lock of its own: SDL asks while it handles events, when the
  // main thread may hold the window's
  std::mutex frame_lock;
  extension::WindowFrameLayout frame_layout;
  bool hit_test = false;
  // the last answer of frame_hit_test(), for NGUI_TRACE_FRAME
  SDL_HitTestResult last_hit = SDL_HITTEST_NORMAL;
#if LIBNGUI_IS(OS_MACOS)
  // an NSWindow of SDL's Cocoa driver (not a popup): its menus go into
  // the application's menu bar, as its Window passed them on
  bool cocoa = false;
  std::vector<extension::SystemMenuItem> system_menus;
#endif
};

}  // namespace ngui::platform::details
