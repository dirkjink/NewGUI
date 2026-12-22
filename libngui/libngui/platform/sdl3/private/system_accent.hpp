/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The accent color the user chose for the system, which SDL
// does not report: on Linux the desktop's portal (org.freedesktop.portal.
// Settings, org.freedesktop.appearance accent-color; dbus_accent.cpp), on
// Windows the registry of the desktop window manager (win_accent.cpp), on
// macOS NSColor's controlAccentColor (cocoa_accent.mm), elsewhere none
// (null_accent.cpp). Each hears the user change it;
// libngui/cmake/libngui-sdl3.cmake compiles one of them.

#include <libngui/gfx/color.hpp>

#include <functional>
#include <memory>
#include <optional>

namespace ngui::platform::details {

/// The system's accent color and its changes.
class SystemAccent {
 public:
  using Changed = std::function<void()>;

  SystemAccent() = default;
  /// Ends hearing the changes.
  virtual ~SystemAccent() = default;
  SystemAccent(const SystemAccent&) = delete;
  SystemAccent& operator=(const SystemAccent&) = delete;
  SystemAccent(SystemAccent&&) = delete;
  SystemAccent& operator=(SystemAccent&&) = delete;

  /// The accent color as last heard, in 8-bit components; std::nullopt when the
  /// user chose none. From any thread.
  [[nodiscard]] virtual std::optional<gfx::Color> color() const = 0;
};

/// The system's accent color, \a changed called (on a thread of its own or the
/// main thread) whenever the user changes it; nullptr where it cannot be asked
/// (no session bus, say).
[[nodiscard]] std::unique_ptr<SystemAccent> create_system_accent(
    SystemAccent::Changed changed);

}  // namespace ngui::platform::details
