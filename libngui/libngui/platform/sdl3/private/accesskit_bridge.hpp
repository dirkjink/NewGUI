/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The bridge between a window's accessibility tree
// (accessibility::AccessibleTree) and AccessKit's adapter of the platform:
// AT-SPI on Linux, UI Automation on Windows, NSAccessibility on macOS (where
// SDL's window is an NSWindow, not with the offscreen driver). Built without
// AccessKit, null/null_accesskit_bridge.cpp takes its place.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/details/platform_config.hpp>
#include <libngui/messenger.hpp>

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

// AccessKit's types, declared only: its header brings windows.h, whose
// macros (CreateWindow, SendMessage) would break the platform's code.
// NOLINTBEGIN(readability-identifier-naming): AccessKit's C names
struct accesskit_action_request;
struct accesskit_tree_update;
struct accesskit_macos_subclassing_adapter;
struct accesskit_unix_adapter;
struct accesskit_windows_subclassing_adapter;
// NOLINTEND(readability-identifier-naming)

namespace ngui::platform::details {

#if LIBNGUI_IS(OS_WINDOWS) || LIBNGUI_IS(OS_LINUX) || LIBNGUI_IS(OS_MACOS)
inline constexpr bool has_accesskit_adapter = true;
#else
inline constexpr bool has_accesskit_adapter = false;
#endif

// The adapter of one window, made on the main thread before the window is
// shown first, freed there before the window goes.
class AccessKitBridge {
 public:
  // nullptr where there is no adapter, or built without AccessKit.
  [[nodiscard]] static std::unique_ptr<AccessKitBridge> create(
      SDL_Window* window, Messenger target, std::string title);
  ~AccessKitBridge();

  AccessKitBridge(const AccessKitBridge&) = delete;
  AccessKitBridge& operator=(const AccessKitBridge&) = delete;
  AccessKitBridge(AccessKitBridge&&) = delete;
  AccessKitBridge& operator=(AccessKitBridge&&) = delete;

  // Whether assistive technology listens (any thread).
  bool is_active() const;
  // Keeps \a tree for the next push() (any thread).
  void set_tree(const accessibility::AccessibleTree& tree, double scale);
  // Passes the kept tree to the adapter (main thread).
  void push();
  // The window got or lost the focus (main thread).
  void set_focused(bool focused);
  // The window's frame on the screen in device pixels (main thread; for
  // X11, Wayland keeps it from programs).
  void set_bounds(double x0, double y0, double x1, double y1);

 private:
  AccessKitBridge(Messenger target, std::string title);

  static accesskit_tree_update* activated(void* userdata) noexcept;
  static void action(accesskit_action_request* request,
                     void* userdata) noexcept;
  static void deactivated(void* userdata) noexcept;
  static accesskit_tree_update* update(void* userdata) noexcept;

  accesskit_tree_update* current_update();

  // its window; read without a lock
  const Messenger target_;
  // guards what follows, up to active_
  mutable std::mutex lock_;
  std::string title_;
  std::optional<accessibility::AccessibleTree> tree_;
  double scale_ = 1;
  std::atomic<bool> active_ = false;
  // what the adapter's handlers get to find the bridge, not its address
  // (accesskit_bridge.cpp, live_bridges)
  std::uintptr_t number_ = 0;
#if LIBNGUI_IS(OS_WINDOWS)
  accesskit_windows_subclassing_adapter* adapter_ = nullptr;
#elif LIBNGUI_IS(OS_LINUX)
  accesskit_unix_adapter* adapter_ = nullptr;
#elif LIBNGUI_IS(OS_MACOS)
  accesskit_macos_subclassing_adapter* adapter_ = nullptr;
#endif
};

}  // namespace ngui::platform::details
