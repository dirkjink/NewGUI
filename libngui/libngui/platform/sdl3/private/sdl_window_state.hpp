// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The state of one window of SdlPlatform, which the parts of the
// platform share: sdl_platform.cpp and the other sdl_*.cpp files.

#include <libngui/details/platform_config.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/private/accesskit_bridge.hpp>

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace ngui::platform::details {

// The state of one window, shared by the window object, the work queued
// for the main thread and the event routing, so that none of them outlives
// what it uses. SDL objects are touched on the main thread only. Each field
// is in the part whose rule for its use it follows.
//
// Invariant: the order of the locks, which nothing checks:
// - Only the main thread holds two of these locks at once. Any other thread
//   takes one at a time: present() and present_list() leave the window's
//   lock before they queue work, which takes the queue's.
// - On the main thread a popup's lock comes before its parent's
//   (update_geometry(), move_to()) and a window's lock before the
//   WindowTable's (~SdlWindow). The locks of two windows that are not
//   popup and parent are never held together (send_behind()).
// - The locks of WindowTable and MainThreadQueue are leaves: nothing is
//   locked while they are held, so send_screen_changes() asks for the
//   windows first and locks each one afterwards. FrameHits::lock is a leaf
//   too; SDL's hit test takes it while the main thread may hold the window's
//   lock, never the other way round.
// - The locks of NotificationService and AccentService guard only their own
//   fields and are not held together with any of the locks above.
struct WindowState {
  // Set before register_window() publishes the window and not changed while
  // its SdlWindow lives: any thread may read it through the SdlWindow,
  // without a lock. Only the task of ~SdlWindow resets one of them, when no
  // member of the SdlWindow runs any more.
  struct Fixed {
    SDL_WindowID id = 0;
    // its Window, which gets its messages
    Messenger target;
    // The window a popup belongs to; SDL places popups relative to it.
    std::weak_ptr<WindowState> parent;
    // assistive technology (windows, not popups): made by register_window()
    // and freed by the task of ~SdlWindow, both on the main thread. The
    // bridge's own members may be called from any thread.
    std::unique_ptr<details::AccessKitBridge> accessibility;
#if LIBNGUI_IS(OS_MACOS)
    // an NSWindow of SDL's Cocoa driver (not a popup): its menus go into
    // the application's menu bar, as its Window passed them on
    bool cocoa = false;
#endif
  };

  // Under WindowState::lock. What only the main thread writes (window, gl,
  // system_drops and the geometry) it writes under the lock and may read
  // without it.
  struct Guarded {
    SDL_Window* window = nullptr;  // nullptr once it is destroyed
    gfx::Rect frame = {0, 0, 0, 0};
    // the window with the window system's frame, if SDL tells it
    std::optional<gfx::Rect> outer;
    // device pixels per logical pixel: the pixel density times
    // interface_scale
    float scale = 1;
    // SDL's units per logical pixel (ADR-165), a popup's its parent's
    float interface_scale = 1;
    // the content area in SDL's units; frame is the same in logical pixels
    gfx::Rect native_frame = {0, 0, 0, 0};
    // What the window asked for or was told last, in logical pixels: its
    // size, its limits, and its position on the desktop, a popup's relative
    // to its parent's content area.
    gfx::Size asked_size = {0, 0};
    gfx::Size min_size = {0, 0};
    gfx::Size max_size = {layout::size_unlimited, layout::size_unlimited};
    gfx::Point asked_position = {0, 0};
    // the scale its window knows: scale() when the window was made, then the
    // "be:scale" of the last msg_window_resized sent to it. A scale that
    // differs from it is told (translation_context()).
    float told_scale = 1;
    // its kind, display and window do not change; size and scale are
    // geometry, written with every change of it
    gfx::extension::NativeWindow native;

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
    // the main thread has work queued that passes the accessibility tree on
    bool accessibility_queued = false;

    // Phase G: a window whose lists the main thread renders on the GPU,
    // through the window's OpenGL context (SDL allows OpenGL only there).
    // gl is set before the window is published and reset when it closes; as
    // a context only the main thread uses it, other threads only test it for
    // nullptr (draws_lists(), present_list()). The window thread hands over
    // the next frame (present_list()).
    SDL_GLContext gl = nullptr;
    gfx::DisplayListRef pending_frame;
    gfx::Color pending_clear = {1, 1, 1, 1};
    bool render_queued = false;

    // what accept_system_drops() registered for drag and drop with other
    // programs (windows, not popups), nullptr if nothing: NewGUI's OLE drop
    // target in place of SDL's on Windows, the SDL window elsewhere
    // (system_drag_drop.hpp). Other threads test it for nullptr
    // (can_drag_to_system()).
    void* system_drops = nullptr;
#if LIBNGUI_IS(OS_MACOS)
    std::vector<extension::SystemMenuItem> system_menus;
#endif
  };

  // The main thread's alone, without a lock.
  struct MainThread {
    // the screen it is on, as msg_screen_changed told it last
    gfx::Rect screen_frame = {0, 0, 0, 0};
    float screen_scale = 0;
    // the user's scale (Application::ui_scale()), part of interface_scale
    float user_scale = 1;
    // The size of SDL's window surface the last frame went into: SDL makes
    // a new, empty one when the window's size changes.
    int surface_width = 0;
    int surface_height = 0;
    // whether report_show_failure() told that a frame cannot be shown
    bool show_failure_told = false;
    // Phase G: the surface over Guarded::gl
    gfx::extension::SurfaceRef gpu_surface;
    // the frame shown last, for read_shown_frame() and to show it again
    gfx::DisplayListRef shown_frame;
    gfx::Color shown_clear = {1, 1, 1, 1};
  };

  // The frame its Window draws (WindowFrames::look), for SDL's hit test,
  // under a lock of its own: SDL asks while it handles events, when the
  // main thread may hold the window's.
  struct FrameHits {
    std::mutex lock;
    extension::WindowFrameLayout layout;
    bool installed = false;
    // the last answer of frame_hit_test(), for NGUI_TRACE_FRAME
    SDL_HitTestResult last = SDL_HITTEST_NORMAL;
  };

  Fixed fixed;
  std::mutex lock;
  Guarded guarded;
  MainThread main;
  FrameHits hits;
};

}  // namespace ngui::platform::details
